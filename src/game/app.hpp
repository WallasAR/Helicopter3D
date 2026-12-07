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

    float scene_angle_ = 0.0f;
    float prev_scene_angle_ = 0.0f;
    float cam_orbit_ = 0.45f;
    float prev_cam_orbit_ = 0.45f;
    float cam_height_ = 4.5f;
    float prev_cam_height_ = 4.5f;
    float fps_smoothed_ = 60.0f;
    bool show_debug_overlay_ = true;
};

} // namespace h3d
