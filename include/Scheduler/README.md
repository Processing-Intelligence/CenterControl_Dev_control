# Scheduler 调度模块

系统的运行中枢：单工作线程**命令队列**串行派发请求，命令以 Command 模式自包含执行逻辑；
通过 UnitRegistry 寻址工艺单元、RuleEngine 做规则决策（当前内置简单规则，预留 JSON/AI 引擎），
DeviceLoader 负责把设备元名动态绑定到单元依赖，并随设备上下线热插拔。

- 命名空间：`wolif::scheduler`
- 源文件：`src/Scheduler/`
- 上游协作：[`Process/`](../Process/README.md) 单元、[`Method/`](../Method/README.md) 注册表、[`Device/`](../Device/README.md) 上下线事件

## 类图

```mermaid
classDiagram
    class Command {
        <<interface>>
        +type()* string
        +execute(ctx)*
    }
    class RunProcessCommand {
        +vector~int~ process_list
        按序执行多个单元
    }
    class SingleUnitCommand {
        +string unit_name
        +int32_t data
    }
    class EstopCommand {
        +string source
        立即中止当前单元
    }
    class StopCommand {
        优雅停止/暂停
    }
    Command <|-- RunProcessCommand
    Command <|-- SingleUnitCommand
    Command <|-- EstopCommand
    Command <|-- StopCommand

    class Scheduler {
        -unique_ptr~UnitRegistry~ units_
        -unique_ptr~RuleEngine~ rules_
        -unique_ptr~SchedulerContext~ ctx_
        -queue~shared_ptr~Command~~ queue_
        -thread worker_
        -atomic running_/paused_
        -mutex/cv
        +start()/stop()
        +submit(cmd) 线程安全非阻塞
        +isBusy() bool
        -workerLoop()
    }
    Scheduler o-- Command : 排队
    Scheduler *-- UnitRegistry
    Scheduler *-- RuleEngine
    Scheduler *-- SchedulerContext

    class SchedulerContext {
        -UnitRegistry& units_
        -RuleEngine& rules_
        -string current_unit_
        +setCurrentUnit()
        +currentUnit()
    }
    SchedulerContext ..> UnitRegistry : 引用
    SchedulerContext ..> RuleEngine : 引用

    class Action {
        +string action
        run_unit/wait_success/abort/publish
        +string unit
        +int32_t param
    }
    class RuleContext {
        <<struct Context>>
        current_unit/current_state
        last_event_*
    }
    class RuleEngine {
        <<interface 策略>>
        +evaluate(ctx)* vector~Action~
        +loadRules(path)* bool
    }
    class SimpleRuleEngine {
        +int32_t wear_threshold
        检测合格且磨损超阈→换刀
    }
    RuleEngine <|.. SimpleRuleEngine
    RuleEngine ..> Action
    RuleEngine ..> RuleContext

    class UnitRegistry {
        -map~string,shared_ptr~ProcessUnit~~ units_
        +registerUnit(name,unit)
        +find(name) ProcessUnit*
        +listNames()
    }
    class UnitProxy {
        -ProcessUnit* unit_ 非持有
        -atomic~UnitState~ cached_state_
        +run(param) NodeResult
        +abort()
        +refreshState()
    }
    UnitRegistry o-- ProcessUnit : 拥有实例
    UnitProxy ..> ProcessUnit : 代理访问

    class DeviceLoader {
        <<singleton>>
        -map deps_/available_/device_methods_
        -vector units_
        +registerDeps/loadAll()
        +loadDevice(name)/unloadDevice(name)
        +isAvailable(method) bool
        +resolveMetaName(p)$
        +bindSet/bindRead/bindWait/bindMethod()$
        +autoBindRead/autoBindWrite()$
    }
    class UnitDeps {
        +string unit_name
        +vector~string~ methods
    }
    DeviceLoader o-- UnitDeps
    DeviceLoader ..> ProcessUnit : 驱动 bindDepsFromRegistry

    class MethodRegistry
    class EventBus
    DeviceLoader ..> MethodRegistry : look_up/has
    DeviceLoader ..> EventBus : 响应 device.online/offline
    Command ..> SchedulerContext : execute
```

## 时序图

### 1. 命令入队与单线程串行派发

```mermaid
sequenceDiagram
    participant HMI as HMI/外部线程
    participant Sch as Scheduler
    participant Q as 命令队列(mtx+cv)
    participant W as worker 线程
    participant Cmd as Command
    participant Ctx as SchedulerContext

    HMI->>Sch: submit(cmd) 非阻塞加锁入队
    Sch->>Q: push + notify_one
    Note over W: start() 后常驻循环
    W->>Q: wait 直到有命令且未暂停
    Q-->>W: 队首 cmd 出队
    W->>Ctx: setCurrentUnit(目标单元名)
    W->>Cmd: execute(Ctx)
    Cmd-->>W: 执行完毕
    W->>Ctx: 清空 currentUnit
    Note over W: 继续取下一条，命令之间天然串行、无并发竞争
```

### 2. 工艺执行与规则联动

```mermaid
sequenceDiagram
    participant W as worker
    participant Cmd as RunProcessCommand
    participant Ctx as SchedulerContext
    participant Reg as UnitRegistry
    participant Proxy as UnitProxy
    participant Unit as ProcessUnit
    participant Rule as RuleEngine

    W->>Cmd: execute(ctx)
    loop process_list 中每个 unit id
        Cmd->>Ctx: setCurrentUnit(name)
        Cmd->>Reg: find(name)
        Reg-->>Cmd: ProcessUnit*
        Cmd->>Proxy: run(param)
        Proxy->>Unit: Run()（节点链执行，状态发 EventBus）
        Unit-->>Proxy: NodeResult
        Proxy->>Proxy: refreshState() 缓存原子状态
        Cmd->>Rule: evaluate(最新 Context 快照)
        Rule-->>Cmd: vector~Action~（如 run_unit/abort/publish）
        alt 动作要求追加/中止
            Cmd->>Reg: 按 Action.unit 寻址并继续执行或中止
        end
        alt 单元失败或 Action=abort
            Cmd-->>W: 提前结束本批
        end
    end
```

### 3. 设备上下线驱动的依赖热绑定

```mermaid
sequenceDiagram
    participant Bus as EventBus
    participant DL as DeviceLoader
    participant Reg as MethodRegistry
    participant Unit as ProcessUnit

    Note over DL: 启动期 registerDeps 声明每个单元所需元名，loadAll 首轮绑定
    Bus->>DL: DeviceOnlineEvent(name)
    DL->>DL: loadDevice(name)
    loop 该设备提供的每个元名
        DL->>DL: resolveMetaName: grind.plc.wait.x → plc.read.x（set→write, wait→read）
        DL->>Reg: look_up<签名>(设备侧元名)
        alt 存在
            Reg-->>DL: 回调 → available_ 置真，单元 bindDepsFromRegistry 装入
        else 缺失
            Reg-->>DL: 空 → 回退 no-op stub，工艺仍可装配
        end
    end
    Bus->>DL: DeviceOfflineEvent(name)
    DL->>DL: unloadDevice(name) 对应 available_ 置假
    Note over Unit,DL: 单元调用前可 isAvailable 检查；<br/>急停 EstopCommand 则直接经 Proxy.abort() 置中止标志
```

## 关键设计说明

| 机制 | 说明 |
| --- | --- |
| 单线程 worker | 所有工艺命令在唯一工作线程串行执行，提交方零阻塞，从根上避免多单元并发抢设备 |
| 命令模式 | 请求封装成对象（整条流程/单单元/急停/停止），Scheduler 不需知道具体业务，新增动作只需加 Command 子类 |
| 暂停语义 | paused_ 标志让 worker 在队列上等待，不打断已在执行的节点；急停则绕过队列直置单元 abort |
| 规则可替换 | RuleEngine 是策略接口，当前 SimpleRuleEngine 硬编码演示，后续可换 JSON 规则或 AI 引擎而不动 Scheduler |
| 代理与注册表 | UnitRegistry 拥有单元实例按名寻址；UnitProxy 增加状态缓存/拦截层，为日志、计时、策略校验预留切面 |
| 元名映射 | 工艺侧 `<单元>.<设备>.set/wait.<信号>` 自动解析为设备侧 `<设备>.write/read.<信号>`，两端命名解耦 |
| 热插拔 | 订阅上下线事件动态绑定/解绑，设备离线时方法降级为 stub 并标记不可用，恢复后自动重新绑定 |
