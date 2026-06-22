#pragma once

#include <mgl3d/log.hpp>

namespace mgl3d::detail {

[[nodiscard]] Logger& default_logger() noexcept;
[[nodiscard]] std::string_view log_level_name(LogLevel level) noexcept;

}  // namespace mgl3d::detail

