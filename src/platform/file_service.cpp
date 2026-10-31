#include "platform/file_service.hpp"

#include <atomic>
#include <cstdio>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include <mgl3d/file.hpp>
#include "core/log_internal.hpp"

#if defined(MGL3D_PLATFORM_WEB)
#include <emscripten/fetch.h>
#endif

namespace mgl3d {

struct PendingRequest {
    FileRequestHandle handle{};
    std::string uri{};
    std::string expected_hash{};
    FileService::Callback callback{};
    std::atomic<bool> cancelled{false};
    FileResult result{};
    bool complete{false};
};

struct FileService::Impl {
    HandlePool<FileRequestTag> pool;
    Logger* logger{nullptr};
    std::mutex mutex{};
    std::vector<std::shared_ptr<PendingRequest>> active_requests{};
    std::vector<std::pair<FileService::Callback, FileResult>> pending_deliveries{};
};

FileService::FileService() : impl_(std::make_unique<Impl>()) {}
FileService::~FileService() = default;

#if !defined(MGL3D_PLATFORM_WEB)
// Native: read file synchronously on a helper thread, deliver via mutex-protected queue.
static void read_file_async(std::shared_ptr<PendingRequest> req, FileService::Impl* impl) {
    if (req->cancelled.load()) {
        std::lock_guard lock(impl->mutex);
        FileResult r;
        r.status = FileRequestStatus::Cancelled;
        impl->pending_deliveries.emplace_back(std::move(req->callback), std::move(r));
        return;
    }

    // Resolve logical URI to a filesystem path.
    // For E1 the URI is used directly as a path.
    const std::string path{req->uri};

    std::FILE* f = std::fopen(path.c_str(), "rb");
    FileResult result;
    if (!f) {
        result.status = FileRequestStatus::NotFound;
        result.error_message = "Cannot open: " + path;
    } else {
        std::fseek(f, 0, SEEK_END);
        const long size = std::ftell(f);
        std::fseek(f, 0, SEEK_SET);
        if (size > 0) {
            result.bytes.resize(static_cast<std::size_t>(size));
            const std::size_t read = std::fread(result.bytes.data(), 1, static_cast<std::size_t>(size), f);
            if (read != static_cast<std::size_t>(size)) {
                result.status = FileRequestStatus::IoError;
                result.error_message = "Short read: " + path;
                result.bytes.clear();
            } else {
                result.status = FileRequestStatus::Complete;
            }
        } else {
            result.status = FileRequestStatus::Complete;
        }
        std::fclose(f);
    }

    if (req->cancelled.load()) {
        result.status = FileRequestStatus::Cancelled;
        result.bytes.clear();
    }

    std::lock_guard lock(impl->mutex);
    impl->pending_deliveries.emplace_back(std::move(req->callback), std::move(result));
}
#endif

FileRequestHandle FileService::request(
    std::string_view uri,
    Callback callback,
    std::string_view expected_hash
) {
    auto req = std::make_shared<PendingRequest>();
    {
        std::lock_guard lock(impl_->mutex);
        req->handle = impl_->pool.acquire();
        req->uri = std::string(uri);
        req->expected_hash = std::string(expected_hash);
        req->callback = std::move(callback);
        impl_->active_requests.push_back(req);
    }

#if defined(MGL3D_PLATFORM_WEB)
    // Browser: use emscripten_fetch for async HTTP GET.
    emscripten_fetch_attr_t attr;
    emscripten_fetch_attr_init(&attr);
    std::strcpy(attr.requestMethod, "GET");
    attr.attributes = EMSCRIPTEN_FETCH_LOAD_TO_MEMORY;

    // Store impl pointer and request shared_ptr in userData via heap allocation.
    struct FetchCtx {
        std::shared_ptr<PendingRequest> req;
        FileService::Impl* impl;
    };
    auto* ctx = new FetchCtx{req, impl_.get()};
    attr.userData = ctx;

    attr.onsuccess = [](emscripten_fetch_t* fetch) {
        auto* ctx = static_cast<FetchCtx*>(fetch->userData);
        FileResult result;
        result.status = FileRequestStatus::Complete;
        result.bytes.resize(static_cast<std::size_t>(fetch->numBytes));
        std::memcpy(result.bytes.data(), fetch->data,
                    static_cast<std::size_t>(fetch->numBytes));

        std::lock_guard lock(ctx->impl->mutex);
        ctx->impl->pending_deliveries.emplace_back(std::move(ctx->req->callback), std::move(result));
        delete ctx;
        emscripten_fetch_close(fetch);
    };
    attr.onerror = [](emscripten_fetch_t* fetch) {
        auto* ctx = static_cast<FetchCtx*>(fetch->userData);
        FileResult result;
        result.status = FileRequestStatus::IoError;
        result.error_message = "HTTP error: " + std::to_string(fetch->status);

        std::lock_guard lock(ctx->impl->mutex);
        ctx->impl->pending_deliveries.emplace_back(std::move(ctx->req->callback), std::move(result));
        delete ctx;
        emscripten_fetch_close(fetch);
    };

    emscripten_fetch(&attr, std::string(uri).c_str());
#else
    // Native: dispatch to a detached thread.
    auto* impl_ptr = impl_.get();
    std::thread([r = req, impl_ptr]() mutable {
        read_file_async(std::move(r), impl_ptr);
    }).detach();
#endif

    return req->handle;
}

void FileService::cancel(FileRequestHandle handle) noexcept {
    std::lock_guard lock(impl_->mutex);
    for (auto& r : impl_->active_requests) {
        if (r->handle == handle) {
            r->cancelled.store(true);
            break;
        }
    }
}

std::span<const std::byte> FileService::embedded_bytes(std::string_view) const noexcept {
    return {};
}

void FileService::drain_completions() {
    std::vector<std::pair<Callback, FileResult>> deliveries;
    {
        std::lock_guard lock(impl_->mutex);
        deliveries.swap(impl_->pending_deliveries);
        // Prune completed requests
        impl_->active_requests.erase(
            std::remove_if(
                impl_->active_requests.begin(),
                impl_->active_requests.end(),
                [](const std::shared_ptr<PendingRequest>& r) { return r->complete || r->cancelled.load(); }
            ),
            impl_->active_requests.end()
        );
    }
    for (auto& [cb, result] : deliveries) {
        if (cb) { cb(std::move(result)); }
    }
}

namespace detail {

void file_service_init(FileService& /*svc*/, Logger& /*logger*/) {}
void file_service_shutdown(FileService& /*svc*/) noexcept {}

}  // namespace detail

}  // namespace mgl3d
