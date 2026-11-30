/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Versioned material for line-scan profile data.
 *
 * LAYERING (mechanism vs. flow):
 *   - Device drivers NEVER see this class. They only talk to the EventBus
 *     (publish SrlProfileReadEvent after reading raw data) and the error
 *     manager. The material layer and the driver interact exclusively via
 *     events.
 *   - The persistence/commit flow - from opening the session onwards - is
 *     entirely owned by the material layer: ProfileMaterial::Install()
 *     subscribes to the data event and runs the whole transaction
 *     (Begin -> Edit -> pending CSV write on the thread pool -> Commit ->
 *     COW snapshot -> SrlProfileCommittedEvent / persist-failed event).
 *
 * EXTENSIBILITY:
 *   - New device: its driver publishes its own "data ready" event (e.g.
 *     flexiv.scan.read); a material subscribes to that topic in Install().
 *   - New material: implement IVersionMaterial (or this pattern) + Install()
 *     subscribing to its data topic, then register it in
 *     common/Application/application_base.cpp::probeDevices() next to the
 *     existing ProfileMaterial::Install() line.
 *
 * Mirrors the RecipeManager / IVersionMaterial transactional & COW pattern
 * (see Recipe/IVersioned.h), but for camera height profiles:
 *
 *   Begin()        -> open a transaction, working copy of the last snapshot
 *   Edit(tx)       -> mutable ProfileRecord to fill (width / x_pitch / heights)
 *   tx->persist    -> the pending function that writes the persistent CSV file;
 *                     handed to the internal thread pool by Commit()
 *   Commit(tx)     -> run persist on the pool; on success swap the immutable
 *                     snapshot (shared_ptr<const ProfileRecord> = copy-on-write)
 *                     and publish SrlProfileCommittedEvent; on failure keep the
 *                     old snapshot and return false (caller may Rollback)
 *   Rollback(tx)   -> discard the working copy
 *   GetSnapshot()  -> stable, lock-free read of the committed record
 *
 * CSV format (locked by requirement):
 *   line 1: number of columns (width)
 *   line 2: spacing per column in mm (x_pitch, "每行的间距")
 *   line 3: flattened heightdata - every value as read, InvalidData kept
 *           (是什么存什么，不剔除)
 *
 * X coordinates are persisted separately to a second file
 * (profile_<seq>_x.csv, same 3-line shape): line 3 is the per-column
 * X position in mm, centered symmetrically (pitch*i - pitch*width/2),
 * matching the front-end plot layout.
 */

#ifndef __WOLIF_CENTER_CONTROL_RECIPE_PROFILE_MATERIAL_H__
#define __WOLIF_CENTER_CONTROL_RECIPE_PROFILE_MATERIAL_H__

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "ThreadPool.h"
#include "Event/events.h"
#include "Event/event_bus.h"

namespace wolif {
namespace recipe {

/**
 * @brief One line-scan profile record (immutable once committed).
 */
struct ProfileRecord {
    uint64_t version = 0;               ///< committed material version
    uint64_t seq = 0;                   ///< profile sequence number
    uint32_t width = 0;                 ///< number of columns (X points)
    double x_pitch = 0.0;               ///< spacing per column, mm
    std::vector<int> heightdata;        ///< raw heights (InvalidData kept)
    std::vector<double> xdata;          ///< per-column X position, mm (centered)
    std::string csv_file;               ///< persisted height CSV path
    std::string xdata_file;             ///< persisted X-coordinate CSV path
    int64_t timestamp_ms = 0;           ///< wall-clock of the commit
};

/// Immutable, copy-on-write friendly snapshot (shared_ptr<const ...>).
using ProfileSnapshot = std::shared_ptr<const ProfileRecord>;

/**
 * @brief Open transaction on ProfileMaterial.
 */
struct ProfileTransaction {
    ProfileSnapshot base;                          ///< snapshot at Begin()
    std::shared_ptr<ProfileRecord> work;           ///< mutable working copy (COW)
    /// Pending function: persist the given committed record. Handed to the
    /// thread pool by Commit(); Commit fills csv_file before invoking it.
    std::function<int(const ProfileRecord&)> persist;
};

/**
 * @brief Versioned material for line-scan profiles (see file doc).
 */
class ProfileMaterial {
public:
    static ProfileMaterial& Instance();

    /// @brief Set the directory the CSV files land in (created if missing).
    void Configure(const std::string& csv_dir);

    // ---- flow wiring (material layer owns the persistence pipeline) ----
    /// @brief Subscribe to the driver's data event (srlink.profile.read) and
    ///        run the full transaction on each read. Idempotent.
    void Install();
    /// @brief Unsubscribe (stop consuming driver data events).
    void Shutdown();

    // ---- versioned-material interface (same shape as IVersionMaterial) ----
    /// @brief Open a transaction. Returns nullptr when the material is closed.
    ProfileTransaction* Begin();
    /// @brief Mutable working record of the transaction.
    ProfileRecord& Edit(ProfileTransaction* tx);
    /// @brief Run tx->persist on the thread pool; on success swap the COW
    ///        snapshot and publish SrlProfileCommittedEvent.
    bool Commit(ProfileTransaction* tx);
    /// @brief Discard the working copy (no-op when the tx is closed).
    void Rollback(ProfileTransaction* tx);
    /// @brief Stable read of the latest committed record (nullptr if none).
    ProfileSnapshot GetSnapshot() const;
    /// @brief Version of the latest committed record.
    uint64_t Version() const;
    /// @brief Restore a snapshot as the current version.
    bool Restore(const ProfileSnapshot& snap);

    // ---- CSV helpers (usable standalone) ----
    /// @brief Build the 3-line CSV content (col count / pitch / flatten heights).
    static std::string BuildCsvContent(uint32_t width, double x_pitch,
                                       const std::vector<int>& heightdata);
    /// @brief Write the CSV file atomically (tmp + rename). 0 on success.
    static int WriteCsvFile(const std::string& path, uint32_t width,
                            double x_pitch, const std::vector<int>& heightdata);
    /// @brief Build the 3-line X-coordinate CSV content (col count / pitch / X mm).
    static std::string BuildXCsvContent(uint32_t width, double x_pitch,
                                        const std::vector<double>& xdata);
    /// @brief Write the X-coordinate CSV file atomically (tmp + rename). 0 on success.
    static int WriteXCsvFile(const std::string& path, uint32_t width,
                             double x_pitch, const std::vector<double>& xdata);

    /// @brief Next profile sequence number (thread-safe counter).
    uint64_t NextSeq();

private:
    /// @brief EventBus handler: open session -> fill -> commit (owned here).
    void OnProfileRead(const wolif::event::SrlProfileReadEvent& ev);
    ProfileMaterial();
    ~ProfileMaterial();
    ProfileMaterial(const ProfileMaterial&) = delete;
    ProfileMaterial& operator=(const ProfileMaterial&) = delete;

    mutable std::mutex mtx_;
    ProfileSnapshot current_;              ///< COW: readers keep the old snapshot
    std::string csv_dir_ = "./captures";
    uint64_t seq_ = 0;
    wolif::event::SubscriptionHandle sub_handle_;   ///< driver data event subscription
    std::unique_ptr<wolif::util::ThreadPool> pool_;
};

} // namespace recipe
} // namespace wolif

#endif // __WOLIF_CENTER_CONTROL_RECIPE_PROFILE_MATERIAL_H__
