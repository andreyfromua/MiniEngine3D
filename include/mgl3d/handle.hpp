#pragma once

#include <cstdint>
#include <limits>
#include <vector>

namespace mgl3d {

// ============================================================
// Handle<Tag> — typed generation handle
//
// Pairs a slot index with a generation counter so that stale
// references to recycled slots are detectable.  The null
// handle has generation == 0; all live handles have generation >= 1.
// Applications hold handles; the engine owns the matching pool.
// ============================================================

template <typename Tag, typename IndexType = std::uint32_t>
struct Handle {
    static constexpr IndexType k_null_index = std::numeric_limits<IndexType>::max();

    IndexType index{k_null_index};
    std::uint32_t generation{0};

    [[nodiscard]] constexpr bool is_valid() const noexcept {
        return index != k_null_index && generation != 0;
    }
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return is_valid(); }

    [[nodiscard]] constexpr bool operator==(const Handle& rhs) const noexcept = default;
    [[nodiscard]] constexpr bool operator!=(const Handle& rhs) const noexcept = default;

    [[nodiscard]] static constexpr Handle null() noexcept { return {}; }
};

// ============================================================
// HandlePool<Tag> — slot manager for generation handles
//
// Tracks one generation counter per slot.  Acquiring a handle
// bumps the generation of the chosen slot and returns the new
// handle.  Releasing a handle bumps its generation again,
// making all previously issued handles to that slot stale.
// ============================================================

template <typename Tag, typename IndexType = std::uint32_t>
class HandlePool {
public:
    using HandleType = Handle<Tag, IndexType>;

    [[nodiscard]] HandleType acquire() {
        IndexType index{};
        if (!free_list_.empty()) {
            index = free_list_.back();
            free_list_.pop_back();
        } else {
            index = static_cast<IndexType>(generations_.size());
            generations_.push_back(0);
        }
        const std::uint32_t gen = ++generations_[index];
        return {index, gen};
    }

    void release(HandleType handle) noexcept {
        if (!is_valid(handle)) { return; }
        ++generations_[handle.index];  // invalidate outstanding copies
        free_list_.push_back(handle.index);
    }

    [[nodiscard]] bool is_valid(HandleType handle) const noexcept {
        return handle.is_valid()
            && handle.index < static_cast<IndexType>(generations_.size())
            && generations_[handle.index] == handle.generation;
    }

    [[nodiscard]] std::uint32_t current_generation(IndexType index) const noexcept {
        return index < static_cast<IndexType>(generations_.size()) ? generations_[index] : 0;
    }

    [[nodiscard]] std::size_t live_count() const noexcept {
        return generations_.size() - free_list_.size();
    }

    void clear() noexcept {
        generations_.clear();
        free_list_.clear();
    }

private:
    std::vector<std::uint32_t> generations_;
    std::vector<IndexType> free_list_;
};

}  // namespace mgl3d
