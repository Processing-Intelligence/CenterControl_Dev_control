#include "vision/inference_engine.h"
#include "cc_log.h"
#include <iostream>
namespace wolif{
namespace vision {

InferenceEngine::InferenceEngine(const EngineConfig& cfg) {
    env_   = std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "vision");
    opts_  = std::make_unique<Ort::SessionOptions>();
    opts_->SetIntraOpNumThreads(cfg.intra_op_threads);
    opts_->SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);

    session_ = std::make_unique<Ort::Session>(*env_, cfg.model_path.c_str(), *opts_);

    Ort::AllocatorWithDefaultOptions alloc;
    for (size_t i = 0; i < session_->GetInputCount(); ++i) {
        auto name = session_->GetInputNameAllocated(i, alloc);
        input_names_.emplace_back(name.get());
    }
    for (size_t i = 0; i < session_->GetOutputCount(); ++i) {
        auto name = session_->GetOutputNameAllocated(i, alloc);
        output_names_.emplace_back(name.get());
    }
    for (auto& n : input_names_)  input_names_ptrs_.push_back(n.c_str());
    for (auto& n : output_names_) output_names_ptrs_.push_back(n.c_str());
    CC::Log::Error("[Engine] loaded: {} | in= {} out=", cfg.model_path, input_names_.size(), output_names_.size());
    // std::cerr << "[Engine] loaded " << cfg.model_path
    //           << " | in=" << input_names_.size()
    //           << " out=" << output_names_.size() << "\n";
}

InferenceEngine::~InferenceEngine() = default;

std::vector<Ort::Value> InferenceEngine::run(Ort::Value&& input) {
    return session_->Run(
        Ort::RunOptions{nullptr},
        input_names_ptrs_.data(), &input, 1,
        output_names_ptrs_.data(), output_names_ptrs_.size());
}

} // namespace vision
}