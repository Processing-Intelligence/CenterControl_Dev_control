#include "vision/detector.h"

#include <chrono>
#include <iostream>
#include <algorithm>

namespace wolif {
namespace vision {

Detector::Detector(const DetectorConfig& cfg) : cfg_(cfg) {
    EngineConfig ec;
    ec.model_path = cfg_.model_path;
    ec.intra_op_threads = cfg_.intra_threads;
    engine_ = std::make_unique<InferenceEngine>(ec);
}

Detector::~Detector() = default;

std::vector<Box> Detector::detect(const cv::Mat& bgr) {
    if (bgr.empty() || !engine_) return {};

    const int INPUT = cfg_.input_size;
    auto t0 = std::chrono::steady_clock::now();

    // ---- Letterbox resize (keep aspect ratio, pad to square) ----
    float scale = std::min((float)INPUT / bgr.cols, (float)INPUT / bgr.rows);
    int nw = (int)(bgr.cols * scale), nh = (int)(bgr.rows * scale);
    cv::Mat resized;
    cv::resize(bgr, resized, cv::Size(nw, nh));
    cv::Mat canvas = cv::Mat::zeros(INPUT, INPUT, CV_8UC3);
    int dx = (INPUT - nw) / 2, dy = (INPUT - nh) / 2;
    resized.copyTo(canvas(cv::Rect(dx, dy, nw, nh)));

    // ---- Build NCHW blob (BGR, raw 0-255 range) ----
    std::vector<float> blob(3 * INPUT * INPUT, 0.f);
    for (int y = 0; y < INPUT; ++y)
        for (int x = 0; x < INPUT; ++x) {
            auto& px = canvas.at<cv::Vec3b>(y, x);
            blob[0 * INPUT * INPUT + y * INPUT + x] = (float)px[0];
            blob[1 * INPUT * INPUT + y * INPUT + x] = (float)px[1];
            blob[2 * INPUT * INPUT + y * INPUT + x] = (float)px[2];
        }

    std::vector<int64_t> shape = {1, 3, INPUT, INPUT};
    Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    Ort::Value input = Ort::Value::CreateTensor<float>(
        mem, blob.data(), blob.size(), shape.data(), shape.size());

    auto out = engine_->run(std::move(input));

    // DEBUG: print output shapes and first values
    static int dbg_cnt = 0;
    if (++dbg_cnt % 30 == 1) {
        std::cerr << "[Detector] outputs=" << out.size() << "\n";
        for (size_t i = 0; i < out.size(); ++i) {
            auto info = out[i].GetTensorTypeAndShapeInfo();
            auto dims = info.GetShape();
            std::cerr << "  out[" << i << "] shape=[";
            for (size_t k = 0; k < dims.size(); ++k)
                std::cerr << (k?", ":"") << dims[k];
            std::cerr << "]\n";
            // Print first few values
            float* p = out[i].GetTensorMutableData<float>();
            int n = std::min<int>(8, (int)(info.GetElementCount()));
            std::cerr << "    first " << n << " values:";
            for (int k = 0; k < n; ++k) std::cerr << " " << p[k];
            std::cerr << "\n";
        }
    }

    // ---- Decode outputs (YOLOv8 anchor-free, 3 strides) ----
    // Output order: cls_8, cls_16, cls_32, obj_8, obj_16, obj_32, bbox_8, bbox_16, bbox_32
    const int strides[3] = {8, 16, 32};
    std::vector<cv::Rect> raw_boxes;
    std::vector<float> raw_scores;

    for (int s = 0; s < 3; ++s) {
        int stride = strides[s];
        int grid = INPUT / stride;
        float* cls_p  = out[s].GetTensorMutableData<float>();
        float* obj_p  = out[3 + s].GetTensorMutableData<float>();
        float* bbox_p = out[6 + s].GetTensorMutableData<float>();

        auto info = out[s].GetTensorTypeAndShapeInfo();
        int n = (int)info.GetShape()[1];

        for (int i = 0; i < n; ++i) {
            float score = obj_p[i] * cls_p[i];
            if (score < cfg_.conf_thresh) continue;

            int gy = i / grid, gx = i % grid;
            float bx = bbox_p[i * 4 + 0];
            float by = bbox_p[i * 4 + 1];
            float bw = bbox_p[i * 4 + 2];
            float bh = bbox_p[i * 4 + 3];

            float cx = (gx + bx) * stride;
            float cy = (gy + by) * stride;
            float w  = bw * stride;
            float h  = bh * stride;

            // Map back to original image (undo letterbox)
            float x1 = (cx - w / 2 - dx) / scale;
            float y1 = (cy - h / 2 - dy) / scale;
            float ww = w / scale;
            float hh = h / scale;

            // Clamp to image bounds
            x1 = std::max(0.f, x1);
            y1 = std::max(0.f, y1);
            ww = std::min(ww, (float)bgr.cols - x1);
            hh = std::min(hh, (float)bgr.rows - y1);
            if (ww <= 0 || hh <= 0) continue;

            raw_boxes.push_back(cv::Rect((int)x1, (int)y1, (int)ww, (int)hh));
            raw_scores.push_back(score);
        }
    }

    // ---- NMS ----
    std::vector<int> idx;
    cv::dnn::NMSBoxes(raw_boxes, raw_scores, cfg_.conf_thresh, cfg_.nms_thresh, idx);

    std::vector<Box> result;
    result.reserve(idx.size());
    for (int i : idx) {
        Box fb;
        fb.box = cv::Rect2f(raw_boxes[i]);
        fb.score = raw_scores[i];
        result.push_back(fb);
    }

    auto t1 = std::chrono::steady_clock::now();
    last_ms_ = std::chrono::duration<float, std::milli>(t1 - t0).count();
    return result;
}

} // namespace vision
} // namespace wolif
