#pragma once

#include <string_view>

namespace mgl3d {

enum class LogLevel {
    trace,
    debug,
    info,
    warning,
    error,
    fatal,
};

struct LogRecord final {
    LogLevel level{LogLevel::info};
    std::string_view category{};
    std::string_view message{};
};

class Logger {
public:
    virtual ~Logger() = default;
    virtual void write(const LogRecord& record) = 0;
};

}  // namespace mgl3d

