#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>

namespace singularity {

class FrameClock {
public:
    using Clock = std::chrono::steady_clock;

    explicit FrameClock(std::optional<double> fixedStep = {}) : fixedStep_(fixedStep) {}

    // Frame 1 is t = 0 in both modes. A fixed step never accumulates wall-clock drift.
    double advance(Clock::time_point now = Clock::now()) {
        if (fixedStep_) {
            elapsed_ = static_cast<double>(frame_) * *fixedStep_;
        } else if (previous_) {
            const auto seconds = std::chrono::duration<double>(now - *previous_).count();
            elapsed_ += std::clamp(seconds, 0.0, 0.1);
        }
        previous_ = now;
        ++frame_;
        return elapsed_;
    }

    void pause() { previous_.reset(); }
    std::uint64_t frame() const { return frame_; }

private:
    std::optional<double> fixedStep_;
    std::optional<Clock::time_point> previous_;
    double elapsed_ = 0.0;
    std::uint64_t frame_ = 0;
};

} // namespace singularity
