#pragma once

#include <mgl3d/storage.hpp>
#include <mgl3d/log.hpp>

namespace mgl3d::detail {

// Returns the platform-appropriate user-data directory for the application.
std::string platform_user_data_dir(std::string_view app_name);

}  // namespace mgl3d::detail
