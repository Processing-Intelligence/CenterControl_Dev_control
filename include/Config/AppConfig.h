/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Strong-typed, JSON-persisted application configuration.
 *
 * Replaces the legacy global-macro-based Config::SystemConfig:
 *   - Namespace wolif::config, matching the rest of the framework.
 *   - Strongly-typed structs per domain (PLC / Flexiv / Vision / Localization /
 *     Grind / Cut / SafeLimit / Capacity / Termination), no more macros.
 *   - nlohmann::ordered_json round-trips so the on-disk file stays readable.
 *   - Thread-safe (shared_mutex): many readers, one writer.
 *   - Offline friendly: if ./config/config.json is missing, Load() still
 *     succeeds and the built-in defaults are used; Save() materializes a
 *     first-boot config file.
 *
 * File layout (per 工艺文档 "文件组织" 2025-08-12):
 *   ./config/config.json  - device IPs/ports, thresholds, safe limits,
 *                           termination conditions, localization parameters
 *   ./config/data.json    - line-scan coordinate system, GrindOffset,
 *                           GrindReferenceTrajectory (runtime-mutable)
 *   ./config/tool.json    - tool rack state (owned by recipe::RecipeManager)
 *   ./config/process.json  - process flow list (owned by flow loader)
 *
 * Lifecycle:
 *   AppConfig::Instance().Load() early in ApplicationBase::init(),
 *   before probeDevices() so the probed endpoints come from config.
 */
#ifndef __WOLIF_CENTER_CONTROL_CONFIG_APP_CONFIG_H__
#define __WOLIF_CENTER_CONTROL_CONFIG_APP_CONFIG_H__

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace wolif {
namespace config {

using json = nlohmann::ordered_json;

// ---------------------------------------------------------------------------
// Device endpoints
// ---------------------------------------------------------------------------

struct PlcConfig {
    std::string ip   = "192.168.0.10";  ///< modbus/tcp PLC
    int         port = 102;
    int         rack = 0;
    int         slot = 1;
};

struct FlexivConfig {
    std::string ip   = "192.168.2.100";  ///< Flexiv (非夕) robot RDK / Modbus TCP server
    int         port = 502;              ///< Modbus TCP port (旧 SDK 端口 50021 仅 RDK 使用)
};

struct SrlinkConfig {
    std::string ip   = "192.168.0.10";  ///< 线扫 SR-7L
    int         port = 8888;
};

struct VisionConfig {
    std::string linescan_ip;            ///< LineScanProcessing.ip (legacy)
    /// ImageProcessing thresholds (legacy "ImageProcessing" block) are free-form
    /// doubles; keep a bag so HMI can surface them without recompiling.
    std::map<std::string, double> image_processing;

    /// 目标检测 ONNX 模型路径（运行期装载：启动时缺失不致命，服务会
    /// 每 2s 重试装载，模型可随时放入而无需重启进程）。
    std::string detection_model = "models/detection.onnx";
};

// ---------------------------------------------------------------------------
// Localization: coarse + precision (PDF 粗/精定位信号流, 2025-06-18)
// ---------------------------------------------------------------------------

/// One precision-localization station. The flow enumerates stations 3/4/5
/// (PDF: data = 3,4,5 means three precision points).
struct PrecisionStation {
    int aubo_tpos  = 0;  ///< aubo target position sent to PLC (uint8)
    int rotary_pos = 0;  ///< positioner target increment (count, int32)
};

struct LocalizationConfig {
    int    timeout_ms = 360;
    int    settle_ms  = 500;
    int    max_iter   = 20;    ///< coarse default; precision overrides to 100
    double accuracy   = 0.1;   ///< mm convergence threshold

    /// precision stations keyed by station id (3, 4, 5).
    std::map<std::string, PrecisionStation> precision_points;
};

// ---------------------------------------------------------------------------
// Grind / Cut
// ---------------------------------------------------------------------------

struct GrindConfig {
    std::string ip = "127.0.0.1"; ///< PLC open endpoint (GrindDeps::ip_)
    int    port            = 8080;  ///< GrindDeps::port_
    int    auto_motor_pwm  = 100;   ///< GrindDeps::auto_motor_pwm_
    int    program_num     = 1;     ///< default grind program number
    int    timeout_ms      = 360;
    int    settle_ms       = 500;

    double grind_offset    = 0.0;   ///< 打磨内收量, data.json "GrindOffset" (v2.1.0)
    int    force_exit_count = 20;   ///< 高度不达标强制退出次数 (v2.0.1)
};

struct CutConfig {
    std::string ip = "127.0.0.1";
    int    port        = 8080;
    int    program_num = 1;
    int    timeout_ms  = 360;
    int    settle_ms   = 500;
};

// ---------------------------------------------------------------------------
// Legacy global blocks: Capacity / SafeLimit / TerminationCondition
// ---------------------------------------------------------------------------

struct SafeLimitConfig {
    double x_min = 0.0, x_max = 0.0;
    double y_min = 0.0, y_max = 0.0;
    double z_min = 0.0, z_max = 0.0;
};

struct CapacityConfig {
    int tool_slots   = 20;   ///< ToolRack::size default
    int max_pieces   = 0;
};

/// Timeout / settle defaults shared by every process unit (rotate, tool_change,
/// tool_inspection, ...). Localization / Grind / Cut override these in their
/// own blocks.
struct CommonConfig {
    int timeout_ms = 360;
    int settle_ms  = 500;
};

struct TerminationConditionConfig {
    /// 打磨终止判断 (v2.0.0): upper/lower line endpoints + height, robot
    /// self-decides termination. Stored as raw doubles for now.
    std::vector<double> top_line;     ///< [x1,y1,z1,x2,y2,z2]
    std::vector<double> bottom_line;  ///< [x1,y1,z1,x2,y2,z2]
    double height = 0.0;

    /// 非夕 (Flexiv) Modbus 终止条件（对应旧 config.json 的
    /// TerminationCondition.Position / Force）:
    double position = 0.01;   ///< 打磨位置终止阈值 (m)：与参考轨迹平面距离 < 该值判完成
    double force    = 0.01;   ///< 切割力终止阈值 (N)：力幅值下降检测（DropDetector 百分比口径）
};

// ---------------------------------------------------------------------------
// data.json: line-scan coordinate system + grind reference trajectories
// ---------------------------------------------------------------------------

using TrajectoryMap = std::map<std::string, std::vector<std::vector<double>>>;

struct RuntimeData {
    /// 线扫坐标系 (data.json top-level). Free-form bag, keyed by name.
    std::map<std::string, std::vector<double>> line_scan_coords;

    /// Persisted grind reference trajectories, keyed by station/program id.
    /// 每个值是一组 3D 线段点集（每两个点一条线段，坐标 mm），
    /// 与 release 版 GetGrindTerminationSignal(ref_pos, ...) 的输入格式一致。
    /// Replaces legacy InsertGrindReferenceTrajectory / DeleteGrindReferenceTrajectory.
    TrajectoryMap grind_reference_trajectories;
};

// ---------------------------------------------------------------------------
// Aggregate root
// ---------------------------------------------------------------------------

struct AppSnapshot {
    PlcConfig                 plc;
    FlexivConfig              flexiv;
    SrlinkConfig              srlink;
    VisionConfig              vision;
    LocalizationConfig        localization;
    GrindConfig               grind;
    CutConfig                 cut;
    SafeLimitConfig           safe_limit;
    CapacityConfig            capacity;
    CommonConfig               common;
    TerminationConditionConfig termination;
    RuntimeData               runtime;   // lives in data.json
};

// ---------------------------------------------------------------------------
// JSON adapters (nlohmann_json magic; missing keys keep defaults)
// ---------------------------------------------------------------------------
void to_json(json& j, const PlcConfig& v);
void from_json(const json& j, PlcConfig& v);
void to_json(json& j, const FlexivConfig& v);
void from_json(const json& j, FlexivConfig& v);
void to_json(json& j, const SrlinkConfig& v);
void from_json(const json& j, SrlinkConfig& v);
void to_json(json& j, const VisionConfig& v);
void from_json(const json& j, VisionConfig& v);
void to_json(json& j, const PrecisionStation& v);
void from_json(const json& j, PrecisionStation& v);
void to_json(json& j, const LocalizationConfig& v);
void from_json(const json& j, LocalizationConfig& v);
void to_json(json& j, const GrindConfig& v);
void from_json(const json& j, GrindConfig& v);
void to_json(json& j, const CutConfig& v);
void from_json(const json& j, CutConfig& v);
void to_json(json& j, const SafeLimitConfig& v);
void from_json(const json& j, SafeLimitConfig& v);
void to_json(json& j, const CapacityConfig& v);
void from_json(const json& j, CapacityConfig& v);
void to_json(json& j, const CommonConfig& v);
void from_json(const json& j, CommonConfig& v);
void to_json(json& j, const TerminationConditionConfig& v);
void from_json(const json& j, TerminationConditionConfig& v);
void to_json(json& j, const RuntimeData& v);
void from_json(const json& j, RuntimeData& v);

// ---------------------------------------------------------------------------
// AppConfig singleton
// ---------------------------------------------------------------------------

/**
 * @brief Process-wide configuration store.
 *
 * Thread-safe after construction. Readers take a shared lock; writers
 * (Load / Save / trajectory mutation) take an exclusive lock and bump a
 * version counter so subscribers can invalidate caches.
 *
 * Files are laid out under @p config_dir (default "./config"):
 *   - config.json : static-ish device + threshold config
 *   - data.json   : runtime-mutable line-scan coords + trajectories
 */
class AppConfig {
public:
    /// @return The process-wide singleton.
    static AppConfig& Instance();

    /**
     * @brief Load both config.json and data.json from @p config_dir.
     *
     * Missing files are NOT fatal: defaults are kept and Save() will write
     * them out on first opportunity. Malformed JSON returns a negative code
     * and keeps the previously-loaded snapshot (or defaults).
     *
     * @param config_dir Directory containing config.json / data.json.
     * @return 0 on success; negative on parse error.
     */
    int Load(const std::string& config_dir = "./config");

    /// @brief Persist config.json (device + threshold block).
    int Save() const;

    /// @brief Persist data.json (line-scan coords + trajectories).
    int SaveData() const;

    /// @return Monotonic version; increments on every successful commit.
    uint64_t Version() const;

    // ---- Read-only accessors (thread-safe via shared lock) -----------------
    PlcConfig                 plc()         const;
    FlexivConfig              flexiv()      const;
    SrlinkConfig              srlink()       const;
    VisionConfig              vision()      const;
    LocalizationConfig        localization() const;
    GrindConfig               grind()       const;
    CutConfig                 cut()         const;
    SafeLimitConfig           safeLimit()    const;
    CapacityConfig            capacity()    const;
    CommonConfig               common()      const;
    TerminationConditionConfig termination() const;
    RuntimeData               runtime()     const;

    /// @return A full consistent snapshot (copied under lock).
    AppSnapshot snapshot() const;

    // ---- Runtime-data mutation (data.json) ---------------------------------
    /// Get a persisted grind reference trajectory (segment point list,
    /// every 2 points form one segment, mm); empty if absent.
    std::vector<std::vector<double>> GetTrajectory(const std::string& key) const;

    /// Upsert a grind reference trajectory and persist data.json.
    void PutTrajectory(const std::string& key,
                       const std::vector<std::vector<double>>& points);

    /// Erase a grind reference trajectory and persist data.json.
    void EraseTrajectory(const std::string& key);

    /// Direct access to the line-scan coordinate bag (read-only view).
    std::map<std::string, std::vector<double>> lineScanCoords() const;

    // ---- Config writers (rare; e.g. HMI edit dialog) ----------------------
    /// Replace the static-ish block (config.json) atomically and persist.
    void UpdateConfig(const PlcConfig&,
                      const FlexivConfig&,
                      const SrlinkConfig&,
                      const VisionConfig&,
                      const LocalizationConfig&,
                      const GrindConfig&,
                      const CutConfig&,
                      const SafeLimitConfig&,
                      const CapacityConfig&,
                      const TerminationConditionConfig&);

private:
    AppConfig();
    ~AppConfig() = default;
    AppConfig(const AppConfig&) = delete;
    AppConfig& operator=(const AppConfig&) = delete;

    std::string configPath_() const;
    std::string dataPath_()   const;

    static int ReadJson(const std::string& file, json& out);
    static int WriteJson(const std::string& file, const json& j);

    // Lockless variants: caller must already hold mtx_ (shared or unique).
    int saveLocked() const;
    int saveDataLocked() const;

    mutable std::shared_mutex mtx_;
    std::string               dir_{"./config"};
    AppSnapshot               snap_;
    uint64_t                  version_ = 0;
};

}  // namespace config
}  // namespace wolif

#endif  // __WOLIF_CENTER_CONTROL_CONFIG_APP_CONFIG_H__
