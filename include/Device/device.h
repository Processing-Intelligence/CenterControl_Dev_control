/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#ifndef __WOLIF_CENTER_CONTROL_DEVICE_H__
#define __WOLIF_CENTER_CONTROL_DEVICE_H__

#include <cstdint>
#include <string>
#include <vector>
#include <functional>

namespace wolif {
namespace device_abstraction {

/**
 * @brief Access direction of a PLC data point.
 */
enum class Access : std::uint8_t {
    READ,   ///< Read-only point.
    WRITE,  ///< Write-only point.
    RW      ///< Read-write point.
};

/**
 * @brief Scalar type of a PLC data point.
 */
enum class DataType : std::uint8_t {
    U8,    ///< uint8_t.
    I16,   ///< int16_t.
    I32    ///< int32_t.
};

/**
 * @brief One PLC data point (logical id + transport metadata).
 */
struct DataPoint {
    std::string id;                 ///< Logical id, e.g. "function_state".
    Access access;                  ///< Read / write / read-write.
    int db;                         ///< S7 DB number.
    int start;                      ///< Byte offset inside the DB.
    int size;                       ///< Size in bytes.
    DataType type;                  ///< Scalar type.
    std::string description;        ///< Human-readable description.
};

/**
 * @brief Legacy low-level device interface (point-table based).
 *
 * Newer code should prefer IDeviceExt + IRegisterStrategy; this interface is
 * retained for the existing PLCDevice implementation.
 */
class IDevice {
public:
    virtual ~IDevice() = 0;

    /// @brief Open the connection.
    virtual bool Open() = 0;
    /// @brief Close the connection.
    virtual void Close() = 0;

    /// @return The list of data points exposed by this device.
    virtual const std::vector<DataPoint>& DataPoints() const = 0;

    /**
     * @brief Read a point by id.
     * @param id    Logical point id.
     * @param out   Output buffer.
     * @param size  Buffer size in bytes.
     * @return true on success.
     */
    virtual bool Read(const std::string& id, void* out, int size) = 0;

    /**
     * @brief Write a point by id.
     * @param id    Logical point id.
     * @param value Value buffer.
     * @param size  Buffer size in bytes.
     * @return true on success.
     */
    virtual bool Write(const std::string& id, const void* value, int size) = 0;
};

/**
 * @brief S7 PLC driver (snap7 backend).
 *
 * Builds a point table on construction and dispatches Read/Write over the
 * S7 protocol. Supports before/after read/write hooks for instrumentation.
 */
class PLCDevice : public IDevice {
public:
    PLCDevice();
    ~PLCDevice() override = default;
    bool Open() override;
    void Close() override;
    const std::vector<device_abstraction::DataPoint>& DataPoints() const override;
    bool Read(const std::string& id, void* out, int size) override;
    bool Write(const std::string& id, const void* value, int size) override;

    /// @brief Set S7 connection parameters.
    void SetTarget(std::string ip, int rack, int slot) { ip_ = std::move(ip); rack_ = rack; slot_ = slot; }
    /// @brief Open with explicit target parameters.
    bool Open(std::string ip, int rack, int slot);

    /// @brief Hook invoked before each read.
    void SetBeforeReadCb(std::function<void()> brcb) { before_read_callback_ = std::move(brcb); }
    /// @brief Hook invoked during each read (return non-zero to short-circuit).
    void SetReadCb(std::function<bool()> rcb) { read_callback_ = std::move(rcb); }
    /// @brief Hook invoked after each read.
    void SetAfterReadCb(std::function<void()> arcb) { after_read_callback_ = std::move(arcb); }
    /// @brief Hook invoked before each write.
    void SetBeforeWriteCb(std::function<void()> bwcb) { before_write_callback_ = std::move(bwcb); }
    /// @brief Hook invoked during each write (return non-zero to short-circuit).
    void SetWriteCb(std::function<int()> wcb) { write_callback_ = std::move(wcb); }
    /// @brief Hook invoked after each write.
    void SetAfterWriteCb(std::function<void()> awcb) { after_write_callback_ = std::move(awcb); }

private:
    const device_abstraction::DataPoint* FindPoint(const std::string& id) const;
    static const std::vector<device_abstraction::DataPoint>& BuildAddressTable();
    std::string ip_;
    int rack_ = 0;
    int slot_ = 0;
    std::function<void()> before_read_callback_;
    std::function<int()> read_callback_;
    std::function<void()> after_read_callback_;
    std::function<void()> before_write_callback_;
    std::function<int()> write_callback_;
    std::function<void()> after_write_callback_;
};

} // namespace device_abstraction
} // namespace wolif
#endif
