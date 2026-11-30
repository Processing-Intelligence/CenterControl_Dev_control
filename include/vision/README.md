# vision 视觉检测模块

基于 ONNX Runtime + OpenCV 的目标检测子系统，分三层：**推理引擎封装**（只管模型加载与 Run）、
**检测流水线**（letterbox 预处理 → 推理 → 阈值/NMS 后处理 → 原图坐标反算）、**检测服务**
（订阅相机帧事件，独立工作线程异步推理，只处理最新帧并发布检测事件）。

- 命名空间：`wolif::vision`
- 源文件：`src/vision/`
- 依赖：ONNX Runtime、OpenCV；帧来源为 [`Device/`](../Device/README.md) CameraDriver 的 `vision.frame` 事件

## 类图

```mermaid
classDiagram
    class EngineConfig {
        +string model_path
        +string provider=cpu
        +int intra_op_threads=2
    }
    class InferenceEngine {
        -unique_ptr~Ort::Env~ env_
        -unique_ptr~Ort::SessionOptions~ opts_
        -unique_ptr~Ort::Session~ session_
        -vector~string~ input/output_names_
        +run(Ort::Value&&) vector~Ort::Value~
        +inputNames()/outputNames()
    }
    InferenceEngine ..> EngineConfig

    class Detection {
        +Rect2f box
        +float score
        +int class_id
    }
    class Box {
        +Rect2f box
        +float score
    }
    class LetterboxInfo {
        +float scale
        +int pad_x/pad_y
        +Size orig_size
        +map(x,y) Point2f
        +mapBox(r) Rect2f
    }

    class IPreprocessor {
        <<interface>>
        +process(bgr,blob,info) Ort::Value
        +inputSize() Size
    }
    class IPostprocessor {
        <<interface>>
        +process(outputs,info) vector~Detection~
    }
    class VisionPipeline {
        -unique_ptr~OnnxInferenceEngine~ engine_
        -unique_ptr~IPreprocessor~ pre_
        -unique_ptr~IPostprocessor~ post_
        +detect(bgr) vector~Detection~
    }
    VisionPipeline o-- IPreprocessor
    VisionPipeline o-- IPostprocessor
    VisionPipeline ..> Detection
    IPreprocessor ..> LetterboxInfo
    IPostprocessor ..> LetterboxInfo

    class DetectorConfig {
        +string model_path
        +int input_size=640
        +float conf_thresh=0.5
        +float nms_thresh=0.45
        +int intra_threads=2
    }
    class Detector {
        -DetectorConfig cfg_
        -unique_ptr~InferenceEngine~ engine_
        -float last_ms_
        +detect(bgr) vector~Box~
        +lastInferenceMs() float
    }
    Detector o-- InferenceEngine
    Detector ..> DetectorConfig
    Detector ..> Box

    class DetectionServiceConfig {
        +string model_path
        +float conf_thresh
        +int input_size
        +int max_queue_size=1
        +bool enabled_on_start=true
    }
    class FrameItem {
        +uint64 seq
        +uint32 width/height/pixel_type/stride
        +shared_ptr~const vector~uint8~~ data
    }
    class DetectionService {
        -DetectionServiceConfig cfg_
        -unique_ptr~Detector~ detector_
        -queue~FrameItem~ queue_
        -thread worker_
        -atomic running_/enabled_
        -time_point last_load_try_
        -SubscriptionHandle sub_cam_frame_
        +start()/stop()
        +setEnabled(on)
        -loadModel() bool
        -workerLoop()
        -onCameraFrame(ev)
        -toBgrMat(item)$ Mat
    }
    DetectionService o-- Detector
    DetectionService o-- FrameItem : 队列
    DetectionService ..> DetectionServiceConfig

    class EventBus
    DetectionService ..> EventBus : 订阅 CameraFrameEvent/发布 DetectionEvent
```

> 维护备注：`vision_pipeline.h` 中引擎类型写作 `OnnxInferenceEngine`，而 `inference_engine.h`
> 实际定义的类名是 `InferenceEngine`，全仓未见别名声明。启用 VisionPipeline 前需统一该命名
> （加 `using OnnxInferenceEngine = InferenceEngine;` 或改名为一致）。

## 时序图

### 1. 单次检测推理流水线

```mermaid
sequenceDiagram
    participant Caller as DetectionService worker
    participant Pre as IPreprocessor
    participant Eng as InferenceEngine(ONNX)
    participant Post as IPostprocessor
    participant LB as LetterboxInfo

    Caller->>Pre: process(bgr, blob, info)
    Pre->>LB: 记录 scale/pad/原图尺寸
    Pre-->>Caller: Ort::Value 输入张量（letterbox 等比缩放+填充）
    Caller->>Eng: run(move(input))
    Eng->>Eng: Ort::Session.Run 推理
    Eng-->>Caller: 输出张量集合
    Caller->>Post: process(outputs, info)
    Post->>Post: conf 阈值过滤 → NMS 去重
    Post->>LB: mapBox 把框从 640 输入坐标反算到原图坐标
    Post-->>Caller: vector~Detection~（原图像素坐标）
```

### 2. 帧事件驱动的异步检测服务

```mermaid
sequenceDiagram
    participant Cam as CameraDriver 采集线程
    participant Bus as EventBus
    participant Svc as DetectionService
    participant Q as 帧队列(容量1)
    participant W as worker 线程
    participant Det as Detector

    Cam->>Bus: publish(CameraFrameEvent)
    Bus->>Svc: onCameraFrame(ev)（分发线程，只做轻量入队）
    Svc->>Q: push FrameItem
    Note over Q: 队列满时丢弃旧帧，始终保留最新帧，避免阻塞总线分发
    W->>Q: 取出最新 FrameItem
    alt enabled_=false
        Note over W: 直接跳过，不推理不发事件
    else 已启用
        W->>W: toBgrMat：Mono8/Bayer/BGR 像素格式转换
        alt 模型尚未加载
            W->>Det: loadModel()
            alt 文件缺失/加载失败
                Note over W: 非致命，保留服务，每 2 秒重试（支持模型热投放免重启）
            else 成功
                W->>Det: detect(bgr)
            end
        else 模型就绪
            W->>Det: detect(bgr)
        end
        Det-->>W: vector~Box~ + lastInferenceMs
        W->>Bus: publish(DetectionEvent 检测结果)
    end
```

## 关键设计说明

| 机制 | 说明 |
| --- | --- |
| 引擎无关封装 | InferenceEngine 只认 ONNX Runtime 的会话与张量，不含任何图像/模型结构知识，可复用于分类等其他任务 |
| 前后处理可插拔 | IPreprocessor/IPostprocessor 为接口，VisionPipeline 以构造注入组合，换模型结构只需换策略实现 |
| 坐标闭环 | LetterboxInfo 同时保存缩放比与填充量，后处理经 mapBox 精确反算原图坐标，检测框可直接画回采图 |
| 生产者-消费者解耦 | 相机回调只入队，推理在专属 worker，队列容量 1 丢旧保新，慢推理不拖累采集，也无积压延迟 |
| 模型运行时加载 | 启动时模型缺失不报错退出，worker 每 2 秒重试，拷贝新 onnx 进去即可生效 |
| 线程约束 | Detector.detect 可重入但不可并发，统一由单 worker 调用，无需在引擎内部加锁 |
| 可暂停 | setEnabled(false) 后帧照常接收但静默丢弃，用于工艺段间临时关闭视觉而不断开订阅 |
