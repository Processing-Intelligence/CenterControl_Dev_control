/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "Recipe/ProfileMaterial.h"
#include "Recipe/SessionGuard.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <sys/stat.h>

#include "Event/event_bus.h"
#include "Event/events.h"
#include "cc_log.h"

namespace wolif {
namespace recipe {

namespace {
std::string MakeCsvPath(const std::string& dir, uint64_t seq) {
    return dir + "/profile_" + std::to_string(seq) + ".csv";
}

std::string MakeXdataPath(const std::string& dir, uint64_t seq) {
    return dir + "/profile_" + std::to_string(seq) + "_x.csv";
}

bool MakeDir(const std::string& dir) {
    if (dir.empty()) return false;
    if (::mkdir(dir.c_str(), 0755) == 0) return true;
    return errno == EEXIST;   // 已存在也视为成功
}
} // namespace

ProfileMaterial& ProfileMaterial::Instance() {
    static ProfileMaterial inst;
    return inst;
}

ProfileMaterial::ProfileMaterial() : pool_(new wolif::util::ThreadPool(2)) {}
ProfileMaterial::~ProfileMaterial() = default;

void ProfileMaterial::Configure(const std::string& csv_dir) {
    std::lock_guard<std::mutex> lk(mtx_);
    csv_dir_ = csv_dir.empty() ? "./captures" : csv_dir;
    MakeDir(csv_dir_);   // 目录不存在则创建（写盘前置条件）
    if (pool_ && pool_->size() == 0) {
        pool_.reset(new wolif::util::ThreadPool(2));
    }
}

// ── 流程接线：物料层订阅驱动的数据事件，从开启会话起全权负责事务 ──
void ProfileMaterial::Install() {
    std::lock_guard<std::mutex> lk(mtx_);
    if (sub_handle_.valid()) return;   // 幂等
    sub_handle_ = wolif::event::EventBus::instance().subscribe<wolif::event::SrlProfileReadEvent>(
        wolif::event::SrlProfileReadEvent::kTopic,
        [this](const wolif::event::SrlProfileReadEvent& ev) { OnProfileRead(ev); });
    CC::Log::Info("[ProfileMaterial] installed: subscribed {}",
                  wolif::event::SrlProfileReadEvent::kTopic);
}

void ProfileMaterial::Shutdown() {
    std::lock_guard<std::mutex> lk(mtx_);
    if (sub_handle_.valid()) {
        sub_handle_.disconnect();
        sub_handle_ = wolif::event::SubscriptionHandle();
    }
}

void ProfileMaterial::OnProfileRead(const wolif::event::SrlProfileReadEvent& ev) {
    // 数据事件不携带 seq：序号由物料层分配（驱动看不到物料层）。
    const uint64_t seq = NextSeq();

    // 开启会话 → 填充工作记录（不剔除 InvalidData，是什么存什么）
    wolif::recipe::SessionGuardT<wolif::recipe::ProfileMaterial> guard(this);
    auto& rec = Edit(guard.tx());
    rec.seq = seq;
    rec.width = ev.width;
    rec.x_pitch = ev.x_pitch;
    rec.csv_file.clear();     // 路径按 seq 生成，不沿用任何旧路径
    rec.xdata_file.clear();
    if (ev.heightdata) rec.heightdata = *ev.heightdata;   // 原样保留全部列
    if (ev.xdata) rec.xdata = *ev.xdata;                  // X 坐标 mm（居中）

    // 提交事务：默认 persist（主 CSV + X CSV，线程池执行）→ 成功 COW + committed；
    // 失败保留旧快照、会话析构回滚，并发布 persist_failed 供 UI/上层提示。
    if (!Commit(guard.tx())) {
        wolif::event::SrlProfilePersistFailedEvent fev;
        fev.width = ev.width;
        fev.x_pitch = ev.x_pitch;
        fev.csv_file = rec.csv_file;
        fev.error_code = -1;
        wolif::event::EventBus::instance().publish(
            wolif::event::SrlProfilePersistFailedEvent::kTopic, fev);
    }
}

uint64_t ProfileMaterial::NextSeq() {
    std::lock_guard<std::mutex> lk(mtx_);
    return ++seq_;
}

ProfileTransaction* ProfileMaterial::Begin() {
    ProfileTransaction* tx = new ProfileTransaction();
    std::lock_guard<std::mutex> lk(mtx_);
    tx->base = current_;
    tx->work = std::make_shared<ProfileRecord>();
    if (tx->base) {
        tx->work->version = tx->base->version;
        tx->work->width = tx->base->width;
        tx->work->x_pitch = tx->base->x_pitch;
        // 注意：不继承 csv_file/xdata_file —— 落盘路径每次按新 seq 生成，
        // 避免多帧测量相互覆盖（每帧一个独立文件）。
    }
    return tx;
}

ProfileRecord& ProfileMaterial::Edit(ProfileTransaction* tx) {
    if (!tx) throw std::runtime_error("ProfileMaterial::Edit: null tx");
    return *tx->work;
}

bool ProfileMaterial::Commit(ProfileTransaction* tx) {
    if (!tx || !tx->work) return false;

    // 1) 先定死落盘路径（未指定则按 seq 生成）：主 CSV + X 坐标 CSV。
    //    写进工作副本，供持久化 pending function 使用；随后拷贝一份记录快照
    //    交给线程池（worker 只读这份快照，不会看到事务后续被修改的工作副本）。
    std::string csv_path, xdata_path;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        csv_path = tx->work->csv_file.empty()
                       ? MakeCsvPath(csv_dir_, tx->work->seq)
                       : tx->work->csv_file;
        tx->work->csv_file = csv_path;
        if (!tx->work->xdata.empty()) {
            xdata_path = tx->work->xdata_file.empty()
                             ? MakeXdataPath(csv_dir_, tx->work->seq)
                             : tx->work->xdata_file;
            tx->work->xdata_file = xdata_path;
        }
    }
    ProfileRecord snapshot = *tx->work;
    snapshot.timestamp_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::system_clock::now().time_since_epoch())
                                .count();

    // 2) 生成持久化文件的 pending function 交给线程池：默认写主 CSV（三行式）
    //    + X 坐标 CSV（三行式，X mm 居中）。
    std::function<int(const ProfileRecord&)> persist = tx->persist;
    if (!persist) {
        persist = [](const ProfileRecord& rec) {
            int rc = WriteCsvFile(rec.csv_file, rec.width, rec.x_pitch,
                                  rec.heightdata);
            if (rc != 0 || rec.xdata.empty()) return rc;
            return WriteXCsvFile(rec.xdata_file, rec.width, rec.x_pitch,
                                 rec.xdata);
        };
    }

    int rc = 0;
    if (pool_) {
        try {
            auto fut = pool_->enqueue([persist, snapshot]() { return persist(snapshot); });
            rc = fut.get();   // 等待写盘结果（提交事务的前置条件）
        } catch (...) {
            rc = -1;
        }
    } else {
        rc = persist(snapshot);
    }
    if (rc != 0) {
        CC::Log::Warn("[ProfileMaterial] CSV persist failed, keep old snapshot");
        return false;
    }

    // 3) 提交事务：成功写完 → 交换 COW 快照 → 发布事件。
    std::shared_ptr<ProfileRecord> committed;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        const uint64_t newVersion = (current_ ? current_->version : 0) + 1;
        snapshot.version = newVersion;
        snapshot.csv_file = csv_path;
        committed = std::make_shared<ProfileRecord>(std::move(snapshot));
        current_ = committed;                 // copy-on-write: 读方持有旧快照不变
        seq_ = std::max(seq_, committed->seq);
    }
    tx->work.reset();   // 会话析构时不再回滚

    wolif::event::SrlProfileCommittedEvent ev;
    ev.version = committed->version;
    ev.seq = committed->seq;
    ev.width = committed->width;
    ev.x_pitch = committed->x_pitch;
    ev.csv_file = committed->csv_file;
    ev.xdata_file = committed->xdata_file;
    ev.heightdata = std::make_shared<const std::vector<int>>(committed->heightdata);
    ev.xdata = std::make_shared<const std::vector<double>>(committed->xdata);
    wolif::event::EventBus::instance().publish(wolif::event::topic::kSrlProfileCommitted, ev);
    CC::Log::Info("[ProfileMaterial] committed v%llu -> %s",
                  (unsigned long long)committed->version, committed->csv_file.c_str());
    return true;
}

void ProfileMaterial::Rollback(ProfileTransaction* tx) {
    if (!tx || !tx->work) return;
    tx->work.reset();
}

ProfileSnapshot ProfileMaterial::GetSnapshot() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return current_;
}

uint64_t ProfileMaterial::Version() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return current_ ? current_->version : 0;
}

bool ProfileMaterial::Restore(const ProfileSnapshot& snap) {
    std::lock_guard<std::mutex> lk(mtx_);
    current_ = snap;
    return true;
}

std::string ProfileMaterial::BuildCsvContent(uint32_t width, double x_pitch,
                                             const std::vector<int>& heightdata) {
    std::ostringstream os;
    // 第一行：有多少列
    os << width << "\n";
    // 第二行：每行的间距（mm/列）
    os << x_pitch << "\n";
    // 第三行：flatten 的 heightdata（不剔除 InvalidData，是什么存什么）
    for (size_t i = 0; i < heightdata.size(); ++i) {
        if (i) os << ',';
        os << heightdata[i];
    }
    os << "\n";
    return os.str();
}

int ProfileMaterial::WriteCsvFile(const std::string& path, uint32_t width,
                                  double x_pitch,
                                  const std::vector<int>& heightdata) {
    if (path.empty()) return -1;
    const std::string content = BuildCsvContent(width, x_pitch, heightdata);

    // 原子写：先写临时文件，成功后再 rename，避免写一半的损坏文件。
    const std::string tmp = path + ".tmp";
    {
        std::ofstream of(tmp, std::ios::out | std::ios::trunc);
        if (!of) return -2;
        of.write(content.data(), static_cast<std::streamsize>(content.size()));
        of.flush();
        if (!of.good()) return -3;
    }
    if (std::remove(path.c_str()) != 0) {
        // 目标不存在时 remove 会失败，但 rename 仍可覆盖（POSIX）——忽略 ENOENT
    }
    if (std::rename(tmp.c_str(), path.c_str()) != 0) return -4;
    return 0;
}

std::string ProfileMaterial::BuildXCsvContent(uint32_t width, double x_pitch,
                                              const std::vector<double>& xdata) {
    std::ostringstream os;
    // 第一行：有多少列
    os << width << "\n";
    // 第二行：每行的间距（mm/列）
    os << x_pitch << "\n";
    // 第三行：flatten 的 X 坐标（mm，居中对称 pitch*i - pitch*width/2）
    for (size_t i = 0; i < xdata.size(); ++i) {
        if (i) os << ',';
        os.setf(std::ios::fixed, std::ios::floatfield);
        os.precision(6);
        os << xdata[i];
        os.unsetf(std::ios::floatfield);
    }
    os << "\n";
    return os.str();
}

int ProfileMaterial::WriteXCsvFile(const std::string& path, uint32_t width,
                                   double x_pitch,
                                   const std::vector<double>& xdata) {
    if (path.empty()) return -1;
    const std::string content = BuildXCsvContent(width, x_pitch, xdata);

    // 原子写：先写临时文件，成功后再 rename。
    const std::string tmp = path + ".tmp";
    {
        std::ofstream of(tmp, std::ios::out | std::ios::trunc);
        if (!of) return -2;
        of.write(content.data(), static_cast<std::streamsize>(content.size()));
        of.flush();
        if (!of.good()) return -3;
    }
    if (std::remove(path.c_str()) != 0) {
        // 目标不存在时 remove 会失败，但 rename 仍可覆盖（POSIX）——忽略 ENOENT
    }
    if (std::rename(tmp.c_str(), path.c_str()) != 0) return -4;
    return 0;
}

} // namespace recipe
} // namespace wolif
