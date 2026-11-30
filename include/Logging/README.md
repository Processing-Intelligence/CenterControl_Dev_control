# Logging 日志模块

轻量级自研日志框架（无第三方依赖），采用 **Logger → Sink → Formatter → LogRecord** 的管道式设计，
对外通过 `CC::Log` 静态门面提供与 spdlog 兼容的接口，支持控制台彩色输出、按天/按大小文件轮转与多线程并发写入。

- 命名空间：`wolif::logging`（门面为 `CC::Log`）
- 源文件：`src/Logging/Logging.cpp`、`src/Logging/cc_log.cpp`

## 类图

```mermaid
classDiagram
    class LogLevel {
        <<enumeration>>
        Trace=0
        Debug=1
        Info=2
        Warn=3
        Error=4
        Critical=5
        Off=6
        levelToString(LogLevel) char*
        shouldLog(threshold, lv) bool
    }

    class LogRecord {
        <<struct>>
        +time_point timestamp
        +LogLevel level
        +string logger
        +string message
    }

    class Formatter {
        <<abstract>>
        +format(LogRecord*) string*
    }
    class PatternFormatter {
        -string pattern_
        +format(LogRecord*) string*
    }
    class JsonFormatter {
        -bool pretty_
        +format(LogRecord*) string*
    }
    Formatter <|-- PatternFormatter
    Formatter <|-- JsonFormatter
    Formatter ..> LogRecord : 渲染

    class Sink {
        <<abstract>>
        #mutex mtx_
        -LogLevel level_
        -shared_ptr~Formatter~ formatter_
        +setFormatter(Formatter*)
        +emit(LogRecord)
        +flush()*
        #write(line, level)*
    }
    class ConsoleSink {
        -bool color_
        #write(line, level)
        +flush()
    }
    class FileSink {
        -string dir_
        -string basename_
        -Options options_
        -ofstream stream_
        -string current_date_
        -size_t lines_since_flush_
        +currentPath() string
        #write(line, level)
        -openFile()
        -rotateBySize()
        -dateChanged() bool
    }
    class FileSink_Options {
        +size_t max_size_bytes
        +unsigned max_backups
        +FlushPolicy flush
        +unsigned flush_interval
    }
    Sink <|-- ConsoleSink
    Sink <|-- FileSink
    Sink o-- Formatter : 持有
    Sink ..> LogLevel : 级别过滤
    FileSink ..> FileSink_Options : 使用
    FileSink ..> LogRecord

    class Logger {
        -string name_
        -LogLevel level_
        -vector~shared_ptr~Sink~~ sinks_
        -mutex mtx_
        +addSink(Sink*)
        +setLevel(LogLevel)
        +log(lv, fmt, args)
        +trace/debug/info/warn/error/critical(fmt,args)
        -logImpl(lv, message)
        +flush()
    }
    Logger o-- Sink : 一对多
    Logger ..> LogRecord : 产生
    Logger ..> LogLevel

    class LogManager {
        -map~string,shared_ptr~Logger~~ loggers_
        -mutex mtx_
        +instance() LogManager*$
        +get(name) shared_ptr~Logger~
        +configure(name, dir, level) shared_ptr~Logger~
        +shutdown()
    }
    LogManager o-- Logger : 注册表

    class CC_Log {
        <<facade>>
        +InitLog(name, dir)$
        +SetLevel(level)$
        +Trace/Debug/Info/Warn/Error/Fatal(fmt,args)$
        +Flush()$
    }
    CC_Log ..> LogManager : 委托
    CC_Log ..> Logger : defaultLogger()
```

## 时序图

### 1. 初始化：创建控制台 + 每日文件日志

```mermaid
sequenceDiagram
    participant App as 调用方
    participant Fac as CC::Log
    participant Mgr as LogManager
    participant Lg as Logger
    participant Cs as ConsoleSink
    participant Fs as FileSink

    App->>Fac: InitLog("CenterControl", logDir)
    Fac->>Mgr: instance().configure(name, dir, level)
    alt 同名 Logger 已存在
        Mgr->>Lg: clearSinks()
    else 首次创建
        Mgr->>Lg: make_shared Logger(name, level)
        Mgr->>Mgr: loggers_[name] = logger
    end
    Mgr->>Lg: setLevel(level)
    Mgr->>Cs: 创建 ConsoleSink(color=true)
    Mgr->>Fs: 创建 FileSink(dir, name)
    Fs->>Fs: openFile() 建目录并打开<br/>name_YYYYMMDD.log
    Mgr->>Lg: addSink(ConsoleSink) / addSink(FileSink)
    Mgr-->>Fac: shared_ptr<Logger>
```

### 2. 输出一条日志（含级别过滤、懒格式化与轮转）

```mermaid
sequenceDiagram
    participant Caller as 业务线程
    participant Fac as CC::Log
    participant Lg as Logger
    participant Fmt as detail::format
    participant Sk as Sink
    participant Impl as Formatter
    participant Out as Console/File

    Caller->>Fac: Info("grind unit {} started", id)
    Fac->>Lg: info(fmt, args...)
    Lg->>Lg: shouldLog(level_, Info)?
    alt 未达阈值
        Lg-->>Caller: 直接返回（不格式化，零开销）
    else 通过过滤
        Lg->>Fmt: format(fmt, args...) 懒拼接消息
        Lg->>Lg: logImpl() 加锁并构造 LogRecord
        loop 每个 Sink
            Lg->>Sk: emit(record)
            Sk->>Sk: shouldLog(sink.level_, lv)?
            alt 通过 Sink 级别
                Sk->>Impl: format(record)
                Impl-->>Sk: 文本行（Pattern/JSON）
                Sk->>Out: write(line, level)（Sink 内互斥锁）
                alt FileSink 且跨天/超尺寸
                    Out->>Out: openFile()/rotateBySize() 轮转
                end
                alt Error+ 或达到 flush 间隔
                    Out->>Out: flush() 落盘
                end
            end
        end
        Lg-->>Caller: 返回
    end
```

## 关键设计说明

| 机制 | 说明 |
| --- | --- |
| 两级级别过滤 | Logger 先按自身阈值过滤（不通过则连字符串都不拼接），每个 Sink 再独立过滤一次 |
| 懒格式化 | `{}` 占位符仅在日志通过 Logger 级别后才由 `detail::format` 拼接，支持整型/浮点/指针/自定义 `operator<<` |
| 线程安全 | Logger 与每个 Sink 各持一把 `std::mutex`；多线程写同一文件由 Sink 锁串行化 |
| 文件轮转 | 按天切换 `name_YYYYMMDD.log`，可选按大小滚动 `.1 .2 …`（默认保留 5 份），文件流 RAII 常驻不逐行开合 |
| 刷盘策略 | `OnError`（Error/Critical 立即刷，其余每 128 行）或 `Always`（每行刷） |
| spdlog 兼容 | 级别枚举值与 `spdlog::level::level_enum` 完全一致，系统存在 spdlog 头时直接透传，旧调用点零改动 |
| 门面模式 | 业务层只依赖 `CC::Log` 静态接口，底层 Logger/Sink 可整体替换而不动调用方 |
