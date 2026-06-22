#pragma once

#include <string>
#include <utility>

namespace mgl3d {

enum class StatusCode {
    ok = 0,
    invalid_argument,
    invalid_state,
    platform_initialization_failed,
    graphics_initialization_failed,
    shader_compilation_failed,
    application_initialization_failed,
    runtime_failure,
};

class Status final {
public:
    Status() = default;

    [[nodiscard]] static Status success() { return {}; }

    [[nodiscard]] static Status failure(StatusCode code, std::string message) {
        return Status(code, std::move(message));
    }

    [[nodiscard]] bool is_ok() const noexcept { return code_ == StatusCode::ok; }
    [[nodiscard]] explicit operator bool() const noexcept { return is_ok(); }
    [[nodiscard]] StatusCode code() const noexcept { return code_; }
    [[nodiscard]] const std::string& message() const noexcept { return message_; }

private:
    Status(StatusCode code, std::string message)
        : code_(code), message_(std::move(message)) {}

    StatusCode code_{StatusCode::ok};
    std::string message_{};
};

}  // namespace mgl3d

