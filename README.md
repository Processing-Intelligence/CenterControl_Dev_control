# CenterControl 控制核心库

工业打磨/切削产线的设备控制核心（C++17 静态库 `CenterControl`）：统一抽象 PLC、非夕机器人、
线扫相机、海康工业相机等现场设备，以元名注册表解耦工艺与硬件，提供事务化配方/物料管理、
命令式调度、ONNX 视觉检测与离线仿真能力，可在无硬件环境完整跑通工艺链路。

- 语言标准：C++17，CMake ≥ 3.16
- 在线依赖：snap7、libmodbus、MvCameraControl、SR7Link、ONNX Runtime、OpenCV
- 离线构建：`-DWOLIF_OFFLINE=ON` 时不链接任何厂商硬件库，全部设备替换为同元名仿真桩

## 分层架构

```mermaid
flowchart TD
    subgraph App[应用层]
        A[Application<br/>ConsoleApplication 装配与生命周期]
    end
    subgraph Core[调度与工艺层]
        S[Scheduler<br/>命令队列/规则引擎/设备绑定]
        P[Process<br/>9 个工艺单元 + 节点链]
        V[vision<br/>ONNX 检测流水线与帧服务]
    end
    subgraph Data[状态与物料层]
        R[Recipe<br/>事务/COW 版本化刀库与轮廓物料]
        Cfg[Config<br/>AppConfig 快照与双文件持久化]
    end
    subgraph Dev[设备层]
        D[Device<br/>统一契约/注册策略/真实驱动]
        ST[Device/offline<br/>离线仿真桩]
    end
    subgraph Infra[基础支撑]
        M[Method<br/>类型擦除元名注册表]
        L[Logging<br/>多 Sink 轮转日志]
        E[EventBus<br/>进程内事件总线 common]
    end

    A --> S
    S --> P
    S --> R
    P --> M
    P --> V
    S --> M
    D --> M
    D <--> E
    V <--> E
    R <--> E
    A --> Cfg
    S --> D
    D -. WOLIF_OFFLINE 替换 .-> ST
    M <--> E
    L -. 全模块日志 .-> A
```

依赖方向自上而下：应用层装配，调度层驱动工艺，工艺只面向 Method 元名与事件，不直接引用驱动类；
设备层把能力注册进 Method 并经 EventBus 广播状态；离线开关只作用于设备层实现，上层零改动。

## 模块文档索引

每个模块目录下的 README 均含中文说明、Mermaid 类图与时序图，GitHub 网页可直接渲染。

| 模块 | 职责 | 文档 |
| --- | --- | --- |
| Application | 控制台入口、子系统装配、生命周期与热重载 | [`include/Application/README.md`](include/Application/README.md) |
| Scheduler | 单线程命令队列、规则引擎、单元注册、设备热绑定 | [`include/Scheduler/README.md`](include/Scheduler/README.md) |
| Process | 工艺单元/节点两级序列、工厂自注册、函数式依赖注入 | [`include/Process/README.md`](include/Process/README.md) |
| Device | 设备统一契约、点表/语义注册策略、四类真实驱动、线扫采集 | [`include/Device/README.md`](include/Device/README.md) |
| Device/offline | 与真实驱动同元名的离线仿真桩家族 | [`include/Device/offline/README.md`](include/Device/offline/README.md) |
| Recipe | 刀库与线扫轮廓的事务、COW 快照、版本号与持久化 | [`include/Recipe/README.md`](include/Recipe/README.md) |
| vision | ONNX Runtime 封装、YOLO 检测流水线、帧事件异步服务 | [`include/vision/README.md`](include/vision/README.md) |
| Method | 类型擦除 `std::any` 方法注册表与全局元名约定 | [`include/Method/README.md`](include/Method/README.md) |
| Config | 11 域配置快照、读写锁、config/data 双文件 | [`include/Config/README.md`](include/Config/README.md) |
| Logging | 级别过滤、多 Sink、按天/按大小轮转、CC::Log 门面 | [`include/Logging/README.md`](include/Logging/README.md) |

> `include/Production/` 目前为空目录，预留生产记录模块，暂无代码与文档。
> 事件总线 `EventBus`、错误管理与应用基类位于主仓 `common/`，以源码方式参与本库编译。

## 目录结构

```
control/
├── CMakeLists.txt          # CenterControl 静态库构建，WOLIF_OFFLINE 开关
├── include/                # 公共头文件，按模块分目录（各含 README）
│   ├── Application/ Config/ Device/ Logging/ Method/
│   ├── Process/ Production/ Recipe/ Scheduler/ vision/
│   └── *.h                 # 旧版兼容头（PLC.h/flexiv.h/srlink.h/camera.h 等）
├── src/                    # 与 include 对应的实现（Method 为 header-only）
├── cmake/                  # config.h.in 等构建模板
├── docs/                   # 旧版架构 HTML 图与 doxygen 产物（生成内容，勿手改）
├── models/                 # ONNX 模型
└── test/                   # 单元/集成测试
```

## 构建

```bash
# 在线模式（需要现场硬件与厂商 SDK）
cmake -S . -B build -DWOLIF_OFFLINE=OFF
cmake --build build -j

# 离线仿真模式（无硬件、无厂商库，stub 驱动跑通全流程）
cmake -S . -B build_offline -DWOLIF_OFFLINE=ON
cmake --build build_offline -j
```

## 元名命名约定

设备与工艺通过字符串元名在 MethodRegistry 中松耦合：

- 设备侧：`<device>.<read|write>.<signal>`，如 `plc.read.function_state`、`flexiv.get_grind_term`
- 工艺侧：`<unit>.<device>.<set|wait>.<signal>`，如 `grind.plc.wait.function_state`
- 绑定映射由 DeviceLoader 完成：去单元前缀，`set ↔ write`、`wait ↔ read`，其余操作名保持不变

## 文档维护约定

- 修改类结构、关键时序或新增模块时，同步更新对应 `include/<Module>/README.md` 的类图/时序图。
- 图统一使用 Mermaid（`classDiagram` / `sequenceDiagram`），关系符号：`--|>` 继承、`*--` 组合、
  `o--` 聚合、`..>` 依赖；泛型写作 `~T~`。
- `docs/doxygen/` 为生成产物且已在 `.gitignore` 中，不要手工编辑或提交。
