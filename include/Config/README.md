# Config 配置模块

强类型、JSON 持久化的进程级配置中心，替代旧版全局宏配置。按业务域拆分为独立结构体，
通过 nlohmann::ordered_json 双向序列化，读写锁保证多线程安全，并以单调版本号支持缓存失效。

- 命名空间：`wolif::config`
- 源文件：`src/Config/AppConfig.cpp`
- 持久化目录：`./config/config.json`（设备与阈值）、`./config/data.json`（运行期数据）

## 类图

```mermaid
classDiagram
    class PlcConfig {
        +string ip
        +int port
        +int rack
        +int slot
    }
    class FlexivConfig {
        +string ip
        +int port
    }
    class SrlinkConfig {
        +string ip
        +int port
    }
    class VisionConfig {
        +string linescan_ip
        +map~string,double~ image_processing
        +string detection_model
    }
    class PrecisionStation {
        +int aubo_tpos
        +int rotary_pos
    }
    class LocalizationConfig {
        +int timeout_ms
        +int settle_ms
        +int max_iter
        +double accuracy
        +map~string,PrecisionStation~ precision_points
    }
    class GrindConfig {
        +string ip
        +int port
        +int auto_motor_pwm
        +double grind_offset
        +int force_exit_count
    }
    class CutConfig {
        +string ip
        +int port
        +int program_num
        +int timeout_ms
    }
    class SafeLimitConfig {
        +double x_min/x_max
        +double y_min/y_max
        +double z_min/z_max
    }
    class CapacityConfig {
        +int tool_slots
        +int max_pieces
    }
    class CommonConfig {
        +int timeout_ms
        +int settle_ms
    }
    class TerminationConditionConfig {
        +vector~double~ top_line
        +vector~double~ bottom_line
        +double height
        +double position
        +double force
    }
    class RuntimeData {
        +map line_scan_coords
        +TrajectoryMap grind_reference_trajectories
    }
    PrecisionStation ..> LocalizationConfig : 精定位站点

    class AppSnapshot {
        +PlcConfig plc
        +FlexivConfig flexiv
        +SrlinkConfig srlink
        +VisionConfig vision
        +LocalizationConfig localization
        +GrindConfig grind
        +CutConfig cut
        +SafeLimitConfig safe_limit
        +CapacityConfig capacity
        +CommonConfig common
        +TerminationConditionConfig termination
        +RuntimeData runtime
    }
    AppSnapshot *-- PlcConfig
    AppSnapshot *-- FlexivConfig
    AppSnapshot *-- SrlinkConfig
    AppSnapshot *-- VisionConfig
    AppSnapshot *-- LocalizationConfig
    AppSnapshot *-- GrindConfig
    AppSnapshot *-- CutConfig
    AppSnapshot *-- SafeLimitConfig
    AppSnapshot *-- CapacityConfig
    AppSnapshot *-- CommonConfig
    AppSnapshot *-- TerminationConditionConfig
    AppSnapshot *-- RuntimeData

    class JsonAdapters {
        <<free functions>>
        +to_json(json&, T&)$
        +from_json(json&, T&)$
    }
    JsonAdapters ..> AppSnapshot : 各结构体双向序列化

    class AppConfig {
        -shared_mutex mtx_
        -string dir_
        -AppSnapshot snap_
        -uint64 version_
        +Instance() AppConfig$
        +Load(dir) int
        +Save() int
        +SaveData() int
        +Version() uint64
        +plc()/flexiv()/...各域 getter
        +snapshot() AppSnapshot
        +GetTrajectory(key)
        +PutTrajectory(key, points)
        +EraseTrajectory(key)
        +UpdateConfig(...)
        -ReadJson(file, json)$ int
        -WriteJson(file, json)$ int
        -saveLocked() int
        -saveDataLocked() int
    }
    AppConfig o-- AppSnapshot : 唯一聚合根
    AppConfig ..> JsonAdapters : Load/Save 调用
```

## 时序图

### 1. 启动加载（缺失文件不致命，首启自动落盘默认值）

```mermaid
sequenceDiagram
    participant App as ApplicationBase
    participant Cfg as AppConfig
    participant FS as config 目录/JSON 文件
    participant J as nlohmann json

    App->>Cfg: Instance().Load("./config")
    activate Cfg
    Cfg->>Cfg: unique_lock 写锁
    Cfg->>FS: create_directories(dir)
    Cfg->>FS: ReadJson(config.json)
    alt 文件存在
        FS-->>Cfg: 文本流
        Cfg->>J: 解析并按 contains 逐块 get
        J-->>Cfg: 覆盖快照对应字段（缺键保留默认）
    else 文件缺失
        FS-->>Cfg: 返回码 1（非致命）
    else JSON 非法
        J-->>Cfg: 异常 → 返回负数，保留旧快照/默认值
    end
    Cfg->>FS: ReadJson(data.json) 同样加载 RuntimeData 与 GrindOffset
    alt 两个文件此前均不存在
        Cfg->>FS: saveLocked()/saveDataLocked() 写出首启默认文件
    end
    Cfg->>Cfg: version_++
    Cfg-->>App: 0 成功 / 负数解析错误
    deactivate Cfg
```

### 2. 运行期读多写少与轨迹更新

```mermaid
sequenceDiagram
    participant R as 工艺单元(读者)
    participant H as HMI/ RecipeManager(写者)
    participant Cfg as AppConfig
    participant FS as data.json

    R->>Cfg: grind() / snapshot()
    Cfg->>Cfg: shared_lock 共享锁（可并发）
    Cfg-->>R: 值拷贝返回配置块

    H->>Cfg: PutTrajectory(key, points)
    activate Cfg
    Cfg->>Cfg: unique_lock 独占锁
    Cfg->>Cfg: 更新 snap_.runtime 并 version_++
    Cfg-->>H: 锁释放
    deactivate Cfg
    Cfg->>FS: SaveData()（锁外执行，避免持锁 IO）
    FS-->>Cfg: 持久化结果

    Note over R,Cfg: 读者可通过 Version() 变化感知提交并失效本地缓存
```

## 关键设计说明

| 机制 | 说明 |
| --- | --- |
| 强类型分域 | 设备端点、定位、打磨/切割、安全限位、产能、终止条件各自独立成结构体，杜绝宏定义与裸 JSON 散落业务代码 |
| 缺省兼容 | `WOLIF_OPT` 宏按 contains 判断缺键，旧版配置文件缺字段时自动保留内置默认值，向前兼容 |
| 双文件分工 | config.json 偏静态参数；data.json 存线扫坐标与打磨参考轨迹等高频运行期数据，写轨迹不重写设备配置 |
| 读写锁 | `std::shared_mutex`：getter/snapshot 走共享锁并发读，Load/Update/轨迹变更走独占锁；getter 一律值拷贝返回避免逃逸引用 |
| 版本号 | 每次成功提交 `version_` 单调递增，订阅方据此失效缓存 |
| 锁外持久化 | 变更先在锁内完成并释放，再调用 Save/SaveData 做磁盘 IO，避免长时间持锁阻塞读者 |
| 离线友好 | 无配置文件时 Load 仍成功并以默认值启动，首次落盘生成可编辑模板；ONNX 模型路径缺失亦不阻断启动 |
