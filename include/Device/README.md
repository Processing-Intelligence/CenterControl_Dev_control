# Device 设备抽象模块

对 PLC、非夕机器人、线扫相机、海康工业相机等现场设备做统一抽象，通过**策略模式注册元名**接入
`MethodRegistry`，并经 `EventBus` 广播在线/离线/帧事件。编译开关 `WOLIF_OFFLINE` 可在真实驱动与
离线仿真桩之间整体切换，工艺层代码零改动。

- 命名空间：`wolif::device`（旧点表接口在 `wolif::device_abstraction`）
- 源文件：`src/Device/`
- 子目录：[`offline/`](./offline/README.md) 离线仿真桩家族

## 类图

```mermaid
classDiagram
    class DataPoint {
        +string id
        +Access access
        +int db / start / size
        +DataType type
        +string description
    }
    class Access {
        <<enum>> READ / WRITE / RW
    }
    class DataType {
        <<enum>> U8 / I16 / I32
    }
    DataPoint ..> Access
    DataPoint ..> DataType

    class IDevice {
        <<abstract 旧点表接口>>
        +Open()* bool
        +Close()*
        +DataPoints()* vector
        +Read(id,out,size)* bool
        +Write(id,val,size)* bool
    }
    class PLCDevice {
        -TS7Client plc_
        -6 个读写 Hook 回调
        +SetTarget(ip,rack,slot)
    }
    IDevice <|-- PLCDevice : snap7 实现

    class IMethodProvider {
        <<interface mixin>>
        +Methods()* vector~MethodEntry~
    }
    class MethodEntry {
        +string key
        +function registrar
    }
    IMethodProvider ..> MethodEntry

    class IRegisterStrategy {
        <<interface>>
        +Register(dev)*
        +Unregister(dev)*
        +Domain() string
    }
    class PointTableStrategy {
        -string domain_
        -RegPoint~T~(key,dev,dp)
    }
    class SemanticStrategy {
        +Register(dev) dynamic_cast 后批量安装
    }
    IRegisterStrategy <|-- PointTableStrategy
    IRegisterStrategy <|-- SemanticStrategy

    class IDeviceExt {
        <<abstract 统一契约>>
        #vector~shared_ptr~IRegisterStrategy~~ strategies_
        +Open()* bool
        +Close()*
        +AddStrategy(s)
        +RegisterMethods()
        +UnregisterMethods()
        +Domains() vector~string~
        +Read/Write() 默认空实现
    }
    IDeviceExt o-- IRegisterStrategy : 持有多个策略

    class PlcDriver {
        -TS7Client plc_
        -atomic~bool~ error_
        +SetTarget(ip,rack,slot)
    }
    class FlexivDriver {
        -string ip_
        -SubscriptionHandle sub_flexiv_req_
        -HandleFlexivRequest(e)
    }
    class SrlinkDriver {
        -string ip_
        -SubscriptionHandle sub_srl_req_
        -HandleSrlRequest(e)
    }
    class CameraDriver {
        -thread grab_thread_ / watchdog_
        -atomic running_ / reconnect_
        +Capture(dir) string
        +SetOfflineCapture(fn)
        -GrabLoop()
    }
    IDeviceExt <|-- PlcDriver
    IDeviceExt <|-- FlexivDriver
    IDeviceExt <|-- SrlinkDriver
    IDeviceExt <|-- CameraDriver
    IMethodProvider <|.. PlcDriver
    IMethodProvider <|.. FlexivDriver
    IMethodProvider <|.. SrlinkDriver
    IMethodProvider <|.. CameraDriver
    PLCDevice <.. PlcDriver : 复用点表/Hook 思路

    class SrOnlineCamera {
        <<singleton 线扫连续采集>>
        -环形缓冲 imgBuff_/grayBuff_/encBuff_
        -atomic seq_ / singleLink_
        +Instance()$
        +Open/Configure/StartScan/Stop/Close
        +AcquireSingleLink()
        +SetDataConsumer(cb)
        +GetLatestRow()
        -RollDataCallback()$
        -WriteRollData/AdvanceWriteState/BuildFrame
    }
    class ScanFrame {
        +uint64 seq
        +int rows/startRow/totalRows
        +vector profile/intensity/encoder
    }
    class MeasureFns {
        <<free functions>>
        +MeasurePosition(f,...)$
        +MeasureErrorCorrection(f,...)$
        +MeasureHigh(f,...)$
        +DetectStepValley(h,...)$
    }
    SrlinkDriver ..> SrOnlineCamera : 驱动
    SrOnlineCamera ..> ScanFrame : 生产
    MeasureFns ..> ScanFrame : 消费计算

    class DeviceManager {
        <<singleton>>
        -vector~unique_ptr~IDeviceExt~~ devices_
        -IDeviceExt* last_failed_
        +instance()$
        +Add~T~(args) T*
        +InitAll() bool
        +Shutdown()
        +OnDeviceLost(dev)
        +LastFailed()
    }
    DeviceManager o-- IDeviceExt : 拥有生命周期
    class Factory {
        <<device_factory.h>>
        +AddDefaultDevices()$
    }
    Factory ..> DeviceManager : 按 WOLIF_OFFLINE Add
    class StubDrivers {
        <<offline/>>
        StubPlcDriver / StubFlexivDriver
        StubSrlinkDriver / StubVisionDriver
    }
    Factory ..> PlcDriver : 在线构建
    Factory ..> StubDrivers : 离线构建
    StubDrivers ..|> IDeviceExt : 同元名仿真

    class MethodRegistry
    class EventBus
    IRegisterStrategy ..> MethodRegistry : regist/unregist
    IRegisterStrategy ..> EventBus : MethodRegistered 事件
    DeviceManager ..> EventBus : DeviceOffline 事件
    FlexivDriver ..> EventBus : 订阅 req/发布 resp
    CameraDriver ..> EventBus : vision.frame 帧事件
```

## 时序图

### 1. 启动：工厂选型 → 注册元名 → 打开连接

```mermaid
sequenceDiagram
    participant App as ConsoleApplication
    participant Fac as AddDefaultDevices
    participant DM as DeviceManager
    participant Dev as 具体驱动(Plc/Flexiv/Srlink)
    participant St as IRegisterStrategy
    participant Reg as MethodRegistry
    participant Bus as EventBus

    App->>Fac: 启动设备装配
    alt WOLIF_OFFLINE=1
        Fac->>DM: Add<StubXxxDriver>() ×3
    else 在线模式
        Fac->>DM: Add<PlcDriver/FlexivDriver/SrlinkDriver>()
    end
    App->>DM: InitAll()
    loop 每个设备
        DM->>Dev: RegisterMethods()
        alt 点表策略(PLC)
            Dev->>St: PointTableStrategy.Register
            loop 每个 DataPoint
                St->>Reg: regist("plc.read/write.xxx", 读写 lambda)
                St->>Bus: publish(MethodRegisteredEvent)
            end
        else 语义策略(Flexiv/SRLink)
            Dev->>St: SemanticStrategy.Register
            St->>Reg: 遍历 Methods() 逐个安装
        end
        DM->>Dev: Open()
        alt 打开失败
            Dev-->>DM: false → 记录 LastFailed()
            Note over Dev,Reg: 元名仍保留，工艺可走离线回退/重试
        end
    end
    DM-->>App: all_ok
```

### 2. 运行期：工艺层经元名间接调用驱动

```mermaid
sequenceDiagram
    participant Unit as ProcessUnit
    participant Reg as MethodRegistry
    participant St as 注册时捕获的 lambda
    participant Dev as PlcDriver / FlexivDriver
    participant SDK as snap7 / RDK / SR7Link

    Unit->>Reg: look_up<Sig>(meta 元名)
    Reg-->>Unit: std::function 回调
    Unit->>St: 调用回调
    alt 点表路径
        St->>Dev: Read(id,&v,size) / Write(id,&v,size)
        Dev->>SDK: snap7 读写 DB 块（前后置 Hook 被触发）
        SDK-->>Unit: 寄存器值/成功与否
    else 语义路径
        St->>Dev: Methods() 中绑定的语义函数
        Dev->>SDK: OpenModbus / GetTerminationSignal / GetLink
        SDK-->>Unit: 终止信号/测量结果
    end
```

### 3. 线扫连续采集：SDK 回调 → 环形缓冲 → 帧消费

```mermaid
sequenceDiagram
    participant SDK as SR7Link SDK 回调线程
    participant Cam as SrOnlineCamera
    participant Buf as 环形缓冲(写指针不搬数据)
    participant Cb as DataConsumer
    participant Meas as MeasurePosition 等算法

    SDK->>Cam: RollDataCallback(profile,intensity,encoder)
    Cam->>Cam: OnRollData()
    Cam->>Buf: WriteRollData() 逐行写入
    Cam->>Cam: AdvanceWriteState() 推进物理写指针/逻辑行号/seq
    Cam->>Cam: BuildFrame() 快照组装 ScanFrame
    Cam->>Cb: consumer_(ScanFrame)
    Note over Cb,Meas: 单条模式经 AcquireSingleLink 幂等复用连接<br/>测量函数对帧做鲁棒均值/谷检测/mm 标定
    Cb->>Meas: MeasurePosition(frame, mapcoeff,...)
    Meas-->>Cb: (返回码, 位置)
```

### 4. 设备掉线：反注册与事件广播

```mermaid
sequenceDiagram
    participant Watch as 看门狗/检测方
    participant DM as DeviceManager
    participant Dev as IDeviceExt
    participant Reg as MethodRegistry
    participant Bus as EventBus

    Watch->>DM: OnDeviceLost(dev)
    DM->>Dev: UnregisterMethods()
    Dev->>Reg: 各策略 Unregister（语义逐键删/点表前缀删）
    loop 设备每个 Domain
        DM->>Reg: unregist_prefix(domain + ".")
        DM->>Bus: publish(DeviceOfflineEvent)
    end
    Note over Reg,Bus: 此后工艺 look_up 返回空回调，UI 收到离线事件刷新状态
```

## 关键设计说明

| 机制 | 说明 |
| --- | --- |
| 两套注册策略 | PointTableStrategy 遍历 DataPoint 自动生成 `域.read/write.点` 元名（PLC）；SemanticStrategy 安装驱动自带 MethodEntry（Flexiv/SRLink/Camera） |
| 新旧接口并存 | IDevice+PLCDevice 为旧点表抽象；新驱动统一实现 IDeviceExt（默认 Read/Write 空实现）+ IMethodProvider mixin |
| 离线优先 | InitAll 先注册方法再 Open，设备掉线时元名不撤，UI 按钮与工艺树仍可用；WOLIF_OFFLINE 下整批替换为同元名 stub |
| 事件松耦合 | 驱动订阅 `*.req` 请求事件、回发 `*.resp`；帧数据走 `vision.frame` 内存事件不落盘；上下线广播 DeviceOnline/Offline |
| 线扫环形缓冲 | 采集侧只推进写指针不搬数据，帧带单调 seq 供消费方判新旧；单条/批处理连接互斥且幂等复用 |
| 线程模型 | DeviceManager 与 MethodRegistry 各自互斥；CameraDriver 独立采集+看门狗线程，支持断线重连 |
