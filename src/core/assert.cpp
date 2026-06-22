#include <mgl3d/assert.hpp>

#include <cstdlib>
#include <string>

#include "core/log_internal.hpp"

namespace mgl3d::detail {

void assertion_failed(
    const std::string_view expression,
    const std::string_view message,
    const std::string_view file,
    const int line
) noexcept {
    const std::string text = std::string("Assertion failed: (")
        + std::string(expression) + "): "
        + std::string(message)
        + " [" + std::string(file) + ":" + std::to_string(line) + "]";

    default_logger().write({LogLevel::fatal, "assert", text});

#if defined(_MSC_VER)
    __debugbreak();
#elif defined(__has_builtin) && __has_builtin(__builtin_debugtrap)
    __builtin_debugtrap();
#endif

    std::abort();
}

}  // namespace mgl3d::detail
