#pragma once
// DetectionService: subscribes to camera frames, runs Detector on a
// dedicated worker thread, and publishes DetectionEvent results.
//
// Design:
//   - Subscribes to "vision.frame" events on the EventBus.
//   - Uses a single consumer thread + queue to avoid blocking the bus dispatcher.
//   - Drops frames if the queue is full (always processes the LATEST frame).
//   - Pixel format conversion (Mono8/Bayer/BGR -> BGR Mat) is done inside the
//     worker thread using OpenCV.
//   - setEnabled(false) pauses inference (frames are still received but skipped).
//   - ONNX model is loaded at RUNTIME from cfg_.model_path. If the file is not
//     present at startup the service keeps running and retries loading every
//     2 s, so the model can be dropped in without restarting the process.

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <queue>
#include <thread>
#include <memory>
#include <cstdint>
#include <vector>

#include "Event/event_bus.h"
#include "Event/events.h"
#include "vision/detector.h"

namespace wolif {
namespace vision {

struct DetectionServiceConfig {
    std::string model_path = "models/detection.onnx";
    float conf_thresh      = 0.5f;
    int   input_size       = 640;
    int   max_queue_size   = 1;      // only keep the latest frame
    bool  enabled_on_start = true;
};

class DetectionService {
public:
    explicit DetectionService(const DetectionServiceConfig& cfg = {});
    ~DetectionService();

    DetectionService(const DetectionService&) = delete;
    DetectionService& operator=(const DetectionService&) = delete;

    /// @brief Start the worker thread and subscribe to camera frames.
    void start();
    /// @brief Stop the worker thread and unsubscribe.
    void stop();

    /// @brief Enable / disable inference. When disabled, incoming frames are
    ///        silently dropped (no detection, no event published).
    void setEnabled(bool on);
    bool isEnabled() const { return enabled_.load(); }

private:
    struct FrameItem {
        uint64_t seq = 0;
        uint32_t width = 0;
        uint32_t height = 0;
        uint32_t pixel_type = 0;
        uint32_t stride = 0;
        std::shared_ptr<const std::vector<uint8_t>> data;
    };

    /// @brief (Re)load the ONNX model from cfg_.model_path. Runtime loading:
    ///        failure is non-fatal and retried by the worker loop.
    bool loadModel();
    void workerLoop();
    void onCameraFrame(const wolif::event::CameraFrameEvent& ev);

    /// @brief Convert raw camera bytes to a BGR cv::Mat. Returns empty Mat on
    ///        unsupported format.
    static cv::Mat toBgrMat(const FrameItem& item);

    DetectionServiceConfig cfg_;
    std::unique_ptr<Detector> detector_;
    std::chrono::steady_clock::time_point last_load_try_{};

    std::thread worker_;
    std::atomic<bool> running_{false};
    std::atomic<bool> enabled_{true};

    std::mutex mtx_;
    std::condition_variable cv_;
    std::queue<FrameItem> queue_;

    wolif::event::SubscriptionHandle sub_cam_frame_;
};

} // namespace vision
} // namespace wolif
