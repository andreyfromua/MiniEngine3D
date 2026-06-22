#include "core/log_internal.hpp"

#include <iostream>
#include <mutex>

namespace mgl3d::detail {
namespace {

class StderrLogger final : public Logger {
public:
    void write(const LogRecord& record) override {
        const std::scoped_lock lock(mutex_);
        std::cerr << "[MGL3D][" << log_level_name(record.level) << "][" << record.category << "] "
                  << record.message << '\n';
    }

private:
    std::mutex mutex_{};
};

}  // namespace

Logger& default_logger() noexcept {
    static StderrLogger logger;
    return logger;
}

std::string_view log_level_name(const LogLevel level) noexcept {
    switch (level) {
        case LogLevel::trace:
            return "trace";
        case LogLevel::debug:
            return "debug";
        case LogLevel::info:
            return "info";
        case LogLevel::warning:
            return "warning";
        case LogLevel::error:
            return "error";
        case LogLevel::fatal:
            return "fatal";
    }
    return "unknown";
}

}  // namespace mgl3d::detail

