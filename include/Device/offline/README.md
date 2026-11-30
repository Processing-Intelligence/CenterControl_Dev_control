# offline 离线仿真驱动

`WOLIF_OFFLINE=1` 编译时替代真实驱动的桩实现家族（header-only，不链接 snap7/RDK/SR7Link 等厂商库）。
每个 stub 与真实驱动实现相同的 `IDeviceExt + IMethodProvider` 契约、注册**完全相同的元名**，
工艺层与 UI 层无感知，便于无硬件调试、单元测试与 CI。

## 类图

```mermaid
classDiagram
    class IDeviceExt {
        <<interface>>
        +Open() bool
        +Close()
        +RegisterMethods()
        +UnregisterMethods()
    }
    class IMethodProvider {
        <<interface>>
        +Methods() vector~MethodEntry~
    }
    class StubPlcDriver {
        -map~string,vector~uint8~~ writes_
        +DataPoints() 内置仿真点表
        +Read() 恒定返回 6/1 等通过值
        +Write() 记录最后写入
        +LastWrite(id) bool
    }
    class StubFlexivDriver {
        -HandleFlexivRequest(req)
        9 个 flexiv.* 元名
        终止信号恒返回 4
    }
    class StubSrlinkDriver {
        -HandleSrlRequest(req)
        get.link/online.*/single 等全套元名
        单条测量返回正弦模拟轮廓
    }
    class StubVisionDriver {
        vision.read.capture_offset
        返回 0.001 一次收敛
    }
    IDeviceExt <|.. StubPlcDriver
    IDeviceExt <|.. StubFlexivDriver
    IDeviceExt <|.. StubSrlinkDriver
    IDeviceExt <|.. StubVisionDriver
    IMethodProvider <|.. StubPlcDriver
    IMethodProvider <|.. StubFlexivDriver
    IMethodProvider <|.. StubSrlinkDriver
    IMethodProvider <|.. StubVisionDriver

    class PointTableStrategy
    class SemanticStrategy
    StubPlcDriver o-- PointTableStrategy : "plc" 点表
    StubPlcDriver o-- SemanticStrategy : open/close
    StubFlexivDriver o-- SemanticStrategy
    StubSrlinkDriver o-- SemanticStrategy
    StubVisionDriver o-- SemanticStrategy

    class EventBus
    StubFlexivDriver ..> EventBus : 订阅 flexiv.req 回 resp
    StubSrlinkDriver ..> EventBus : 订阅 srlink.req 回 resp
    StubPlcDriver ..> EventBus : 上下线广播
```

## 时序图

### 1. 离线启动与工艺等待放行

```mermaid
sequenceDiagram
    participant DM as DeviceManager
    participant Stub as StubPlcDriver
    participant Bus as EventBus
    participant Reg as MethodRegistry
    participant Unit as 工艺单元

    DM->>Stub: RegisterMethods()
    Stub->>Reg: PointTableStrategy 注册 plc.read.*/write.* 仿真回调
    DM->>Stub: Open()
    Stub->>Bus: publish(DeviceOnlineEvent, 127.0.0.1)
    Stub-->>DM: true（恒成功）
    Unit->>Reg: look_up("plc.read.function_state")
    Reg-->>Unit: 回调
    Unit->>Stub: Read()
    Stub-->>Unit: 6（PrepareNode 等待值，直接放行）
    Note over Unit,Stub: work_state=1、tool_pos_state=1、flexiv_state=6 均为让流程跑通的预设值
```

### 2. UI 请求经事件总线的离线闭环（Flexiv/SRLink）

```mermaid
sequenceDiagram
    participant UI as HMI
    participant Bus as EventBus
    participant Stub as StubFlexivDriver / StubSrlinkDriver
    participant Reg as MethodRegistry

    UI->>Bus: publish(FlexivRequestEvent/SrlRequestEvent, action)
    Bus->>Stub: HandleXxxRequest(req)
    Stub->>Reg: look_up 对应仿真元名
    Reg-->>Stub: 桩回调（模拟成功/正弦轮廓/固定坐标）
    Stub->>Bus: publish(ResponseEvent, ok=true, 模拟数据与提示文案)
    Bus-->>UI: resp 驱动界面刷新
```

## 维护要点

- 新增真实驱动元名时，**同名 stub 必须同步补齐**，否则离线构建工艺链路会在 `look_up` 处拿到空回调。
- 桩返回值以"让工艺等待条件一次通过"为原则（状态码 6/1、offset 0.001、rc=0），不要在桩内复现真实算法。
- stub 全部 header-only，Open 只发事件不碰任何厂商 SDK。
