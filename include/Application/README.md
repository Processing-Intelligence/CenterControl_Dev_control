# Application 应用装配模块

无 GUI 的控制台程序入口。通用生命周期与子系统装配在主仓 `common/Application/ApplicationBase`
（init → run → shutdown），本模块的 `ConsoleApplication` 只负责命令行参数解析与 stdin 交互循环，
把外部请求翻译为 Scheduler 命令，是整个 control 库的最薄组装层。

- 命名空间：`wolif::app`
- 本模块文件：`console_application.h` / `src/Application/console_application.cpp`
- 基类边界：`ApplicationBase` 位于主仓 `common/Application/`，不在本子模块内，本文一并说明其装配逻辑

## 类图

```mermaid
classDiagram
    class ApplicationBase {
        <<common/Application 外部基类>>
        #atomic~bool~ stop_flag_
        #unique_ptr~UnitRegistry~ registry_
        #unique_ptr~Scheduler~ scheduler_
        +init()
        +run()* void
        +shutdown()
        +stop()
        +reloadConfig(err) bool
        #probeDevices()
        #registerUnits()
    }
    class ConsoleApplication {
        -vector~string~ tasks_
        +parse(argc,argv)
        +run() override
    }
    ApplicationBase <|-- ConsoleApplication

    class EventBus
    class AppConfig
    class DeviceManager
    class ProcessUnitFactory
    class UnitRegistry
    class DeviceLoader
    class Scheduler
    class Command {
        SingleUnitCommand 等
    }
    ApplicationBase ..> EventBus : 启停/订阅
    ApplicationBase ..> AppConfig : Load/Save/快照
    ApplicationBase ..> DeviceManager : probe + InitAll
    ApplicationBase ..> ProcessUnitFactory : ListAll/Create
    ApplicationBase *-- UnitRegistry
    ApplicationBase ..> DeviceLoader : registerUnit/loadAll
    ApplicationBase *-- Scheduler
    ConsoleApplication ..> Command : 解析任务后提交
    ConsoleApplication ..> Scheduler : submit
```

## 时序图

### 1. init 启动装配全链路

```mermaid
sequenceDiagram
    participant Main as main()
    participant App as ApplicationBase
    participant Bus as EventBus
    participant Cfg as AppConfig
    participant DM as DeviceManager
    participant Fac as ProcessUnitFactory
    participant DL as DeviceLoader
    participant Sch as Scheduler

    Main->>App: init()
    App->>Bus: start()
    App->>Cfg: Load()（缺文件首启落默认）
    App->>App: probeDevices()
    alt WOLIF_OFFLINE
        App->>DM: 全部 Add<StubXxxDriver>
    else 在线模式
        App->>App: 对各 IP 做 TCP 探测，可达 Add 真实驱动，否则降级 stub
    end
    App->>DM: InitAll()（先注册元名再 Open）
    Note over App,Fac: 单元已由 WOLIF_REGISTER_PROCESS_UNIT 静态自注册<br/>(--whole-archive 保证目标文件不被丢弃)
    loop 工厂 ListAll 每个单元
        App->>Fac: Create(id)
        App->>App: applyConfigToUnit 灌入配置参数
        App->>App: registry_.registerUnit(name, unit)
        App->>DL: registerUnit(unit) 登记依赖
    end
    App->>DL: loadAll() 首轮元名绑定
    App->>Sch: 注入 registry + SimpleRuleEngine，构造并 start()
    App->>Bus: 订阅 RequestMethods、配置 CRUD 等事件
```

### 2. Console 运行：命令行任务与 stdin 交互

```mermaid
sequenceDiagram
    participant User as 操作员/脚本
    participant CA as ConsoleApplication
    participant Sch as Scheduler
    participant Cfg as AppConfig

    User->>CA: parse(argc,argv)
    Note over CA: 解析 -t/--task 逗号分隔清单<br/>如 ./cc --task run,1,2,grind
    CA->>CA: run()
    loop 每个 task
        CA->>Sch: submit(SingleUnitCommand{name,data=1})
        Note over Sch: 非阻塞入队，worker 线程串行执行
        CA->>CA: sleep 200ms 避免连发
    end
    loop stdin 直到 stop_flag 或 EOF
        User->>CA: 输入命令
        alt quit/exit
            CA->>CA: stop() 退出循环
        else reload_config
            CA->>Cfg: 经 reloadConfig 重读 config.json
            alt 有单元正在运行/连接字段被改
                Cfg-->>CA: 拒绝并返回原因
            else 空闲且安全
                Cfg-->>CA: 重新应用到空闲单元
            end
        else help/?/未知
            CA->>User: 打印帮助
        end
    end
```

### 3. shutdown 与热重载防护

```mermaid
sequenceDiagram
    participant CA as ConsoleApplication
    participant Cam as CameraDriver
    participant Sch as Scheduler
    participant Bus as EventBus
    participant Cfg as AppConfig

    CA->>Cam: ① 先 Close 相机采集/看门狗线程
    Note over Cam,Bus: 必须在 Bus 停止前关相机，<br/>保证最后帧事件不会发到已停的总线
    CA->>Sch: ② stop() 停止 worker 并 join
    CA->>Bus: ③ 最后 stop() 事件总线
    CA->>Cfg: ④ Save/SaveData 持久化，UI 编辑跨重启保留

    Note over CA,Cfg: 热重载 reloadConfig 的两道闸门
    CA->>Sch: isBusy()
    alt currentUnit 非空
        Sch-->>CA: 拒绝：需先结束或急停
    end
    CA->>Cfg: 重读并对比新旧快照
    alt PLC/Flexiv/Srlink 的 ip/port 等连接字段变化
        Cfg-->>CA: 拒绝：驱动已建连，需重启进程
    end
```

## 关键设计说明

| 机制 | 说明 |
| --- | --- |
| 模板方法生命周期 | 基类固定 init/run/shutdown 骨架，run 为纯虚；控制台实现 stdin 循环，未来 GUI 子类可换成 Qt 事件循环 |
| 装配与逻辑分离 | ConsoleApplication 不含任何业务/设备知识，只做参数解析与命令提交，所有子系统由基类统一组装 |
| 探测式选型 | 在线模式先 TCP 探活再决定真实驱动或 stub，离线宏则整批 stub，工艺与调度代码对此无感知 |
| 热重载约束 | 仅空闲时允许 reload，且 IP/端口等连接类字段变更被阻断（需重启），非连接参数可安全重放到空闲单元 |
| 严格关闭顺序 | 相机 → 调度器 → 事件总线 → 配置落盘，避免线程向已停总线发事件、保证 UI 修改不丢 |
| 静态注册依赖 | 工艺单元靠静态初始化自注册，链接须带 `--whole-archive`，否则未被显式引用的单元目标文件会被丢弃 |
