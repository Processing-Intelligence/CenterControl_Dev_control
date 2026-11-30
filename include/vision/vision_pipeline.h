#ifndef __WOLIF_CENTER_CONTROL_VISION_VISION_PIPELINE_H__
#define __WOLIF_CENTER_CONTROL_VISION_VISION_PIPELINE_H__
#include <opencv2/opencv.hpp>
#include <vector>
#include <memory>
#include "vision/inference_engine.h"

namespace wolif{
namespace vision{
struct Detection {
    cv::Rect2f box;
    float score = 0.f;
    int class_id = 1;
};

struct LetterboxInfo {
    float scale = 1.f;
    int pad_x = 0, pad_y = 0;
    cv::Size orig_size;

    cv::Point2f map(float x, float y) const {
        return {(x - pad_x) / scale, (y - pad_y) / scale};
    }

    cv::Rect2f mapBox(const cv::Rect2f& rb ) const {
        auto tl = map(rb.x, rb.y);
        return {tl.x, tl.y, rb.width / scale, rb.height / scale};
    }
};

class IPreprocessor {
public:
    virtual ~IPreprocessor() = default;
    virtual Ort::Value process(const cv::Mat& bgr, std::vector<float>& blob, LetterboxInfo& info) = 0;
    virtual cv::Size inputSize() = 0;
};

class IPostprocessor{
public:
    virtual ~IPostprocessor() = default;
    virtual std::vector<Detection> process(
        const std::vector<Ort::Value>& outputs,
        const LetterboxInfo& info) = 0;
};

class VisionPipeline {
public:
    VisionPipeline(std::unique_ptr<OnnxInferenceEngine> engine,
        std::unique_ptr<IPreprocessor> pre,
        std::unique_ptr<IPostprocessor> post)
        : engine_(std::move(engine))
        , pre_(std::move(pre))
        , post_(std::move(post)) {}
    
    std::vector<Detection> detect(const cv::Mat& bgr) {
        std::vector<float> blob;
        LetterboxInfo info;
        Ort::Value input = pre_->process(bgr, blob, info);
        auto outputs = engine_->run(std::move(input));
        return post_->process(outputs, info);
    }
private:
    std::unique_ptr<OnnxInferenceEngine> engine_;
    std::unique_ptr<IPreprocessor> pre_;
    std::unique_ptr<IPostprocessor> post_;
};
}
}
#endif