# Process 工艺单元模块

把生产工艺拆成可复用的**工序单元（ProcessUnit）→ 节点（ProcessNode）两级序列**：单元在构造期组装
自己的节点链，运行时按序驱动；设备能力不直接依赖驱动类，而是以元名为契约从 MethodRegistry 绑定成
`std::function` 依赖（Deps 注入）。单元经工厂宏静态自注册，支持按 id 从配方/JSON 动态实例化。

- 命名空间：`wolif::process`
- 源文件：`src/Process/`

## 类图

```mermaid
classDiagram
    class INodeAction {
        <<interface>>
        +do_execute()* int
    }
    class NodeState {
        <<enum>>
        IDLE/RUNNING/SUCCESS
        FAILED/TIMEOUT/SKIPPED
    }
    class NodeResult {
        +bool success
        +int error_code
        +string error_msg
        +OK()$ / Fail(code,msg)$
    }
    class ProcessNode {
        <<abstract 模板方法>>
        #string id_/name_
        #NodeState state_
        +do_execute() int 「final」
        +pre_execute()* int
        #execute()* int
        +post_execute()* int
        +reset()*
        +GetElapsedMs() double
    }
    INodeAction <|.. ProcessNode
    ProcessNode ..> NodeState
    ProcessNode ..> NodeResult

    class ConditionNode {
        execute() 仅求值条件
    }
    class SpinNode {
        -vector~ConditionNode~ condition_nodes_
        -vector~ProcessNode~ execute_nodes_
        +add_condition_node()
        +add_execute_node()
    }
    ProcessNode <|-- ConditionNode
    ProcessNode <|-- SpinNode
    SpinNode o-- ConditionNode : 轮询条件
    SpinNode o-- ProcessNode : 命中后动作

    class UnitState {
        <<enum>>
        IDLE/RUNNING/SUCCESS
        FAILED/ABORTED
    }
    class ProcessUnit {
        #string id_/name_
        #vector~shared_ptr~ProcessNode~~ nodes_
        #UnitState state_
        #atomic~bool~ abort_
        +AddNode(node)
        +Run() NodeResult
        +Abort() / Reset() / Rollback()
        +getDeps() vector~string~
        +bindDepsFromRegistry()
        #waitFor()/waitForEither()
        #publishState()/publishNodeState()
    }
    ProcessUnit o-- ProcessNode : 有序节点链
    ProcessUnit ..> UnitState

    class XxxDeps {
        <<各单元依赖结构>>
        一组 std::function 设备回调
        + config 参数（ip/timeout/...）
    }
    class PrecisionLocalizationUnit { id=1 precision_localization }
    class CoarseLocalizationUnit { id=2 coarse_localization }
    class RotateUnit { id=3 rotate }
    class GrindUnit { id=4 grind }
    class CutUnit { id=5 cut }
    class ToolChangeUnit { id=6 tool change }
    class ToolInspectionUnit { id=7 tool_inspection }
    class FlipWorkpieceUnit { id=8 flip_workpiece }
    class FinishWorkpieceUnit { id=9 finish_workpiece }
    ProcessUnit <|-- PrecisionLocalizationUnit
    ProcessUnit <|-- CoarseLocalizationUnit
    ProcessUnit <|-- RotateUnit
    ProcessUnit <|-- GrindUnit
    ProcessUnit <|-- CutUnit
    ProcessUnit <|-- ToolChangeUnit
    ProcessUnit <|-- ToolInspectionUnit
    ProcessUnit <|-- FlipWorkpieceUnit
    ProcessUnit <|-- FinishWorkpieceUnit
    GrindUnit o-- XxxDeps : GrindDeps
    ToolChangeUnit o-- XxxDeps : ToolChangeDeps

    class ProcessUnitFactory {
        <<singleton>>
        -map~string,FactoryInfo~ factories_
        -map~type_index,string~ type_to_id_
        +Register~T~(id,name)
        +Create(id) shared_ptr~ProcessUnit~
        +ListAll()/Has()/GetIdByInstance()
    }
    ProcessUnitFactory ..> ProcessUnit : 创建
    class RegMacro {
        <<macro>>
        WOLIF_REGISTER_PROCESS_UNIT
        静态初始化期自注册
    }
    RegMacro ..> ProcessUnitFactory

    class EventBus
    class MethodRegistry
    ProcessUnit ..> EventBus : process.<id>.state / node 状态
    ProcessUnit ..> MethodRegistry : look_up 绑定 Deps
```

## 时序图

### 1. 静态自注册与按 id 创建

```mermaid
sequenceDiagram
    participant Init as 程序加载/静态初始化
    participant Macro as WOLIF_REGISTER_PROCESS_UNIT
    participant Fac as ProcessUnitFactory
    participant Caller as 配方解释器/Scheduler

    Init->>Macro: 每个编译单元的 lambda 执行
    Macro->>Fac: Register<GrindUnit>("4","grind")
    Note over Fac: 保存默认构造 lambda 与 type_index 反向索引
    Caller->>Fac: Create("4")
    alt id 已注册
        Fac->>Fac: 调构造 lambda make_shared<GrindUnit>()
        Fac-->>Caller: 新单元实例（构造函数内已组装好节点链）
    else 未知 id
        Fac-->>Caller: nullptr
    end
```

### 2. 依赖绑定：元名 → std::function

```mermaid
sequenceDiagram
    participant DL as DeviceLoader
    participant Unit as XxxUnit
    participant Reg as MethodRegistry
    participant Drv as 设备驱动回调

    DL->>Unit: getDeps() 取得依赖元名清单
    loop 每个元名（如 grind.plc.set.function）
        DL->>Unit: bindDepsFromRegistry()
        Unit->>Reg: look_up<签名>(meta)
        alt 驱动在线、元名存在
            Reg-->>Unit: 可调用回调（内部指向驱动 Read/Write）
        else 未注册
            Reg-->>Unit: 空
            Unit->>Unit: 安装默认 no-op stub，保证工艺可装配
        end
    end
    Note over Unit,Drv: 单元此后只持有 std::function，<br/>与具体驱动类完全解耦
```

### 3. Run 主流程：顺序执行、失败短路、协作中止

```mermaid
sequenceDiagram
    participant Sch as Scheduler
    participant U as ProcessUnit
    participant N as ProcessNode
    participant Bus as EventBus

    Sch->>U: Run()
    U->>Bus: publishState(RUNNING)
    loop nodes_ 顺序遍历（节点边界检查 abort_）
        alt Abort()/急停已置位
            U->>Bus: publishState(ABORTED)
            U-->>Sch: 返回中止结果
        end
        U->>Bus: publishNodeState(i, RUNNING)
        U->>N: do_execute()「final 模板」
        N->>N: pre_execute() → execute() → post_execute()，记录耗时
        alt 返回 0
            N-->>U: 成功
            U->>Bus: publishNodeState(i, SUCCESS)
        else 返回非 0
            N-->>U: 错误码
            U->>Bus: publishNodeState(i, FAILED, code)
            U->>Bus: publishState(FAILED, code)
            U-->>Sch: NodeResult::Fail(code,msg) 短路终止
        end
    end
    U->>Bus: publishState(SUCCESS)
    U-->>Sch: NodeResult::OK()
```

### 4. SpinNode 轮询：等待 PLC/机器人状态

```mermaid
sequenceDiagram
    participant U as 单元节点链
    participant Spin as SpinNode
    participant Cond as ConditionNode
    participant Act as 挂载的执行节点
    participant Reg as MethodRegistry 读回调

    U->>Spin: do_execute()
    loop 超时窗口内反复轮询
        loop 每个 ConditionNode
            Spin->>Cond: execute()
            Cond->>Reg: 调用读回调（如 plc.read.function_state）
            Reg-->>Cond: 当前值
            alt 命中目标条件
                Cond-->>Spin: 成立
                Spin->>Act: 依次执行关联动作节点
                Spin-->>U: 0 成功退出
            end
        end
    end
    Note over Spin: 窗口耗尽无一命中 → 状态 TIMEOUT，返回非 0
```

## 关键设计说明

| 机制 | 说明 |
| --- | --- |
| 两级序列 | Unit 是可复用工序（9 种，id 1–9），Node 是单步动作；单元构造期固定节点拓扑，运行期只驱动 |
| 模板方法 | ProcessNode.do_execute 为 final，统一包裹前置/执行/后置钩子、状态迁移与耗时统计，子类只填 execute |
| 轮询节点 | SpinNode 组合条件节点与动作节点，条件满足才触发动作并退出，超时进入 TIMEOUT，用于等 PLC/机器人信号 |
| 函数式 DI | 每单元一个 XxxDeps，全部设备能力以 std::function 持有；离线/设备缺失时回退 no-op，单元可独立单测 |
| 自注册工厂 | 宏在静态初始化期登记 id→构造器，新增单元只需继承+一行宏，配方侧按字符串 id 即可创建 |
| 协作式中止 | abort_ 为原子标志，只在节点边界检查，当前节点一定跑完，不会在硬件动作中途被切断 |
| 全程可观测 | 单元与节点状态均发 EventBus（`process.<id>.state`、`process.<id>.node.<i>.state`），HMI 可前缀通订 |
