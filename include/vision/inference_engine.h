#pragma once
// OOP 封装 ONNX Runtime：只负责加载模型 + Run，不关心图像内容
#include <onnxruntime_cxx_api.h>
#include <memory>
#include <string>
#include <vector>
namespace wolif {
namespace vision {

struct EngineConfig {
    std::string model_path;
    std::string provider = "cpu";
    int  intra_op_threads = 2;
};

class InferenceEngine {
public:
    explicit InferenceEngine(const EngineConfig& cfg);
    ~InferenceEngine();

    InferenceEngine(const InferenceEngine&) = delete;
    InferenceEngine& operator=(const InferenceEngine&) = delete;

    std::vector<Ort::Value> run(Ort::Value&& input);

    const std::vector<std::string>& inputNames()  const { return input_names_; }
    const std::vector<std::string>& outputNames() const { return output_names_; }

private:
    std::unique_ptr<Ort::Env>           env_;
    std::unique_ptr<Ort::SessionOptions> opts_;
    std::unique_ptr<Ort::Session>        session_;

    std::vector<std::string> input_names_;
    std::vector<std::string> output_names_;
    std::vector<const char*> input_names_ptrs_;
    std::vector<const char*> output_names_ptrs_;
};

} // namespace vision
}
