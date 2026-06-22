#pragma once

#include <string_view>

#include <mgl3d/export.hpp>

namespace mgl3d::detail {

// Called when an assertion fires; writes a diagnostic log record
// and triggers a debug breakpoint where supported.
MGL3D_API void assertion_failed(
    std::string_view expression,
    std::string_view message,
    std::string_view file,
    int line
) noexcept;

}  // namespace mgl3d::detail

// ============================================================
// MGL3D_ASSERT(condition, message)
//   Active in debug builds (NDEBUG not defined).
//   Logs the failing expression, message, file, and line;
//   then calls std::abort().
//
// MGL3D_ASSERT_FINITE(value)
//   Asserts that every float component of a math value is
//   finite (not NaN, not Inf).  Uses mgl3d::is_finite().
// ============================================================

#if !defined(NDEBUG)
#define MGL3D_ASSERT(condition, message)                             \
    do {                                                             \
        if (!(condition)) {                                          \
            ::mgl3d::detail::assertion_failed(                       \
                #condition, (message), __FILE__, __LINE__           \
            );                                                       \
        }                                                            \
    } while (false)
#else
#define MGL3D_ASSERT(condition, message) \
    do { (void)sizeof((condition)); } while (false)
#endif

#if !defined(NDEBUG)
#define MGL3D_ASSERT_FINITE(value)                                   \
    do {                                                             \
        if (!::mgl3d::is_finite(value)) {                            \
            ::mgl3d::detail::assertion_failed(                       \
                "is_finite(" #value ")", "non-finite math value",   \
                __FILE__, __LINE__                                   \
            );                                                       \
        }                                                            \
    } while (false)
#else
#define MGL3D_ASSERT_FINITE(value) do { (void)sizeof(value); } while (false)
#endif
