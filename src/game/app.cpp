#include "game/app.hpp"

#include "game/strings.hpp"

#include <algorithm>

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
    scene_angle_ = 0.0f;
    prev_scene_angle_ = 0.0f;
    cam_orbit_ = 0.45f;
    prev_cam_orbit_ = 0.45f;
    cam_height_ = 4.5f;
    prev_cam_height_ = 4.5f;
    fps_smoothed_ = 60.0f;
    show_debug_overlay_ = true;
    return Result<void>::ok();
}

void App::step_simulation(const InputState& input) {
    prev_scene_angle_ = scene_angle_;
    prev_cam_orbit_ = cam_orbit_;
    prev_cam_height_ = cam_height_;

    constexpr float kSpinRadPerSec = 0.55f;
    scene_angle_ += kSpinRadPerSec * clock_.step_dt();

    constexpr float kOrbitSpeed = 1.4f;
    constexpr float kHeightSpeed = 4.0f;
    cam_orbit_ += (input.cam_orbit + input.yaw_input) * kOrbitSpeed * clock_.step_dt();
    cam_height_ =
        std::clamp(cam_height_ + input.cam_pitch * kHeightSpeed * clock_.step_dt(), 1.5f, 14.0f);
}

bool App::tick_and_render(float dt_s, const InputState& input, int draw_w, int draw_h) {
    if (input.quit_requested || input.pause_pressed) {
        return false;
    }
    if (input.toggle_debug) {
        show_debug_overlay_ = !show_debug_overlay_;
    }

    if (dt_s > 0.0001f && dt_s < 0.5f) {
        const float inst_fps = 1.0f / dt_s;
        fps_smoothed_ = fps_smoothed_ * 0.9f + inst_fps * 0.1f;
    }

    const int steps = clock_.advance(dt_s);
    for (int i = 0; i < steps; ++i) {
        step_simulation(input);
    }

    const float alpha = clock_.alpha();
    FrameSnapshot snap{};
    snap.tick = clock_.total_ticks();
    snap.sim_time_s = clock_.sim_time_s();
    snap.scene_angle_rad = prev_scene_angle_ + (scene_angle_ - prev_scene_angle_) * alpha;
    snap.cam_orbit_rad = prev_cam_orbit_ + (cam_orbit_ - prev_cam_orbit_) * alpha;
    snap.cam_height_m = prev_cam_height_ + (cam_height_ - prev_cam_height_) * alpha;
    snap.fps = fps_smoothed_;
    snap.interpolation_alpha = alpha;
    snap.show_debug_overlay = show_debug_overlay_;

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
