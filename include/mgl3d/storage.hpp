#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <mgl3d/export.hpp>
#include <mgl3d/handle.hpp>

namespace mgl3d {

class Logger;

// ============================================================
// StorageStatus — outcome of an async storage operation
// ============================================================

enum class StorageStatus : std::uint8_t {
    Ok,
    NotFound,
    Cancelled,
    QuotaExceeded,
    PermissionDenied,
    Unavailable,
    IoError,
};

// ============================================================
// StorageReadResult
// ============================================================

struct StorageReadResult {
    StorageStatus status{StorageStatus::Ok};
    std::vector<std::byte> bytes{};
    std::string error_message{};

    [[nodiscard]] bool is_ok() const noexcept { return status == StorageStatus::Ok; }
};

// ============================================================
// StorageWriteResult
// ============================================================

struct StorageWriteResult {
    StorageStatus status{StorageStatus::Ok};
    std::string error_message{};

    [[nodiscard]] bool is_ok() const noexcept { return status == StorageStatus::Ok; }
};

// ============================================================
// StorageRequestHandle
// ============================================================

struct StorageRequestTag {};
using StorageRequestHandle = Handle<StorageRequestTag>;

// ============================================================
// StorageService — persistent per-user blob storage
//
// Native: files in the platform user-data directory.
// Browser: IndexedDB (dispatched via EM_ASM).
//
// Keys are short application-defined identifiers (e.g.
// "settings", "save_slot_0").  The engine owns path resolution;
// applications own serialization, versioning, and slot naming.
//
// Writes use atomic-replacement semantics where available.
// ============================================================

class MGL3D_API StorageService final {
public:
    using ReadCallback = std::function<void(StorageReadResult)>;
    using WriteCallback = std::function<void(StorageWriteResult)>;
    using ExistsCallback = std::function<void(bool)>;

    StorageService();
    ~StorageService();

    StorageService(const StorageService&) = delete;
    StorageService& operator=(const StorageService&) = delete;

    // Read a blob. Delivers StorageStatus::NotFound if missing.
    [[nodiscard]] StorageRequestHandle read(std::string_view key, ReadCallback callback);

    // Write a blob.  Overwrites any existing value atomically.
    [[nodiscard]] StorageRequestHandle write(
        std::string_view key,
        std::span<const std::byte> data,
        WriteCallback callback
    );

    // Delete a blob.  Delivers StorageStatus::NotFound if already absent.
    [[nodiscard]] StorageRequestHandle remove(std::string_view key, WriteCallback callback);

    // Check existence without reading content.
    [[nodiscard]] StorageRequestHandle exists(std::string_view key, ExistsCallback callback);

    struct Impl;

private:
    friend class Engine;

    // Called by the engine at the safe completion boundary.
    void drain_completions();

    // Called by the engine during initialization.
    void set_base_path(std::string_view path);
    void set_logger(Logger* logger) noexcept;

    std::unique_ptr<Impl> impl_;
};

}  // namespace mgl3d
