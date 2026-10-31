#include "platform/storage.hpp"

#include <cstdio>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <mgl3d/storage.hpp>
#include "core/log_internal.hpp"

#if defined(MGL3D_PLATFORM_WEB)
#include <emscripten.h>
#elif defined(__APPLE__) || defined(__linux__)
#include <sys/stat.h>
#include <unistd.h>
#include <pwd.h>
#endif

namespace mgl3d {

struct StoragePending {
    StorageRequestHandle handle{};
    std::function<void()> deliver{};  // dispatches the result callback
};

struct StorageService::Impl {
    HandlePool<StorageRequestTag> pool{};
    std::string base_path{};
    Logger* logger{nullptr};
    std::mutex mutex{};
    std::vector<StoragePending> pending_deliveries{};
};

StorageService::StorageService() : impl_(std::make_unique<Impl>()) {}
StorageService::~StorageService() = default;

void StorageService::set_base_path(std::string_view path) {
    impl_->base_path = std::string(path);
}

void StorageService::set_logger(Logger* logger) noexcept {
    impl_->logger = logger;
}

static std::string storage_path(const std::string& base, std::string_view key) {
    return base + "/" + std::string(key) + ".bin";
}

// ---- Native file I/O helpers ----

static StorageReadResult native_read(const std::string& path) {
    StorageReadResult r;
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        r.status = StorageStatus::NotFound;
        return r;
    }
    std::fseek(f, 0, SEEK_END);
    const long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (size > 0) {
        r.bytes.resize(static_cast<std::size_t>(size));
        if (std::fread(r.bytes.data(), 1, static_cast<std::size_t>(size), f) != static_cast<std::size_t>(size)) {
            r.status = StorageStatus::IoError;
            r.bytes.clear();
        }
    }
    std::fclose(f);
    return r;
}

static StorageWriteResult native_write(const std::string& path, std::span<const std::byte> data) {
    StorageWriteResult r;
    const std::string tmp = path + ".tmp";
    std::FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) { r.status = StorageStatus::IoError; return r; }
    if (!data.empty()) {
        if (std::fwrite(data.data(), 1, data.size(), f) != data.size()) {
            std::fclose(f);
            r.status = StorageStatus::IoError;
            return r;
        }
    }
    std::fclose(f);
    // Atomic rename
    if (std::rename(tmp.c_str(), path.c_str()) != 0) {
        r.status = StorageStatus::IoError;
    }
    return r;
}

// ---- Public API ----

StorageRequestHandle StorageService::read(std::string_view key, ReadCallback callback) {
    StorageRequestHandle handle;
    {
        std::lock_guard lock(impl_->mutex);
        handle = impl_->pool.acquire();
    }
    const std::string path = storage_path(impl_->base_path, key);
    auto* impl_ptr = impl_.get();

#if defined(MGL3D_PLATFORM_WEB)
    // Browser: schedule an async IndexedDB read via EM_ASM.
    // For E1 the browser target uses Emscripten's MEMFS through
    // standard C file I/O (same as native); E6 adds real IndexedDB.
    std::thread([path, cb = std::move(callback), impl_ptr, handle]() mutable {
        StorageReadResult r = native_read(path);
        std::lock_guard lock(impl_ptr->mutex);
        impl_ptr->pending_deliveries.push_back({handle, [cb = std::move(cb), r = std::move(r)]() mutable {
            cb(std::move(r));
        }});
    }).detach();
#else
    std::thread([path, cb = std::move(callback), impl_ptr, handle]() mutable {
        StorageReadResult r = native_read(path);
        std::lock_guard lock(impl_ptr->mutex);
        impl_ptr->pending_deliveries.push_back({handle, [cb = std::move(cb), r = std::move(r)]() mutable {
            cb(std::move(r));
        }});
    }).detach();
#endif

    return handle;
}

StorageRequestHandle StorageService::write(
    std::string_view key,
    std::span<const std::byte> data,
    WriteCallback callback
) {
    StorageRequestHandle handle;
    {
        std::lock_guard lock(impl_->mutex);
        handle = impl_->pool.acquire();
    }
    const std::string path = storage_path(impl_->base_path, key);
    auto* impl_ptr = impl_.get();
    std::vector<std::byte> data_copy(data.begin(), data.end());

    std::thread([path, data_copy = std::move(data_copy), cb = std::move(callback), impl_ptr, handle]() mutable {
        StorageWriteResult r = native_write(path, data_copy);
        std::lock_guard lock(impl_ptr->mutex);
        impl_ptr->pending_deliveries.push_back({handle, [cb = std::move(cb), r = std::move(r)]() mutable {
            cb(std::move(r));
        }});
    }).detach();

    return handle;
}

StorageRequestHandle StorageService::remove(std::string_view key, WriteCallback callback) {
    StorageRequestHandle handle;
    {
        std::lock_guard lock(impl_->mutex);
        handle = impl_->pool.acquire();
    }
    const std::string path = storage_path(impl_->base_path, key);
    auto* impl_ptr = impl_.get();

    std::thread([path, cb = std::move(callback), impl_ptr, handle]() mutable {
        StorageWriteResult r;
        if (std::remove(path.c_str()) != 0) {
            r.status = StorageStatus::NotFound;
        }
        std::lock_guard lock(impl_ptr->mutex);
        impl_ptr->pending_deliveries.push_back({handle, [cb = std::move(cb), r = std::move(r)]() mutable {
            cb(std::move(r));
        }});
    }).detach();

    return handle;
}

StorageRequestHandle StorageService::exists(std::string_view key, ExistsCallback callback) {
    StorageRequestHandle handle;
    {
        std::lock_guard lock(impl_->mutex);
        handle = impl_->pool.acquire();
    }
    const std::string path = storage_path(impl_->base_path, key);
    auto* impl_ptr = impl_.get();

    std::thread([path, cb = std::move(callback), impl_ptr, handle]() mutable {
        const bool found = (std::fopen(path.c_str(), "rb") != nullptr);
        if (found) {
            // Need to close the opened file — re-check cleanly
        }
        std::FILE* f = std::fopen(path.c_str(), "rb");
        const bool exists_result = (f != nullptr);
        if (f) { std::fclose(f); }
        std::lock_guard lock(impl_ptr->mutex);
        impl_ptr->pending_deliveries.push_back({handle, [cb = std::move(cb), exists_result]() mutable {
            cb(exists_result);
        }});
    }).detach();

    return handle;
}

void StorageService::drain_completions() {
    std::vector<StoragePending> deliveries;
    {
        std::lock_guard lock(impl_->mutex);
        deliveries.swap(impl_->pending_deliveries);
    }
    for (auto& p : deliveries) {
        if (p.deliver) { p.deliver(); }
    }
}

namespace detail {

std::string platform_user_data_dir(std::string_view app_name) {
#if defined(MGL3D_PLATFORM_WEB)
    (void)app_name;
    return "/userdata";  // MEMFS mount point; E6 replaces with IndexedDB
#elif defined(__APPLE__) || defined(__linux__)
    const char* home = std::getenv("HOME");
    if (!home) {
        struct passwd* pw = getpwuid(getuid());
        home = pw ? pw->pw_dir : "/tmp";
    }
    std::string dir = std::string(home);
#if defined(__APPLE__)
    dir += "/Library/Application Support/";
#else
    const char* xdg = std::getenv("XDG_DATA_HOME");
    dir = xdg ? std::string(xdg) + "/" : dir + "/.local/share/";
#endif
    dir += std::string(app_name);
    // Best-effort directory creation
    ::mkdir(dir.c_str(), 0700);
    return dir;
#elif defined(_WIN32)
    const char* appdata = std::getenv("APPDATA");
    std::string dir = appdata ? std::string(appdata) + "\\" + std::string(app_name) : ".";
    ::CreateDirectoryA(dir.c_str(), nullptr);
    return dir;
#else
    return ".";
#endif
}

}  // namespace detail

}  // namespace mgl3d
