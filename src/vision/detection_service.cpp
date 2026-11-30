#include "vision/detection_service.h"

#include <opencv2/imgproc.hpp>
#include <iostream>

// MvGvspPixelType constants (subset, matching Hikvision SDK)
namespace {
constexpr uint32_t PixelType_Gvsp_Mono8     = 0x01080001;
constexpr uint32_t PixelType_Gvsp_BayerRG8   = 0x010800B2;
constexpr uint32_t PixelType_Gvsp_BayerGR8   = 0x010800B0;
constexpr uint32_t PixelType_Gvsp_BayerGB8   = 0x010800B1;
constexpr uint32_t PixelType_Gvsp_BayerBG8   = 0x010800B3;
constexpr uint32_t PixelType_Gvsp_RGB8_Packed = 0x01080052;
constexpr uint32_t PixelType_Gvsp_BGR8_Packed  = 0x01080054;
}

namespace wolif {
namespace vision {

DetectionService::DetectionService(const DetectionServiceConfig& cfg)
    : cfg_(cfg) {
    enabled_.store(cfg_.enabled_on_start);
    // Runtime model loading: non-fatal if the file is missing; the worker
    // loop keeps retrying until the model becomes available.
    loadModel();
}

DetectionService::~DetectionService() {
    stop();
}

bool DetectionService::loadModel() {
    if (detector_) return true;
    try {
        DetectorConfig dc;
        dc.model_path  = cfg_.model_path;
        dc.conf_thresh = cfg_.conf_thresh;
        dc.input_size  = cfg_.input_size;
        detector_ = std::make_unique<Detector>(dc);
        std::cerr << "[DetectionService] model loaded: " << cfg_.model_path << "\n";
        return true;
    } catch (const std::exception& e) {
        std::cerr << "[DetectionService] model load failed (" << e.what()
                  << "), will retry at runtime: " << cfg_.model_path << "\n";
        detector_ = nullptr;
        return false;
    }
}

void DetectionService::start() {
    if (running_.load()) return;
    running_.store(true);

    // Subscribe to camera frames. The callback runs on the EventBus dispatcher
    // thread; we just enqueue the frame and notify the worker.
    sub_cam_frame_ = wolif::event::EventBus::instance().subscribe<wolif::event::CameraFrameEvent>(
        wolif::event::topic::kCameraFrame,
        [this](const wolif::event::CameraFrameEvent& ev) {
            onCameraFrame(ev);
        });

    worker_ = std::thread(&DetectionService::workerLoop, this);
    std::cerr << "[DetectionService] started, model=" << cfg_.model_path
              << " enabled=" << (enabled_.load() ? "yes" : "no") << "\n";
}

void DetectionService::stop() {
    if (!running_.load()) return;
    running_.store(false);
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
    sub_cam_frame_.disconnect();
}

void DetectionService::setEnabled(bool on) {
    enabled_.store(on);
    std::cerr << "[DetectionService] " << (on ? "enabled" : "disabled") << "\n";
}

void DetectionService::onCameraFrame(const wolif::event::CameraFrameEvent& ev) {
    if (!enabled_.load() || !running_.load()) return;

    FrameItem item;
    item.seq        = ev.seq;
    item.width      = ev.width;
    item.height     = ev.height;
    item.pixel_type = ev.pixel_type;
    item.stride     = ev.stride;
    item.data       = ev.data;

    {
        std::lock_guard<std::mutex> lk(mtx_);
        // Drop old frames if queue is full (always keep the latest).
        while ((int)queue_.size() >= cfg_.max_queue_size) {
            queue_.pop();
        }
        queue_.push(std::move(item));
    }
    cv_.notify_one();
}

cv::Mat DetectionService::toBgrMat(const FrameItem& item) {
    if (!item.data || item.data->empty() || item.width == 0 || item.height == 0)
        return {};

    const uint8_t* p = item.data->data();
    const uint32_t w = item.width;
    const uint32_t h = item.height;
    const uint32_t rowBytes = item.stride ? item.stride
                              : static_cast<uint32_t>(item.data->size() / h);

    switch (item.pixel_type) {
        case PixelType_Gvsp_Mono8: {
            cv::Mat gray(h, w, CV_8UC1, const_cast<uint8_t*>(p), rowBytes);
            cv::Mat bgr;
            cv::cvtColor(gray, bgr, cv::COLOR_GRAY2BGR);
            return bgr;
        }
        case PixelType_Gvsp_BayerRG8: {
            cv::Mat bayer(h, w, CV_8UC1, const_cast<uint8_t*>(p), rowBytes);
            cv::Mat bgr;
            cv::cvtColor(bayer, bgr, cv::COLOR_BayerBG2BGR);  // RGGB -> BGR
            return bgr;
        }
        case PixelType_Gvsp_BayerGR8: {
            cv::Mat bayer(h, w, CV_8UC1, const_cast<uint8_t*>(p), rowBytes);
            cv::Mat bgr;
            cv::cvtColor(bayer, bgr, cv::COLOR_BayerGB2BGR);
            return bgr;
        }
        case PixelType_Gvsp_BayerGB8: {
            cv::Mat bayer(h, w, CV_8UC1, const_cast<uint8_t*>(p), rowBytes);
            cv::Mat bgr;
            cv::cvtColor(bayer, bgr, cv::COLOR_BayerGR2BGR);
            return bgr;
        }
        case PixelType_Gvsp_BayerBG8: {
            cv::Mat bayer(h, w, CV_8UC1, const_cast<uint8_t*>(p), rowBytes);
            cv::Mat bgr;
            cv::cvtColor(bayer, bgr, cv::COLOR_BayerRG2BGR);
            return bgr;
        }
        case PixelType_Gvsp_BGR8_Packed: {
            return cv::Mat(h, w, CV_8UC3, const_cast<uint8_t*>(p), rowBytes).clone();
        }
        case PixelType_Gvsp_RGB8_Packed: {
            cv::Mat rgb(h, w, CV_8UC3, const_cast<uint8_t*>(p), rowBytes);
            cv::Mat bgr;
            cv::cvtColor(rgb, bgr, cv::COLOR_RGB2BGR);
            return bgr;
        }
        default:
            // Unknown format: try mono fallback
            if (rowBytes == w && item.data->size() >= (size_t)w * h) {
                cv::Mat gray(h, w, CV_8UC1, const_cast<uint8_t*>(p), rowBytes);
                cv::Mat bgr;
                cv::cvtColor(gray, bgr, cv::COLOR_GRAY2BGR);
                return bgr;
            }
            return {};
    }
}

void DetectionService::workerLoop() {
    int dbg_cnt = 0;
    while (running_.load()) {
        // Runtime model (re)loading: retry every 2 s while the model file is
        // unavailable, so it can be dropped in without restarting the process.
        if (!detector_) {
            auto now = std::chrono::steady_clock::now();
            if (last_load_try_ == std::chrono::steady_clock::time_point{} ||
                now - last_load_try_ >= std::chrono::seconds(2)) {
                last_load_try_ = now;
                loadModel();
            }
        }

        FrameItem item;
        {
            std::unique_lock<std::mutex> lk(mtx_);
            cv_.wait_for(lk, std::chrono::milliseconds(200),
                         [this] { return !queue_.empty() || !running_.load(); });
            if (!running_.load()) break;
            if (queue_.empty()) continue;
            item = std::move(queue_.front());
            queue_.pop();
        }

        if (!enabled_.load()) continue;
        if (!detector_) continue;   // model not loaded yet; drop frame

        cv::Mat bgr = toBgrMat(item);
        if (bgr.empty()) {
            if (++dbg_cnt % 30 == 1) {
                std::cerr << "[DetectionService] unsupported pixel type: 0x"
                          << std::hex << item.pixel_type << std::dec << "\n";
            }
            continue;
        }

        auto boxes = detector_->detect(bgr);

        // Publish result event
        wolif::event::DetectionEvent ev;
        ev.frame_seq    = item.seq;
        ev.image_width  = item.width;
        ev.image_height = item.height;
        ev.inference_ms = detector_->lastInferenceMs();
        ev.boxes.reserve(boxes.size());
        for (auto& b : boxes) {
            wolif::event::DetectionEvent::Box fb;
            fb.x = b.box.x;
            fb.y = b.box.y;
            fb.w = b.box.width;
            fb.h = b.box.height;
            fb.score = b.score;
            ev.boxes.push_back(fb);
        }
        wolif::event::EventBus::instance().publish(
            wolif::event::DetectionEvent::kTopic, ev);

        if (++dbg_cnt % 30 == 1) {
            std::cerr << "[DetectionService] frame #" << item.seq
                      << " boxes=" << boxes.size()
                      << " infer=" << detector_->lastInferenceMs() << "ms\n";
        }
    }
}

} // namespace vision
} // namespace wolif
