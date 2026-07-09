#pragma once

class FpsCounter {
public:
    void reset() noexcept {
        last_elapsed_ = 0.0;
        accum_time_ = 0.0;
        accum_frames_ = 0;
        fps_ = 0.0f;
    }

    void update(double elapsed_seconds) noexcept {
        const double dt = elapsed_seconds - last_elapsed_;
        last_elapsed_ = elapsed_seconds;
        if (dt <= 0.0) { return; }

        accum_time_ += dt;
        ++accum_frames_;
        if (accum_time_ >= 0.5) {
            fps_ = static_cast<float>(accum_frames_ / accum_time_);
            accum_time_ = 0.0;
            accum_frames_ = 0;
        }
    }

    [[nodiscard]] float fps() const noexcept { return fps_; }

private:
    double last_elapsed_{0.0};
    double accum_time_{0.0};
    int    accum_frames_{0};
    float  fps_{0.0f};
};
