#pragma once

#include <mgl3d/file.hpp>
#include <mgl3d/log.hpp>

namespace mgl3d::detail {

// Initializes the FileService for the current platform.
void file_service_init(FileService& svc, Logger& logger);
void file_service_shutdown(FileService& svc) noexcept;

}  // namespace mgl3d::detail
