#pragma once

#include "core/flight/chase_camera.hpp"
#include "core/flight/helicopter.hpp"
#include "core/math/types.hpp"
#include "core/result.hpp"
#include "core/rng/prng.hpp"
#include "core/sim/clock.hpp"
#include "core/sim/particles.hpp"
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
    Prng rng_{1337ULL};
    HelicopterSim heli_;
    ChaseCamera chase_cam_;
    ParticlePool particles_;

    float fps_smoothed_ = 60.0f;
    bool show_debug_overlay_ = true;
};

} // namespace h3d
