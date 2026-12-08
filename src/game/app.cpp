#include "game/app.hpp"

#include "content/asset_path.hpp"
#include "content/tuning_loader.hpp"
#include "core/collision/world_collision.hpp"
#include "game/strings.hpp"

#include <algorithm>
#include <cstdio>

namespace h3d {

Result<void> App::load_map_by_index(std::size_t index) {
    if (available_maps_.empty()) {
        return Result<void>::err("No maps found under assets/maps/");
    }
    index %= available_maps_.size();
    const std::string& id = available_maps_[index];
    const std::string& root = assets_root();

    auto map_res = load_map_from_dir(root + "/maps/" + id, root);
    if (map_res.is_err()) {
        return Result<void>::err(map_res.error().message);
    }

    current_map_ = std::move(map_res.value());
    current_map_index_ = index;

    auto ren_map = renderer_.set_map(current_map_);
    if (ren_map.is_err()) {
        return ren_map;
    }

    FlightTuning tuned = base_tuning_;
    tuned.max_altitude_m = current_map_.max_altitude_m;
    heli_.set_tuning(tuned);

    const float spawn_gy =
        current_map_.terrain.height_at(current_map_.spawn_pos.x, current_map_.spawn_pos.y, true);
    heli_.reset(current_map_.spawn_pos, current_map_.spawn_yaw_deg, spawn_gy);
    chase_cam_.reset(heli_.state());
    particles_.clear();
    return Result<void>::ok();
}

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
    base_tuning_ = tuning_res.value();

    available_maps_ = discover_maps(assets_root());
    if (available_maps_.empty()) {
        platform_.shutdown();
        return Result<void>::err("No valid map folders discovered in " + assets_root() + "/maps");
    }

    // Prefer teste_01 as initial map when available
    std::size_t initial_idx = 0;
    for (std::size_t i = 0; i < available_maps_.size(); ++i) {
        if (available_maps_[i] == "teste_01") {
            initial_idx = i;
            break;
        }
    }

    auto ren_res = renderer_.init();
    if (ren_res.is_err()) {
        platform_.shutdown();
        return ren_res;
    }

    auto map_res = load_map_by_index(initial_idx);
    if (map_res.is_err()) {
        renderer_.shutdown();
        platform_.shutdown();
        return map_res;
    }

    clock_.reset();
    fps_smoothed_ = 60.0f;
    show_debug_overlay_ = true;
    return Result<void>::ok();
}

void App::step_simulation(const InputState& input) {
    const float dt = clock_.step_dt();
    const HelicopterState& st = heli_.state();
    const float ground_y = current_map_.terrain.height_at(st.pos.x, st.pos.z, true);

    heli_.step(dt, input, ground_y);

    const auto col = resolve_world_collision(
        heli_, current_map_.terrain, current_map_.prop_colliders, current_map_.soft_margin_m);
    if (col.hard_crash || heli_.state().crash_just_triggered) {
        particles_.emit_crash_burst(heli_.state().pos, rng_);
    }

    chase_cam_.step(dt, heli_.state(), input.cam_orbit, input.cam_pitch, input.cam_zoom);

    const float post_gy =
        current_map_.terrain.height_at(heli_.state().pos.x, heli_.state().pos.z, true);
    particles_.emit_rotor_dust(heli_.state().pos, heli_.state().rotor_rpm, heli_.state().agl_m,
                               post_gy, rng_);
    particles_.step(dt);
}

bool App::tick_and_render(float dt_s, const InputState& input, int draw_w, int draw_h) {
    if (input.quit_requested || input.pause_pressed) {
        return false;
    }
    if (input.toggle_debug) {
        show_debug_overlay_ = !show_debug_overlay_;
    }

    // Runtime map selection without recompiling
    if (input.next_map && !available_maps_.empty()) {
        auto res = load_map_by_index((current_map_index_ + 1) % available_maps_.size());
        if (res.is_err()) {
            std::fprintf(stderr, "Map switch error: %s\n", res.error().message.c_str());
        }
    } else if (input.select_map_index >= 0 &&
               static_cast<std::size_t>(input.select_map_index) < available_maps_.size()) {
        auto res = load_map_by_index(static_cast<std::size_t>(input.select_map_index));
        if (res.is_err()) {
            std::fprintf(stderr, "Map switch error: %s\n", res.error().message.c_str());
        }
    }

    if (dt_s > 0.0001f && dt_s < 0.5f) {
        const float inst_fps = 1.0f / dt_s;
        fps_smoothed_ = fps_smoothed_ * 0.9f + inst_fps * 0.1f;
    }

    if (input.toggle_engine) {
        pending_toggle_engine_ = true;
    }
    if (input.reset_requested) {
        pending_reset_ = true;
    }

    const int steps = clock_.advance(dt_s);
    InputState step_in = input;
    step_in.toggle_engine = pending_toggle_engine_;
    step_in.reset_requested = pending_reset_;
    for (int i = 0; i < steps; ++i) {
        pending_toggle_engine_ = false;
        pending_reset_ = false;
        if (step_in.reset_requested) {
            const float spawn_gy = current_map_.terrain.height_at(current_map_.spawn_pos.x,
                                                                  current_map_.spawn_pos.y, true);
            heli_.reset(current_map_.spawn_pos, current_map_.spawn_yaw_deg, spawn_gy);
            chase_cam_.reset(heli_.state());
            particles_.clear();
            step_in.reset_requested = false;
            continue;
        }
        step_simulation(step_in);
        step_in.toggle_engine = false;
        step_in.reset_requested = false;
    }

    const float alpha = clock_.alpha();
    FrameSnapshot snap{};
    snap.tick = clock_.total_ticks();
    snap.sim_time_s = clock_.sim_time_s();
    snap.heli = heli_.interpolated(alpha);
    snap.ground_y_under_heli =
        current_map_.terrain.height_at(snap.heli.pos.x, snap.heli.pos.z, true);
    snap.cam_pos = chase_cam_.position(alpha);
    snap.cam_target = chase_cam_.look_target(alpha);
    snap.particles = &particles_;
    snap.map = &current_map_;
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
