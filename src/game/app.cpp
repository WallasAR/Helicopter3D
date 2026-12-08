#include "game/app.hpp"

#include "content/asset_path.hpp"
#include "content/tuning_loader.hpp"
#include "game/strings.hpp"

namespace h3d {

Result<void> App::init() {
    auto plat_res = platform_.init(strings::kWindowTitle, 960, 540);
    if (plat_res.is_err()) {
        return plat_res;
    }

    auto tuning_res = load_flight_tuning(asset_path("data/tuning.json"));
    if (tuning_res.is_err()) {
        platform_.shutdown();
        return Result<void>::err(tuning_res.error().message);
    }

    auto ren_res = renderer_.init();
    if (ren_res.is_err()) {
        platform_.shutdown();
        return ren_res;
    }

    clock_.reset();
    particles_.clear();
    heli_.set_tuning(tuning_res.value());
    heli_.reset({0.0f, 0.0f}, 0.0f, 0.0f);
    chase_cam_.reset(heli_.state());

    fps_smoothed_ = 60.0f;
    show_debug_overlay_ = true;
    return Result<void>::ok();
}

void App::step_simulation(const InputState& input) {
    const float dt = clock_.step_dt();
    heli_.step(dt, input, 0.0f);
    chase_cam_.step(dt, heli_.state(), input.cam_orbit, input.cam_pitch, input.cam_zoom);

    if (heli_.state().crash_just_triggered) {
        particles_.emit_crash_burst(heli_.state().pos, rng_);
    }
    particles_.emit_rotor_dust(heli_.state().pos, heli_.state().rotor_rpm, heli_.state().agl_m,
                               0.0f, rng_);
    particles_.step(dt);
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
    InputState step_in = input;
    for (int i = 0; i < steps; ++i) {
        step_simulation(step_in);
        // Edge-triggered actions apply on the first fixed step only.
        step_in.toggle_engine = false;
        step_in.reset_requested = false;
    }

    const float alpha = clock_.alpha();
    FrameSnapshot snap{};
    snap.tick = clock_.total_ticks();
    snap.sim_time_s = clock_.sim_time_s();
    snap.heli = heli_.interpolated(alpha);
    snap.cam_pos = chase_cam_.position(alpha);
    snap.cam_target = chase_cam_.look_target(alpha);
    snap.particles = &particles_;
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
