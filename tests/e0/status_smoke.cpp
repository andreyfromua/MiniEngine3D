#include <mgl3d/engine.hpp>
#include <mgl3d/status.hpp>

namespace {

class NoOpApplication final : public mgl3d::Application {
public:
    mgl3d::Status on_initialize(mgl3d::EngineServices&) override {
        return mgl3d::Status::success();
    }
    void on_fixed_update(const mgl3d::FixedUpdateContext&) override {}
    void on_frame(const mgl3d::FrameContext&) override {}
    void on_shutdown() noexcept override {}
};

}  // namespace

int main() {
    const mgl3d::Status success = mgl3d::Status::success();
    if (!success || success.code() != mgl3d::StatusCode::ok || !success.message().empty()) {
        return 1;
    }

    const mgl3d::Status failure = mgl3d::Status::failure(
        mgl3d::StatusCode::invalid_argument,
        "expected"
    );
    if (failure || failure.code() != mgl3d::StatusCode::invalid_argument) {
        return 2;
    }

    NoOpApplication application;
    mgl3d::Engine engine;
    mgl3d::EngineConfig invalid_config;
    invalid_config.display_width = 0;
    const mgl3d::Status invalid = engine.initialize(application, invalid_config);
    if (invalid || invalid.code() != mgl3d::StatusCode::invalid_argument) {
        return 3;
    }
    return engine.state() == mgl3d::EngineState::Uninitialized ? 0 : 4;
}

