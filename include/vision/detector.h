#pragma once
// Detector: YOLOv8-style object detection wrapper around InferenceEngine.
//
// Usage:
//   Detector det({ "models/detection.onnx" });
//   auto boxes = det.detect(bgr_mat);   // returns boxes in original image coords
//
// Thread-safety: detect() is reentrant but NOT concurrent. Call from one
// worker thread only. The engine itself is owned by this class.

#include <opencv2/opencv.hpp>
#include <memory>
#include <string>
#include <vector>

#include "vision/inference_engine.h"

namespace wolif {
namespace vision {

struct Box {
    cv::Rect2f box;
    float score = 0.f;
};

struct DetectorConfig {
    std::string model_path;
    int   input_size    = 640;     // square input (INPUT x INPUT)
    float conf_thresh   = 0.5f;    // confidence threshold for live detection
    float nms_thresh    = 0.45f;
    int   intra_threads = 2;
};

class Detector {
public:
    explicit Detector(const DetectorConfig& cfg);
    ~Detector();

    Detector(const Detector&) = delete;
    Detector& operator=(const Detector&) = delete;

    /// @brief Run object detection on a BGR cv::Mat. Returns boxes in original
    ///        image pixel coordinates. Empty vector if nothing above threshold.
    std::vector<Box> detect(const cv::Mat& bgr);

    /// @brief Last inference time in milliseconds (for diagnostics / FPS).
    float lastInferenceMs() const { return last_ms_; }

private:
    DetectorConfig cfg_;
    std::unique_ptr<InferenceEngine> engine_;
    float last_ms_ = 0.f;
};

} // namespace vision
} // namespace wolif
