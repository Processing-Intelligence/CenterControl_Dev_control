/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "Config/AppConfig.h"
#include "cc_log.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <utility>

namespace fs = std::filesystem;

namespace wolif {
namespace config {

// ---------------------------------------------------------------------------
// JSON adapters
// ---------------------------------------------------------------------------

#define WOLIF_OPT(j, name, obj) \
    if (j.contains(#name)) obj.name = j[#name].get<decltype(obj.name)>();

void to_json(json& j, const PlcConfig& v) {
    j = json{{"ip", v.ip}, {"port", v.port}, {"rack", v.rack}, {"slot", v.slot}};
}
void from_json(const json& j, PlcConfig& v) {
    WOLIF_OPT(j, ip, v);
    WOLIF_OPT(j, port, v);
    WOLIF_OPT(j, rack, v);
    WOLIF_OPT(j, slot, v);
}

void to_json(json& j, const FlexivConfig& v) {
    j = json{{"ip", v.ip}, {"port", v.port}};
}
void from_json(const json& j, FlexivConfig& v) {
    WOLIF_OPT(j, ip, v);
    WOLIF_OPT(j, port, v);
}

void to_json(json& j, const SrlinkConfig& v) {
    j = json{{"ip", v.ip}, {"port", v.port}};
}
void from_json(const json& j, SrlinkConfig& v) {
    WOLIF_OPT(j, ip, v);
    WOLIF_OPT(j, port, v);
}

void to_json(json& j, const VisionConfig& v) {
    j = json{{"linescan_ip", v.linescan_ip},
             {"image_processing", v.image_processing},
             {"detection_model", v.detection_model}};
}
void from_json(const json& j, VisionConfig& v) {
    WOLIF_OPT(j, linescan_ip, v);
    WOLIF_OPT(j, detection_model, v);
    if (j.contains("image_processing")) {
        v.image_processing =
            j["image_processing"].get<std::map<std::string, double>>();
    }
}

void to_json(json& j, const PrecisionStation& v) {
    j = json{{"aubo_tpos", v.aubo_tpos}, {"rotary_pos", v.rotary_pos}};
}
void from_json(const json& j, PrecisionStation& v) {
    WOLIF_OPT(j, aubo_tpos, v);
    WOLIF_OPT(j, rotary_pos, v);
}

void to_json(json& j, const LocalizationConfig& v) {
    j = json{{"timeout_ms", v.timeout_ms},
             {"settle_ms", v.settle_ms},
             {"max_iter", v.max_iter},
             {"accuracy", v.accuracy},
             {"precision_points", v.precision_points}};
}
void from_json(const json& j, LocalizationConfig& v) {
    WOLIF_OPT(j, timeout_ms, v);
    WOLIF_OPT(j, settle_ms, v);
    WOLIF_OPT(j, max_iter, v);
    WOLIF_OPT(j, accuracy, v);
    if (j.contains("precision_points")) {
        v.precision_points =
            j["precision_points"].get<std::map<std::string, PrecisionStation>>();
    }
}

void to_json(json& j, const GrindConfig& v) {
    j = json{{"ip", v.ip},
             {"port", v.port},
             {"auto_motor_pwm", v.auto_motor_pwm},
             {"program_num", v.program_num},
             {"timeout_ms", v.timeout_ms},
             {"settle_ms", v.settle_ms},
             {"grind_offset", v.grind_offset},
             {"force_exit_count", v.force_exit_count}};
}
void from_json(const json& j, GrindConfig& v) {
    WOLIF_OPT(j, ip, v);
    WOLIF_OPT(j, port, v);
    WOLIF_OPT(j, auto_motor_pwm, v);
    WOLIF_OPT(j, program_num, v);
    WOLIF_OPT(j, timeout_ms, v);
    WOLIF_OPT(j, settle_ms, v);
    WOLIF_OPT(j, grind_offset, v);
    WOLIF_OPT(j, force_exit_count, v);
}

void to_json(json& j, const CutConfig& v) {
    j = json{{"ip", v.ip},
             {"port", v.port},
             {"program_num", v.program_num},
             {"timeout_ms", v.timeout_ms},
             {"settle_ms", v.settle_ms}};
}
void from_json(const json& j, CutConfig& v) {
    WOLIF_OPT(j, ip, v);
    WOLIF_OPT(j, port, v);
    WOLIF_OPT(j, program_num, v);
    WOLIF_OPT(j, timeout_ms, v);
    WOLIF_OPT(j, settle_ms, v);
}

void to_json(json& j, const SafeLimitConfig& v) {
    j = json{{"x_min", v.x_min}, {"x_max", v.x_max},
             {"y_min", v.y_min}, {"y_max", v.y_max},
             {"z_min", v.z_min}, {"z_max", v.z_max}};
}
void from_json(const json& j, SafeLimitConfig& v) {
    WOLIF_OPT(j, x_min, v);
    WOLIF_OPT(j, x_max, v);
    WOLIF_OPT(j, y_min, v);
    WOLIF_OPT(j, y_max, v);
    WOLIF_OPT(j, z_min, v);
    WOLIF_OPT(j, z_max, v);
}

void to_json(json& j, const CapacityConfig& v) {
    j = json{{"tool_slots", v.tool_slots}, {"max_pieces", v.max_pieces}};
}
void from_json(const json& j, CapacityConfig& v) {
    WOLIF_OPT(j, tool_slots, v);
    WOLIF_OPT(j, max_pieces, v);
}

void to_json(json& j, const CommonConfig& v) {
    j = json{{"timeout_ms", v.timeout_ms}, {"settle_ms", v.settle_ms}};
}
void from_json(const json& j, CommonConfig& v) {
    WOLIF_OPT(j, timeout_ms, v);
    WOLIF_OPT(j, settle_ms, v);
}

void to_json(json& j, const TerminationConditionConfig& v) {
    j = json{{"top_line", v.top_line},
             {"bottom_line", v.bottom_line},
             {"height", v.height},
             {"position", v.position},
             {"force", v.force}};
}
void from_json(const json& j, TerminationConditionConfig& v) {
    WOLIF_OPT(j, top_line, v);
    WOLIF_OPT(j, bottom_line, v);
    WOLIF_OPT(j, height, v);
    WOLIF_OPT(j, position, v);
    WOLIF_OPT(j, force, v);
}

void to_json(json& j, const RuntimeData& v) {
    j = json{{"line_scan_coords", v.line_scan_coords},
             {"grind_reference_trajectories", v.grind_reference_trajectories}};
}
void from_json(const json& j, RuntimeData& v) {
    if (j.contains("line_scan_coords")) {
        v.line_scan_coords =
            j["line_scan_coords"].get<std::map<std::string, std::vector<double>>>();
    }
    if (j.contains("grind_reference_trajectories")) {
        // Segment point lists (每两个点一条线段，坐标 mm，与 release 版一致)
        v.grind_reference_trajectories =
            j["grind_reference_trajectories"].get<TrajectoryMap>();
    }
    // NOTE: legacy key "GrindReferenceTrajectory" (single vector<double> plane)
    // is intentionally ignored — format was superseded by the segment-point model.
}

#undef WOLIF_OPT

// ---------------------------------------------------------------------------
// AppConfig
// ---------------------------------------------------------------------------

AppConfig& AppConfig::Instance() {
    static AppConfig inst;
    return inst;
}

AppConfig::AppConfig() = default;

std::string AppConfig::configPath_() const { return dir_ + "/config.json"; }
std::string AppConfig::dataPath_()   const { return dir_ + "/data.json"; }

int AppConfig::ReadJson(const std::string& file, json& out) {
    std::ifstream ifs(file);
    if (!ifs.is_open()) {
        CC::Log::Warn("[config] open failed: {} (using defaults)", file);
        return 1;  // not fatal: missing file
    }
    try {
        ifs >> out;
    } catch (const std::exception& e) {
        CC::Log::Error("[config] parse error in {}: {}", file, e.what());
        return -2;
    }
    return 0;
}

int AppConfig::WriteJson(const std::string& file, const json& j) {
    std::ofstream ofs(file);
    if (!ofs.is_open()) {
        CC::Log::Error("[config] cannot write {}", file);
        return -1;
    }
    ofs << j.dump(2);
    return 0;
}

int AppConfig::Load(const std::string& config_dir) {
    std::unique_lock<std::shared_mutex> lk(mtx_);
    dir_ = config_dir;

    // Ensure directory exists for first-boot Save().
    std::error_code ec;
    fs::create_directories(dir_, ec);

    int rc = 0;
    json cfg;
    int r = ReadJson(configPath_(), cfg);
    if (r == 0) {
        try {
            if (cfg.contains("PLC"))          snap_.plc          = cfg["PLC"].get<PlcConfig>();
            if (cfg.contains("Flexiv"))       snap_.flexiv       = cfg["Flexiv"].get<FlexivConfig>();
            if (cfg.contains("Srlink"))      snap_.srlink       = cfg["Srlink"].get<SrlinkConfig>();
            if (cfg.contains("Vision"))      snap_.vision       = cfg["Vision"].get<VisionConfig>();
            if (cfg.contains("Localization")) snap_.localization = cfg["Localization"].get<LocalizationConfig>();
            if (cfg.contains("Grind"))       snap_.grind        = cfg["Grind"].get<GrindConfig>();
            if (cfg.contains("Cut"))          snap_.cut         = cfg["Cut"].get<CutConfig>();
            if (cfg.contains("SafeLimit"))   snap_.safe_limit   = cfg["SafeLimit"].get<SafeLimitConfig>();
            if (cfg.contains("Capacity"))    snap_.capacity     = cfg["Capacity"].get<CapacityConfig>();
            if (cfg.contains("Common"))      snap_.common       = cfg["Common"].get<CommonConfig>();
            if (cfg.contains("TerminationCondition"))
                snap_.termination = cfg["TerminationCondition"].get<TerminationConditionConfig>();
        } catch (const std::exception& e) {
            CC::Log::Error("[config] config.json field error: {}", e.what());
            rc = -3;
        }
    } else if (r < 0) {
        rc = r;
    }

    json dat;
    r = ReadJson(dataPath_(), dat);
    if (r == 0) {
        try {
            snap_.runtime = dat.get<RuntimeData>();
            // data.json also carries GrindOffset at top level (v2.1.0)
            if (dat.contains("GrindOffset")) {
                snap_.grind.grind_offset = dat["GrindOffset"].get<double>();
            }
        } catch (const std::exception& e) {
            CC::Log::Error("[config] data.json field error: {}", e.what());
            if (rc == 0) rc = -3;
        }
    } else if (r < 0) {
        if (rc == 0) rc = r;
    }

    // If no file was present at all, materialize defaults so the operator
    // has something to edit. We are already holding the unique_lock here,
    // so call the lockless variants (re-taking shared_lock would deadlock).
    if (r > 0) {
        saveLocked();
        saveDataLocked();
    }

    ++version_;
    CC::Log::Info("[config] loaded from {} (v{})", dir_, version_);
    return rc;
}

int AppConfig::Save() const {
    std::shared_lock<std::shared_mutex> lk(mtx_);
    return saveLocked();
}

int AppConfig::saveLocked() const {
    json j;
    j["PLC"]                 = snap_.plc;
    j["Flexiv"]              = snap_.flexiv;
    j["Srlink"]              = snap_.srlink;
    j["Vision"]              = snap_.vision;
    j["Localization"]        = snap_.localization;
    j["Grind"]               = snap_.grind;
    j["Cut"]                 = snap_.cut;
    j["SafeLimit"]           = snap_.safe_limit;
    j["Capacity"]             = snap_.capacity;
    j["Common"]              = snap_.common;
    j["TerminationCondition"] = snap_.termination;
    return WriteJson(configPath_(), j);
}

int AppConfig::SaveData() const {
    std::shared_lock<std::shared_mutex> lk(mtx_);
    return saveDataLocked();
}

int AppConfig::saveDataLocked() const {
    json j = snap_.runtime;
    j["GrindOffset"] = snap_.grind.grind_offset;
    return WriteJson(dataPath_(), j);
}

uint64_t AppConfig::Version() const {
    std::shared_lock<std::shared_mutex> lk(mtx_);
    return version_;
}

// ---- accessors: return by value under shared lock -------------------------
#define DEF_GETTER(T, name)                     \
    T AppConfig::name() const {                 \
        std::shared_lock<std::shared_mutex> lk(mtx_); \
        return snap_.name;                      \
    }
DEF_GETTER(PlcConfig, plc)
DEF_GETTER(FlexivConfig, flexiv)
DEF_GETTER(SrlinkConfig, srlink)
DEF_GETTER(VisionConfig, vision)
DEF_GETTER(LocalizationConfig, localization)
DEF_GETTER(GrindConfig, grind)
DEF_GETTER(CutConfig, cut)
SafeLimitConfig AppConfig::safeLimit() const { std::shared_lock<std::shared_mutex> lk(mtx_); return snap_.safe_limit; }
DEF_GETTER(CapacityConfig, capacity)
DEF_GETTER(CommonConfig, common)
DEF_GETTER(TerminationConditionConfig, termination)
DEF_GETTER(RuntimeData, runtime)
#undef DEF_GETTER

AppSnapshot AppConfig::snapshot() const {
    std::shared_lock<std::shared_mutex> lk(mtx_);
    return snap_;
}

std::vector<std::vector<double>> AppConfig::GetTrajectory(const std::string& key) const {
    std::shared_lock<std::shared_mutex> lk(mtx_);
    auto it = snap_.runtime.grind_reference_trajectories.find(key);
    if (it == snap_.runtime.grind_reference_trajectories.end()) return {};
    return it->second;
}

void AppConfig::PutTrajectory(const std::string& key,
                              const std::vector<std::vector<double>>& points) {
    {
        std::unique_lock<std::shared_mutex> lk(mtx_);
        snap_.runtime.grind_reference_trajectories[key] = points;
        ++version_;
    }
    SaveData();
}

void AppConfig::EraseTrajectory(const std::string& key) {
    {
        std::unique_lock<std::shared_mutex> lk(mtx_);
        snap_.runtime.grind_reference_trajectories.erase(key);
        ++version_;
    }
    SaveData();
}

std::map<std::string, std::vector<double>> AppConfig::lineScanCoords() const {
    std::shared_lock<std::shared_mutex> lk(mtx_);
    return snap_.runtime.line_scan_coords;
}

void AppConfig::UpdateConfig(const PlcConfig& p,
                             const FlexivConfig& f,
                             const SrlinkConfig& s,
                             const VisionConfig& v,
                             const LocalizationConfig& loc,
                             const GrindConfig& g,
                             const CutConfig& c,
                             const SafeLimitConfig& sl,
                             const CapacityConfig& cap,
                             const TerminationConditionConfig& tc) {
    {
        std::unique_lock<std::shared_mutex> lk(mtx_);
        snap_.plc = p;
        snap_.flexiv = f;
        snap_.srlink = s;
        snap_.vision = v;
        snap_.localization = loc;
        snap_.grind = g;
        snap_.cut = c;
        snap_.safe_limit = sl;
        snap_.capacity = cap;
        snap_.termination = tc;
        ++version_;
    }
    Save();
}

}  // namespace config
}  // namespace wolif
