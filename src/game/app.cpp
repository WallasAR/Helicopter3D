#include "game/app.hpp"

#include "game/strings.hpp"

#include <cmath>
#include <cstdio>

namespace h3d {

Result<void> App::init() {
    auto plat_res = platform_.init(strings::kWindowTitle, 960, 540);
    if (plat_res.is_err()) {
        return plat_res;
    }

    auto ren_res = renderer_.init();
    if (ren_res.is_err()) {
        platform_.shutdown();
        return ren_res;
    }

    clock_.reset();
    triangle_angle_ = 0.0f;
    prev_triangle_angle_ = 0.0f;
    return Result<void>::ok();
}

void App::step_simulation(const InputState& input) {
    prev_triangle_angle_ = triangle_angle_;
    constexpr float kBaseSpinRadPerSec = 0.65f;
    const float speed_bias = input.yaw_input * 1.5f;
    triangle_angle_ += (kBaseSpinRadPerSec + speed_bias) * clock_.step_dt();
}

bool App::tick_and_render(float dt_s, const InputState& input, int draw_w, int draw_h) {
    if (input.quit_requested || input.pause_pressed) {
        return false;
    }

    const int steps = clock_.advance(dt_s);
    for (int i = 0; i < steps; ++i) {
        step_simulation(input);
    }

    const float alpha = clock_.alpha();
    const float interp_angle =
        prev_triangle_angle_ + (triangle_angle_ - prev_triangle_angle_) * alpha;

    FrameSnapshot snap{};
    snap.tick = clock_.total_ticks();
    snap.sim_time_s = clock_.sim_time_s();
    snap.triangle_angle_rad = interp_angle;
    snap.interpolation_alpha = alpha;

    renderer_.render(snap, draw_w, draw_h);
    return true;
}

int App::run() {
    platform_.run([this](float dt_s, const InputState& input, int draw_w, int draw_h) {
        return tick_and_render(dt_s, input, draw_w, draw_h);
    });
    return 0;
}

void App::shutdown() {
    renderer_.shutdown();
    platform_.shutdown();
}

} // namespace h3d
