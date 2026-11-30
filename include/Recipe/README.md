# Recipe 配方与版本化物料模块

提供两类**带事务、COW 快照、版本号**的状态物料：刀库状态 `RecipeManager`（持久化 tool.json）与
线扫轮廓物料 `ProfileMaterial`（持久化 CSV）。统一遵循 Begin/Edit/Commit/Rollback 契约，
配合 RAII 会话守卫保证异常安全；同时 RecipeManager 以设备身份向 MethodRegistry 注册 `recipe.*` 元名。

- 命名空间：`wolif::recipe`
- 源文件：`src/Recipe/RecipeManager.cpp`、`src/Recipe/SessionGuard.cpp`、`src/Recipe/ProfileMaterial.cpp`

## 类图

```mermaid
classDiagram
    class ToolType {
        <<enum uint16>>
        Cut=1
        Grind=2
    }
    class ToolRack {
        +string name
        +uint16 size
        +vector~int~ slots
        +operator==
    }
    class State {
        +map~ToolType,ToolRack~ racks_
        +uint64 version
    }
    class Snapshot {
        <<shared_ptr~const State~>>
        不可变快照
    }
    class Transaction {
        +Snapshot base
        +shared_ptr~State~ work
    }
    ToolRack ..> ToolType
    State o-- ToolRack
    Transaction o-- Snapshot : base
    Transaction o-- State : COW 工作副本

    class IVersionMaterial {
        <<interface>>
        +GetSnapshot() Snapshot
        +Restore(s) bool
        +Version() uint64
        +Begin() Transaction*
        +Commit(t) bool
        +Rollback(t)
        +Edit(t) State&
    }

    class RecipeManager {
        -mutex mtx_
        -Snapshot current_
        -ordered_json data_
        -string filename_
        -SubscriptionHandle tool_change_sub_
        +TakeSlot(type) uint16
        +Replenish(type,pos)
        +Clear(type,pos)
        +Slots(type) vector
        +Load(tool.json) int
        +Save() int
        +Open()/Close()
        +Methods() vector~MethodEntry~
    }
    IVersionMaterial <|.. RecipeManager
    class IDeviceExt
    class IMethodProvider
    IDeviceExt <|.. RecipeManager : 同时是"设备"
    IMethodProvider <|.. RecipeManager : 注册 recipe.* 元名

    class ProfileRecord {
        +uint64 version/seq
        +uint32 width
        +double x_pitch
        +vector~int~ heightdata
        +vector~double~ xdata
        +string csv_file/xdata_file
        +int64 timestamp_ms
    }
    class ProfileSnapshot {
        <<shared_ptr~const ProfileRecord~>>
    }
    class ProfileTransaction {
        +ProfileSnapshot base
        +shared_ptr~ProfileRecord~ work
        +function persist
    }
    class ProfileMaterial {
        <<singleton>>
        -mutex mtx_
        -ProfileSnapshot current_
        -string csv_dir_
        -uint64 seq_
        -unique_ptr~ThreadPool~ pool_
        -SubscriptionHandle sub_handle_
        +Install()/Shutdown()
        +Configure(dir)
        +Begin/Edit/Commit/Rollback
        +GetSnapshot()/Version()/Restore()
        +BuildCsvContent/WriteCsvFile()$
        +NextSeq()
        -OnProfileRead(ev)
    }
    ProfileTransaction o-- ProfileSnapshot
    ProfileTransaction o-- ProfileRecord
    ProfileMaterial o-- ProfileTransaction : 产生
    ProfileMaterial ..> ProfileRecord : COW 管理

    class SessionGuard {
        -IVersionMaterial* m_
        -Transaction* tx_
        +commit() bool
        +tx() Transaction*
    }
    class SessionGuardT {
        <<template RAII>>
        -Material* m_
        -Tx* tx_
        +commit() bool
    }
    SessionGuard ..> IVersionMaterial : 构造 Begin/析构兜底 Rollback
    SessionGuardT ..> ProfileMaterial : 泛型物料会话

    class EventBus
    class ThreadPool
    class MethodRegistry
    RecipeManager ..> MethodRegistry : recipe.get/write.*
    RecipeManager ..> EventBus : 订阅换刀事件
    ProfileMaterial ..> EventBus : 订阅 profile.read/发布 committed
    ProfileMaterial o-- ThreadPool : 异步落盘
```

## 时序图

### 1. 刀库取用：RAII 事务与乐观并发提交

```mermaid
sequenceDiagram
    participant Unit as 工艺单元
    participant G as SessionGuard
    participant RM as RecipeManager
    participant FS as tool.json

    Unit->>G: 构造 SessionGuard(rm)
    G->>RM: Begin()
    RM->>RM: work = 拷贝当前 State（COW），base 记录旧快照
    Unit->>RM: TakeSlot(tx, type) / Edit(tx)
    Note over RM: 在 work 上找首个非空格位清零，返回刀位号
    alt 工艺成功
        Unit->>G: commit()
        G->>RM: Commit(tx)
        alt work 与 base 无差异
            RM-->>G: true（空提交，version 不变）
        else 有差异
            RM->>FS: Save(work) 先持久化
            RM->>RM: 加锁检查 current_ 仍等于 base（乐观并发）
            alt 期间被他人改过
                RM-->>Unit: false 提交失败，保留旧状态
            else 校验通过
                RM->>RM: version+1，current_ 交换为 work（不可变快照生效）
            end
        end
    else 抛异常/未提交
        Note over G: 析构发现 work 仍存在
        G->>RM: Rollback(tx) 丢弃工作副本
    end
```

### 2. 轮廓物料：事件驱动的采集—落盘—提交流水线

```mermaid
sequenceDiagram
    participant Drv as SrlinkDriver
    participant Bus as EventBus
    participant PM as ProfileMaterial
    participant Pool as ThreadPool
    participant FS as captures/*.csv
    participant Reader as 读取方

    Drv->>Bus: publish(SrlProfileReadEvent 原始轮廓)
    Bus->>PM: OnProfileRead(ev)
    PM->>PM: Begin() → Edit() 填充 ProfileRecord（width/pitch/heights）
    PM->>PM: 组装 persist 闭包（三行 CSV：列数/间距/展平数据）
    PM->>Pool: Commit() 投递异步落盘任务
    Pool->>FS: WriteCsvFile 临时文件 + rename 原子替换（高度/X 两个文件）
    alt 落盘成功
        Pool->>PM: 返回 0
        PM->>PM: 交换 current_ 为新不可变快照，version++
        PM->>Bus: publish(SrlProfileCommittedEvent)
        Reader->>PM: GetSnapshot() 无锁拿到稳定记录（旧读者继续持有旧快照）
    else 落盘失败
        Pool-->>PM: 非 0
        PM->>PM: 保留旧快照，返回 false（发 persist-failed 事件，调用方可 Rollback）
    end
```

## 关键设计说明

| 机制 | 说明 |
| --- | --- |
| COW 不可变快照 | 提交后状态以 `shared_ptr<const T>` 发布，读者无锁访问且不受后续提交影响，天然支持多线程 |
| 乐观并发 | Commit 时比对 `current_ == base`，事务期间状态被他人改过则整笔失败，避免长事务加锁 |
| 空提交优化 | work 与 base 相等时直接成功且不增长 version，减少无效写盘 |
| RAII 兜底 | SessionGuard/SessionGuardT 构造即 Begin，析构未见提交则自动 Rollback 并释放事务，杜绝泄漏 |
| 物料/驱动分层 | 驱动只发数据事件，持久化与事务完全由物料层拥有；新设备只需发自己的 "data ready" 事件、新物料订阅即可扩展 |
| 原子落盘 | CSV 写临时文件再 rename，崩溃不会留下半文件；轮廓"是什么存什么"，InvalidData 原样保留 |
| 双角色 | RecipeManager 既是版本化物料又是 IDeviceExt，工艺可经 `recipe.*` 元名像调用设备一样操作刀库 |
