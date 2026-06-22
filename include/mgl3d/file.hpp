#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include <mgl3d/export.hpp>
#include <mgl3d/handle.hpp>
#include <mgl3d/status.hpp>

namespace mgl3d {

// ============================================================
// FileRequestStatus — completion state of an async byte read
// ============================================================

enum class FileRequestStatus : std::uint8_t {
    Pending,      // request is in flight
    Complete,     // bytes are ready
    Cancelled,    // cancel() was called before completion
    NotFound,     // URI resolved to a missing resource
    IoError,      // read or HTTP error
    HashMismatch, // expected hash was provided and did not match
};

// ============================================================
// FileResult — delivered to the completion callback
// ============================================================

struct FileResult {
    FileRequestStatus status{FileRequestStatus::Pending};
    std::vector<std::byte> bytes{};
    std::string error_message{};

    [[nodiscard]] bool is_ok() const noexcept { return status == FileRequestStatus::Complete; }
};

// ============================================================
// FileRequestHandle — returned by FileService::request()
// Cancel via FileService::cancel(handle).
// ============================================================

struct FileRequestTag {};
using FileRequestHandle = Handle<FileRequestTag>;

// ============================================================
// FileService — asynchronous logical-URI byte reads
//
// Native: reads ordinary files; completions are dispatched
//   at the engine's safe completion boundary.
// Browser: resolves logical IDs to hashed fetch URLs and reads
//   bytes asynchronously through the Emscripten fetch API.
//
// All runtime asset reads must use this service.
// Only engine boot code may use synchronous embedded bytes.
// ============================================================

class MGL3D_API FileService final {
public:
    using Callback = std::function<void(FileResult)>;

    FileService();
    ~FileService();

    FileService(const FileService&) = delete;
    FileService& operator=(const FileService&) = delete;

    // Begin an asynchronous read.
    // uri     — logical path (e.g. "assets/textures/hero.ktx2").
    // callback — invoked once on the main thread when done.
    // expected_hash — optional hex-encoded SHA-256; a mismatch
    //                 delivers FileRequestStatus::HashMismatch.
    [[nodiscard]] FileRequestHandle request(
        std::string_view uri,
        Callback callback,
        std::string_view expected_hash = {}
    );

    // Cancel a pending request.  If already complete the callback
    // has already been invoked and this is a no-op.
    void cancel(FileRequestHandle handle) noexcept;

    // Synchronous embedded-byte access (boot code only).
    // Returns an empty span if the key is not found.
    [[nodiscard]] std::span<const std::byte> embedded_bytes(std::string_view key) const noexcept;

    struct Impl;

private:
    friend class Engine;

    // Called by the engine at the safe completion boundary to drain
    // completed I/O callbacks onto the main thread.
    void drain_completions();

    std::unique_ptr<Impl> impl_;
};

}  // namespace mgl3d
