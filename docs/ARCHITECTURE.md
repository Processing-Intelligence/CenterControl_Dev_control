# CenterControl 架构文档

> 工控上位机 · C++17 + Qt5 · WSL Ubuntu 构建 · 事件驱动演进中
> 维护人：雷少斌 · 最后更新：2026-10-08（与 UT 45 全绿同步）

---

## 1. 项目概览

CenterControl 是面向打磨/切割产线的工控上位机：通过 PLC 与多类设备（非夕机器人、线扫相机、工业相机、变位机、刀库）协同，编排 9 个工艺单元完成定位→切割→打磨→换刀→检测→翻面→完工的完整闭环。

核心演进目标：**把"UI 直调工艺 + 工艺直调设备"的紧耦合，重构为"工艺按元名查函数、设备按策略注册元名"的事件驱动分层架构**，并支持真机/离线双模构建。

## 2. 架构总览

```
┌─────────────────────────────────────────────────────────────┐
│ L1 应用/UI 层        CenterControlInterface · Configure(Qt5) │  ← 待事件总线解耦
├─────────────────────────────────────────────────────────────┤
│ L2 工艺编排层        ProcessUnit ×7 · ProcessNode · Factory │  ──look_up(元名)──┐
├─────────────────────────────────────────────────────────────┤                   │
│ L3 元名注册表层      MethodRegistry 单例 · meta.h 108 常量   │  ◀── 查询签名 ───┘
├─────────────────────────────────────────────────────────────┤                   │
│ L4 设备抽象层        DeviceManager 单例 · 策略注册           │  ◀── 注册/注销 ──┘
├─────────────────────────────────────────────────────────────┤
│ L5 设备驱动层        真驱动(Plc/Flexiv/Srlink) | Stub(离线)  │  ← WOLIF_OFFLINE 切换
├─────────────────────────────────────────────────────────────┤
│ L6 物理设备          PLC · 非夕 · 线扫 · 相机 · 变位机 · 刀库 │
└─────────────────────────────────────────────────────────────┘
        横切：CMake 离线开关 · UT 45 全绿 · 元名维护文档
```

**一句话架构**：工艺层不认识任何设备，只认 `meta.h` 里的元名字符串；设备层不认识任何工艺，只按策略把"元名 → 函数"注册进 MethodRegistry。中间通过注册表解耦。

| 层 | 职责 | 关键文件 |
|---|---|---|
| L1 UI | 状态展示、工艺触发、参数配置 | `CenterControlInterface.*`、`Configure.*` |
| L2 工艺 | 单元编排、节点执行、状态机 | `include/Process/*`、`src/Process/*` |
| L3 元名 | 常量集中 + 签名注册/查询 | `include/Method/meta.h`、`method_register.h` |
| L4 设备抽象 | 生命周期、注册策略、统一契约 | `include/Device/device_strategy.h`、`device_manager.h` |
| L5 驱动 | 真机通讯 / 离线模拟 | `include/Device/*driver.h`、`offline/stub_*driver.h` |
| L6 物理 | 被控设备 | — |

## 3. 分层详解

### 3.1 L1 应用/UI 层（未解耦）

- 现状：UI 直调工艺 Unit（老路径仍可用）。
- 规划：后端广播工艺状态（事件总线），UI 订阅刷新关键状态；详见 §7.2。

### 3.2 L2 工艺编排层

- **ProcessUnit**（基类）：`AddNode/Run/Abort/Rollback/Reset/GetState`，持有节点序列，`state_` 状态机（IDLE/RUNNING/SUCCESS/FAILED/ABORTED）。
- **9 个具体 Unit**：`GrindUnit`、`CutUnit`、`CoarseLocalizationUnit`、`PrecisionLocalizationUnit`、`RotateUnit`、`ToolChangeUnit`、`ToolInspectionUnit`、`FlipWorkpieceUnit`、`FinishWorkpieceUnit`（`ErrorCorrectionUnit` 待做）。
- **ProcessNode**：模板方法 `pre_execute → execute → post_execute`；`ConditionNode`（条件）+ `SpinNode`（轮询组合）两种组合节点。
- **ProcessUnitFactory**（单例）：`WOLIF_REGISTER_PROCESS_UNIT(Class)` 宏在**构造时自动注册**（静态初始化），按 id/type 双向索引。

### 3.3 L3 元名注册表层

- **meta.h**：116 个常量，命名 `<域>.<动词>.<对象>`（如 `grind.set_func` / `plc.write.function`）。
  - 工艺级 76：`grind.*`(13) `cut.*`(11) `rotate.*`(5) `tool_change.*`(11) `tool_inspection.*`(8) `coarse.*`(8) `precision.*`(13) `flip_workpiece.*`(4) `finish_workpiece.*`(4)
  - 设备级 40：`plc.*`(20) `flexiv.*`(5+ext 4=9 注册面) `aubo.*`(2) `rotary.*`(3) `tool.*`(7) `srlink.*`(3) `vision.*`(1)
- **MethodRegistry**（单例，`std::any` 存 `std::function`）：
  - 注册：`regist(key, std::function<签名>)`——签名在设备侧闭包中固定
  - 查询：`look_up<签名>(key)`——`any_cast` 失败返回空；调用方需显式传整签名
  - 注销：`unregist(key)` / `unregist_prefix(域 + ".")`（设备下线整域清理）
- 维护约定：**所有元名只增不改**；新增常量须同步 `include/Method/README.md` 清单。

### 3.4 L4 设备抽象层

- **IDeviceExt**：统一设备契约——`Open()/Close()` 生命周期 + 策略链（`AddStrategy/RegisterMethods/UnregisterMethods`）+ `Domains()`（收集注册域，供下线注销）。
- **IRegisterStrategy**：策略接口——`Register/Unregister/Domain`。
  - **PointTableStrategy**（PLC 点表式）：遍历 `DataPoints()`，自动生成 `域.read./write.小写id` 并注册（U8/I16/I32）。
  - **SemanticStrategy**（Flexiv/SRlink 语义式）：执行 `IMethodProvider::Methods()` 返回的注册清单（MethodEntry = 元名 + 注册回调）。
- **DeviceManager**（全局单例，删除拷贝/私有构造/mutex）：
  - `Add<T>()` 登记设备 → `InitAll()` 统一 Open + 注册 → `Shutdown()` 全注销关闭
  - `OnDeviceLost(dev)`：设备掉线 → 自动注销该设备全部元名（免传前缀）
  - 宏 `i_device_manager` = `DeviceManager::instance()`（带括号，已验证可编译）

### 3.5 L5 设备驱动层（真/离线双模）

| 驱动 | 真机实现 | 离线 Stub（header-only，无 SDK 依赖） |
|---|---|---|
| PLC | `PlcDriver`（snap7，点表+语义，复用真点表） | `StubPlcDriver`（点表与真一致，读返回模拟值 3，写穿透可查） |
| 非夕 | `FlexivDriver`（指令式，包装老 flexiv.cpp，9 个 `flexiv.*`） | `StubFlexivDriver`（9 元名签名一致，终止信号=4、磨损=0） |
| 线扫 | `SrlinkDriver`（服务式，3 个 `srlink.*`） | `StubSrlinkDriver`（3 元名，模拟测量返回） |

- 切换由 `device_factory.h::AddDefaultDevices()` 按编译期宏 `WOLIF_OFFLINE` 分支完成，**注册的元名完全相同 → 工艺层零改动**。

### 3.6 L6 物理设备

PLC(S7)、非夕机器人（RDK/Modbus）、线扫相机（SR7）、工业相机、变位机、刀库。

## 4. 关键机制

### 4.1 元名即契约

```
工艺 Unit ──持元名常量──▶ look_up<签名>(key) ──▶ std::function ──▶ 驱动执行
                                  ▲
设备驱动 ──策略 Register──▶ regist(key, 闭包签名) ──┘
```

- 工艺层只依赖字符串，不 include 设备头、不持有设备指针。
- 签名一致性在 `look_up` 时由 `any_cast` 强校验：类型不匹配返回空函数（调用方判空）。

### 4.2 设备生命周期与自动注销

```
Add<T>() ─▶ InitAll() ─▶ Open() 成功 ─▶ RegisterMethods()（策略注册）
                                    │
                          OnDeviceLost(dev) ─▶ UnregisterMethods() + unregist_prefix(域)
                                    │
                        Shutdown() ─▶ 全部注销 + Close + 清空
```

### 4.3 离线仿真开关（CMake）

- `control/CMakeLists.txt`：`option(WOLIF_OFFLINE)` + `configure_file(cmake/config.h.in → ${build}/generated/config.h)` + generated include 路径。
- `config.h` 内容：`#cmakedefine01 WOLIF_OFFLINE`（离线构建生成 `#define WOLIF_OFFLINE 1`）。
- `device_factory.h` 按宏登记 Stub；工艺层、元名层完全不感知。
- **当前限制**：离线构建仍链接 snap7/SR7/相机 SDK 头（thirdparty），发布到无 SDK 机器还需 `if(NOT WOLIF_OFFLINE)` 条件化（见 §8.2）。

## 5. 构建与运行

```bash
# 真机模式（默认）
cmake -S control -B build
cmake --build build -j4

# 离线仿真模式（Stub，不连真机）
cmake -S control -B build_offline -DWOLIF_OFFLINE=ON
cmake --build build_offline -j4

# UT（离线基线）
cmake -S control/test -B /tmp/cc_ut_offline -DWOLIF_OFFLINE=ON
cmake --build /tmp/cc_ut_offline --target test_device_register device_strategy_tests offline_strategy_tests -j4
./Device/test_device_register && ./Device/device_strategy_tests && ./Device/offline_strategy_tests
```

## 6. 目录结构（要点）

```
control/
├── CMakeLists.txt               # 主构建：WOLIF_OFFLINE 开关 + configure_file
├── cmake/config.h.in            # 离线宏模板
├── include/
│   ├── Method/                  # meta.h(108) · method_register.h · README.md(元名维护)
│   ├── Device/                  # device_strategy.h · device_manager.h · device_factory.h
│   │   └── offline/             # stub_plc/flexiv/srlink_driver.h（header-only）
│   ├── Process/                 # process_unit/node/factory + 9 Unit 头
│   └── PLC.h flexiv.h srlink.h camera.h ToolMagazine.h  # 老设备实现头（并存）
├── src/
│   ├── Device/                  # plc/flexiv/srlink_driver.cpp + device.cpp（老点表）
│   ├── Process/                 # 9 Unit + node/factory 实现
│   └── PLC.cpp flexiv.cpp srlink.cpp camera.cpp ...       # 老设备实现（并存，勿动）
└── test/
    ├── CMakeLists.txt           # 含 WOLIF_OFFLINE option
    ├── Device/                  # testDeviceRegister(25) · device_strategy_tests(13) · offline_strategy_tests(7)
    └── Process/                 # 工艺单元测试
```

## 7. 测试矩阵（45 全绿，2026-10-08）

| 套件 | 数量 | 覆盖 |
|---|---|---|
| `test_device_register` | 25 | 真点表注册、读写映射 |
| `device_strategy_tests` | 13 | 注册表核心、点表/语义策略、单例、下线自动注销 |
| `offline_strategy_tests` | 7 | Stub 元名对照、模拟值、Domains、工厂离线分支 |

## 8. 已知问题与演进路线

### 8.1 已知问题

1. **元名漂移（真机侧）**：真点表 `ToolPos_state` 小写化 → `toolpos_state` ≠ meta.h `tool_pos_state`；真表无 `motor_params` 点但 meta.h 有 `kPlcReadMotorParams`。Stub 已按 meta 常量对齐，**真机模式这两个元名 look_up 会失败**。修复方向（待拍板）：改真点表 id（推荐）或改 meta.h 常量。
2. **Registry warning**：`catch (const std::bad_any_cast)` 按值捕获有编译 warning（老文件未动）。
3. **离线构建未条件化**：仍链接第三方 SDK 头，发到无 SDK 机器需 `if(NOT WOLIF_OFFLINE)`。

### 8.2 演进路线

| 优先级 | 事项 | 状态 |
|---|---|---|
| P0 | 离线流程跑通（Stub 动态化：虚拟时钟 + 状态脚本 + CSV 回放） | 待做 |
| P0 | 事件总线（工艺状态广播 → UI 订阅） | 待做（已有 Signals2 跨进程 demo 基底） |
| P1 | UI 解耦（UI/后端两进程，TCP/JSON 或共享总线） | 待做 |
| P1 | 漂移 bug 修复（真点表对齐 meta 常量） | 待拍板 |
| P2 | ROS2 小脑伺服桥接（`RosMotionDriver` 注册 `aubo.*/flexiv.*`） | 远期 |
| P2 | 离线仿真平台（基于现有 Stub 层演进：虚拟时钟 + 状态脚本 + CSV 数据回放 + 场景管理 + UI 可视化） | 远期（17 号后启动） |
| P2 | 可拖拽工艺平台（元名寻址 + Node 参数化 + Factory id 注册已就绪，加“流程 JSON 解释器”：读图 → 按 id 创建 Unit/Node → 按元名绑 deps → 执行；参照 Node-RED / 蓝图 / PLC SFC） | 远期（依赖 P0 事件总线与 UI 解耦完成） |

## 9. 维护约定（写给后来的自己/同事）

1. **加元名**：先加 `meta.h` 常量（只增不改）→ 同步 `Method/README.md` 清单 → 驱动在 `Methods()`/点表里注册。
2. **加设备**：继承 `IDeviceExt` + 实现 `IMethodProvider`（语义式）或重写 `DataPoints()`（点表式）→ 工厂登记（真/Stub 各一份）→ DeviceManager::Add。
3. **改设备行为**：只改驱动层，工艺层与元名层不动。
4. **老文件红线**：`device.cpp` / `flexiv.cpp` / `srlink.cpp` / `PLC.cpp` 为既有实现，新架构文件一律新增，不与老文件耦合。
5. **验证**：任何注册面改动必须过三个 Device 测试套件（45 个）。
