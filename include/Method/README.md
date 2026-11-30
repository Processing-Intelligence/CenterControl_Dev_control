# 元名（Meta Name）注册表 —— 维护说明

> 配套文件：`Method/meta.h`（元名常量定义）
> 用途：设备层与工艺层通过"元名"解耦——**设备注册什么、工艺查什么，双方互不感知**。
> 维护者请先读本文件，再改 `meta.h`。

---

## 1. 机制说明

元名 = 一个带命名空间的**字符串标识**，对应一个可调用方法（`std::function`，签名由注册方定义）。

```
设备层（驱动）            MethodRegistry            工艺层（Unit/Node）
PLCDevice  ──注册──▶  plc.read.function_state  ◀──Lookup──  CutActionNode
FlexivDevice──注册──▶  flexiv.get_grind_term    ◀──Lookup──  GrindTerminationNode
ToolMagazine──注册──▶  tool.get_grind_pos       ◀──Lookup──  ToolChangeGetPosNode
```

- **注册**：设备/Unit 启动时 `Register<Sig>(元名, 函数)`，写入全局注册表（线程安全）。
- **查询**：Node 执行时 `Lookup<Sig>(元名)`，返回空 `std::function` 表示**未注册或签名不匹配** → 工艺应判空并返回失败码（安全降级）。
- **解耦收益**：换真 PLC / 仿真桩 / 测试 mock，元名不变，工艺层代码零改动。

---

## 2. 两层元名体系

| 层 | 命名域 | 谁注册 | 注册时机 | 作用 |
|---|---|---|---|---|
| **设备级** | `plc.*` `flexiv.*` `aubo.*` `rotary.*` `tool.*` `srlink.*` `vision.*` | 设备驱动（`RegisterDeviceMethods(dev)`） | `Open()` 成功后一次 | 真实执行者（读点/写点/语义操作） |
| **工艺级** | `grind.*` `cut.*` `rotate.*` `tool_change.*` `tool_inspection.*` `coarse.*` `precision.*` | 各 Unit 构造时 | 构造即注册 | 工艺编排接口，内部**委托设备级元名** |

> 原则：跨 Unit 重复的能力（设功能、等状态、触发 Flexiv…）**下沉到设备级**；工艺级只保留本工艺专属的编排（`grind.set_pwm`、`precision.validate`、`coarse.capture_offset`…）。

---

## 3. 命名规范（新增元名必须遵守）

```
<域>.<动词>.<对象>
```

- **域**：固定前缀（见 §2 两层体系）。
- **动词**：`set` / `get` / `wait` / `read` / `write` / `open` / `close` / `is` / `force_set` / `capture` / `save` / `clear` / `replenish` / `move` / `init` …
- **对象**：与源码 deps 字段名一致（去掉 `_` 后缀），便于反查。例：字段 `set_prog_num_` → `tool_change.set_prog_num`。
- **禁止**：不同 Unit 用相同前缀（会互相覆盖）；同一元名注册不同签名（`any_cast` 失败返回空，难排查）。

常量命名：`k<域><动词><对象>`，例：`kPlcWriteMotorPwmCmd`。

---

## 4. 全量元名清单（与 `meta.h` 一一对应，共 116 个）

### 4.1 设备级（40 个）

**PLC —— `plc.*`**（20）

| 元名 | 常量 | 签名 |
|---|---|---|
| `plc.open` | `kPlcOpen` | `bool(string, int, int)` |
| `plc.close` | `kPlcClose` | `void()` |
| `plc.read.function_state` | `kPlcReadFunctionState` | `uint8_t()` |
| `plc.read.aubo_state` | `kPlcReadAuboState` | `uint8_t()` |
| `plc.read.rotary_state` | `kPlcReadRotaryState` | `uint8_t()` |
| `plc.read.work_state` | `kPlcReadWorkState` | `uint8_t()` |
| `plc.read.flexiv_state` | `kPlcReadFlexivState` | `uint8_t()` |
| `plc.read.error_state` | `kPlcReadErrorState` | `uint8_t()` |
| `plc.read.tool_pos_state` | `kPlcReadToolPosState` | `uint8_t()` |
| `plc.read.motor_params` | `kPlcReadMotorParams` | `int(map<string,double>&)` |
| `plc.write.function` | `kPlcWriteFunction` | `void(uint8_t)` |
| `plc.write.aubo_tpos` | `kPlcWriteAuboTpos` | `void(uint8_t)` |
| `plc.write.rotary_tpos` | `kPlcWriteRotaryTpos` | `void(int32_t)` |
| `plc.write.rotary_trig` | `kPlcWriteRotaryTrig` | `void(uint8_t)` |
| `plc.write.program_num` | `kPlcWriteProgramNum` | `void(uint8_t)` |
| `plc.write.flexiv_trig` | `kPlcWriteFlexivTrig` | `void(uint8_t)` |
| `plc.write.program_pos` | `kPlcWriteProgramPos` | `void(uint8_t)` |
| `plc.write.work_trig` | `kPlcWriteWorkTrig` | `void(uint8_t)` |
| `plc.write.error` | `kPlcWriteError` | `void(uint8_t)` |
| `plc.write.motor_pwm_cmd` | `kPlcWriteMotorPwmCmd` | `void(int16_t)` |

**Flexiv —— `flexiv.*`**（5）

| 元名 | 常量 | 签名 |
|---|---|---|
| `flexiv.open` | `kFlexivOpen` | `int(string, int)` |
| `flexiv.close` | `kFlexivClose` | `void()` |
| `flexiv.get_grind_term` | `kFlexivGetGrindTerm` | `uint8_t(vector<double>, double, atomic<int>&)` |
| `flexiv.get_cut_term` | `kFlexivGetCutTerm` | `uint8_t(double, atomic<int>&)` |
| `flexiv.test` | `kFlexivTest` | `int()` |

**Aubo / Rotary —— `aubo.*` `rotary.*`**（5）

| 元名 | 常量 | 签名 |
|---|---|---|
| `aubo.move` | `kAuboMove` | `void(int)` |
| `aubo.state` | `kAuboState` | `bool(int,int)` |
| `rotary.move` | `kRotaryMove` | `void(int32_t)` |
| `rotary.trig` | `kRotaryTrig` | `void(int)` |
| `rotary.state` | `kRotaryState` | `bool(int32_t,int)` |

**ToolMagazine —— `tool.*`**（7）

| 元名 | 常量 | 签名 |
|---|---|---|
| `tool.init` | `kToolInit` | `int(string)` |
| `tool.get_grind_pos` | `kToolGetGrindPos` | `uint16_t()` |
| `tool.get_cut_pos` | `kToolGetCutPos` | `uint16_t()` |
| `tool.get_pos` | `kToolGetPos` | `uint16_t(uint16_t)` |
| `tool.replenish` | `kToolReplenish` | `void(uint16_t)` |
| `tool.clear` | `kToolClear` | `void(uint16_t)` |
| `tool.save` | `kToolSave` | `int()` |

**SRLink —— `srlink.*`**（3）

| 元名 | 常量 | 签名 |
|---|---|---|
| `srlink.get_link` | `kSrlGetLink` | `tuple<int,int>(string, double, double, vector<int>&, vector<int>&)` |
| `srlink.get_link_error_correction` | `kSrlGetLinkErrorCorrection` | `tuple<int,vector<double>>(string, vector<int>&, vector<int>&)` |
| `srlink.get_link_high` | `kSrlGetLinkHigh` | `tuple<int,double>(string, vector<int>&, vector<int>&)` |

**Vision —— `vision.*`**（1）

| 元名 | 常量 | 签名 |
|---|---|---|
| `vision.get_image` | `kVisionGetImage` | `tuple<int,int>(string, int, double, double, int)` |

### 4.2 工艺级（76 个）

**grind.*（打磨）**（13）：`grind.open` `grind.set_func` `grind.set_pwm` `grind.set_prog` `grind.set_error` `grind.wait_func_state` `grind.set_flexiv_trig` `grind.force_set_flexiv_trig` `grind.wait_flexiv_state` `grind.get_termination` `grind.close` `grind.is_run` `grind.sleep`

**cut.*（切割）**（10）：`cut.open` `cut.set_func` `cut.wait_func_state` `cut.set_prog` `cut.set_flexiv_trig` `cut.wait_flexiv_state` `cut.get_termination` `cut.close` `cut.is_run` `cut.force_set_flexiv_trig`

**rotate.*（变位机旋转）**（5）：`rotate.set_func` `rotate.wait_func_state` `rotate.set_rotary_pos` `rotate.set_rotary_trig` `rotate.wait_rotary_state`

**tool_change.*（换刀）**（10）：`tool_change.get_tool_pos` `tool_change.set_func` `tool_change.wait_func_state` `tool_change.set_prog_num` `tool_change.set_prog_pos` `tool_change.set_flexiv_trig` `tool_change.wait_tool_pos_state1` `tool_change.is_run` `tool_change.wait_tool_pos_state2` `tool_change.wait_flexiv_state`

**tool_inspection.*（刀具检测）**（8）：`tool_inspection.set_func` `tool_inspection.wait_func_state` `tool_inspection.set_prog` `tool_inspection.set_flexiv_trig` `tool_inspection.wait_flexiv_state` `tool_inspection.wait_flexiv_state2` `tool_inspection.is_flexiv_state` `tool_inspection.change_tool_state`

**coarse.*（粗定位）**（9）：`coarse.set_function` `coarse.wait_function_state` `coarse.set_aubo_tpos` `coarse.wait_aubo_state` `coarse.set_rotary_trig` `coarse.set_rotary_tpos` `coarse.wait_rotary_state` `coarse.capture_offset`

**precision.*（精定位）**（13）：`precision.is_run` `precision.set_function` `precision.wait_function_state` `precision.set_aubo_tpos` `precision.wait_aubo_state` `precision.get_link` `precision.save_data` `precision.error_check` `precision.validate` `precision.set_rotary_trig` `precision.set_rotary_tpos` `precision.wait_rotary_state` `precision.resistence`

**flip_workpiece.*（翻面）**（4）：`flip_workpiece.set_function` `flip_workpiece.wait_function_state` `flip_workpiece.set_work_trig` `flip_workpiece.wait_work_state`

**finish_workpiece.*（完工）**（4）：`finish_workpiece.set_function` `finish_workpiece.wait_function_state` `finish_workpiece.set_work_trig` `finish_workpiece.wait_work_state`

> 工艺级完整签名以各 Unit 头文件 `XxxDeps` 结构为准（`control/include/Process/*.h`）。工艺级元名与源码 deps 字段的映射：
> `set_func_→set_func` `wait_func_state_→wait_func_state` `set_flexiv_trig_→set_flexiv_trig` `wait_flexiv_state_→wait_flexiv_state` `set_prog_func_→set_prog` `get_termination_signal_→get_termination` `is_run_func_→is_run`…

---

## 5. 注册与查询规则

```cpp
// 注册（设备驱动，Open 成功后调用一次）
auto& reg = MethodRegistry::Instance();
reg.Register<uint8_t()>(meta::kPlcReadFunctionState,
                        [&dev] { return dev.ReadFunctionState(); });

// 查询（Node execute 中）
auto read_state = reg.Lookup<uint8_t()>(meta::kPlcReadFunctionState);
if (!read_state) return -1;          // 未注册/签名不符 → 安全失败
uint8_t v = read_state();
```

硬规则：
1. **签名必须完全一致**（含 `const&`、`atomic<int>&` 等），否则 `any_cast` 失败 → Lookup 返回空。
2. **注册时机**：设备 `Open()` 成功 / Unit 构造时；`Close()` 后应反注册（或保证不再查询）。
3. **生命周期**：注册的 lambda 捕获设备引用时，设备生命周期必须长于注册表（设备建议全局单例）。
4. **同名覆盖**：后注册覆盖先注册（同一设备重新 Open 重复注册无副作用；不同设备同前缀 = bug）。

---

## 6. 新增/修改元名 Checklist（防止维护乱）

- [ ] 1. 改 `meta.h`：加常量（命名按 §3 规范），常量名与元名一一对应
- [ ] 2. 找注册方：设备级 → 对应 `RegisterDeviceMethods()`；工艺级 → 对应 Unit 构造的 `RegisterMethods()`
- [ ] 3. 签名与 `XxxDeps` 字段 / 设备方法签名**逐字符核对**
- [ ] 4. 更新本文件 §4 清单（表格/列表同步增删）
- [ ] 5. 确认无同名冲突（`grep` 元名全工程搜索）
- [ ] 6. 跑 UT（注册-查询-执行三连验证）

## 7. 变更记录

| 日期 | 变更 | 说明 |
|---|---|---|
| 2026-10-07 | 初版 108 个元名 | 7 工艺 Unit + 6 类设备驱动，命名统一为 `域.动词.对象` |
| 2026-10-14 | 新增 flip_workpiece.* / finish_workpiece.* 共 8 个元名 | 落实 FlipWorkpieceUnit(8)/FinishWorkpieceUnit(9)，ErrorCorrectionUnit(10) 待做 |

---

## 8. 类图

> 图中方法名以当前代码为准（`MethodRegistry::instance/regist/look_up/unregist_prefix`）。

```mermaid
classDiagram
    class MetaNames {
        <<header constants>>
        设备级: kPlcWriteFunction / kFlexivGetGrindTerm /
        kSrlGetLink / kToolGetPos ...
        工艺级: kGrindSetFunc / kCutGetTermination /
        kPrecisionValidate ...
        共 100+ 个 inline constexpr char[]
    }

    class MethodRegistry {
        -mutex mtx_
        -unordered_map~string, any~ table_
        +instance() MethodRegistry$
        +regist~Sig~(key, function~Sig~)
        +look_up~Sig~(key) function~Sig~
        +has(name) bool
        +unregist(key) bool
        +unregist_prefix(prefix) size_t
        +all_methods() vector~string~
        +clear()
    }

    class StdAny {
        <<STL 类型擦除>>
        any_cast 签名不符时抛 bad_any_cast
    }
    MethodRegistry o-- StdAny : 表项包装 std::function
    MetaNames ..> MethodRegistry : 提供 key 约定

    class DeviceDrivers {
        <<设备级注册方>>
        PLCDriver / FlexivDriver
        SrlinkDriver / CameraDriver
        ToolMagazine
    }
    class ProcessUnits {
        <<工艺级注册方/调用方>>
        GrindUnit / CutUnit / RotateUnit
        Coarse/Precision/Flip/Finish Unit
    }
    DeviceDrivers ..> MethodRegistry : Open 后 regist 设备级元名
    ProcessUnits ..> MethodRegistry : 构造 regist 工艺级 / 运行 look_up
    ProcessUnits ..> MetaNames : 引用常量
    DeviceDrivers ..> MetaNames : 引用常量
```

## 9. 时序图

### 9.1 设备上线注册（设备级）与 Unit 构造注册（工艺级）

```mermaid
sequenceDiagram
    participant Loader as device_loader
    participant Drv as PLCDriver
    participant Unit as GrindUnit
    participant Reg as MethodRegistry

    Loader->>Drv: Open() 连接成功
    loop 每个设备能力
        Drv->>Reg: regist(kPlcReadFunctionState, function<uint8_t()>)
        Reg->>Reg: 加锁，table_[key] = any(cb)（同名覆盖）
    end
    Unit->>Reg: 构造时 regist(kGrindSetFunc, 编排回调)
    Note over Unit,Reg: 工艺级回调内部再 look_up 设备级元名委托执行
```

### 9.2 工艺运行：look_up 间接派发与安全降级

```mermaid
sequenceDiagram
    participant Node as ProcessNode/Unit
    participant Reg as MethodRegistry
    participant Any as std::any
    participant Drv as 设备驱动

    Node->>Reg: look_up<Sig>(meta 元名)
    Reg->>Reg: 加锁 find(key)
    alt 命中且签名一致
        Reg->>Any: any_cast<function<Sig>>
        Any-->>Reg: 具签名回调
        Reg-->>Node: 非空 function
        Node->>Drv: 调用回调读点/写点/语义操作
        Drv-->>Node: 返回值/状态码
    else key 缺失或签名不匹配
        Any-->>Reg: bad_any_cast（内部吞掉）
        Reg-->>Node: 空 function
        Node->>Node: 判空并返回失败码（离线安全降级，不崩溃）
    end
```

### 9.3 设备下线：前缀批量反注册

```mermaid
sequenceDiagram
    participant Mgr as DeviceManager
    participant Reg as MethodRegistry
    Mgr->>Reg: 驱动 Close 后 unregist_prefix("plc.")
    Reg->>Reg: 加锁遍历，erase 所有同前缀表项
    Reg-->>Mgr: 删除条目数
    Note over Mgr,Reg: 此后 look_up 该域元名统一返回空，工艺进入 stub/报错分支
```
