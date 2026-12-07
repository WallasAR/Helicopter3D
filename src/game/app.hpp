#pragma once

#include "core/math/types.hpp"
#include "core/result.hpp"
#include "core/sim/clock.hpp"
#include "platform/platform.hpp"
#include "render/renderer.hpp"

namespace h3d {

/// Top-level application coordinator connecting Platform, Core simulation, and Renderer.
class App {
  public:
    Result<void> init();
    int run();
    void shutdown();

  private:
    bool tick_and_render(float dt_s, const InputState& input, int draw_w, int draw_h);
    void step_simulation(const InputState& input);

    Platform platform_;
    Renderer renderer_;
    FixedStepClock clock_;
    float triangle_angle_ = 0.0f;
    float prev_triangle_angle_ = 0.0f;
};

} // namespace h3d
