#pragma once

// ============================================================
// DeferredDeleteQueue — backend-agnostic deferred GPU deletion
//
// Resource IDs are enqueued from any phase and physically
// destroyed only when flush() runs while the owning context is
// current (§1.3, §8.2).  The deleter is a callable so the queue
// is unit-testable without an OpenGL context.
// ============================================================

#include <cstddef>
#include <utility>
#include <vector>

namespace mgl3d::detail {

template <typename DeleteFn>
class DeferredDeleteQueue {
public:
    explicit DeferredDeleteQueue(DeleteFn fn) : delete_fn_(std::move(fn)) {}

    void enqueue(unsigned int id) {
        if (id != 0) { pending_.push_back(id); }
    }

    [[nodiscard]] std::size_t pending_count() const noexcept { return pending_.size(); }

    // Destroy every pending resource and clear the queue; returns the count.
    std::size_t flush() {
        const std::size_t count = pending_.size();
        for (const unsigned int id : pending_) { delete_fn_(id); }
        pending_.clear();
        return count;
    }

    // Discard the queue without invoking the deleter (context already gone).
    void discard() noexcept { pending_.clear(); }

private:
    DeleteFn delete_fn_;
    std::vector<unsigned int> pending_;
};

// Class-template argument deduction guide for callable deleters.
template <typename DeleteFn>
DeferredDeleteQueue(DeleteFn) -> DeferredDeleteQueue<DeleteFn>;

}  // namespace mgl3d::detail
