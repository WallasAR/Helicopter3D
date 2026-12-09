#include "game/app.hpp"

#include "content/asset_path.hpp"
#include "content/enemy_loader.hpp"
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

    auto spawns_res = build_enemy_spawns(map_res.value().enemies);
    if (spawns_res.is_err()) {
        return Result<void>::err(spawns_res.error().message);
    }

    current_map_ = std::move(map_res.value());
    current_spawns_ = std::move(spawns_res.value());
    current_map_index_ = index;

    current_helipads_.clear();
    current_helipads_.reserve(current_map_.helipads.size());
    for (const auto& hp : current_map_.helipads) {
        current_helipads_.push_back({hp.pos, hp.radius_m, hp.refuel, hp.rearm, hp.repair});
    }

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
    combat_.reset(current_spawns_, current_map_.terrain);
    helipads_.reset(current_helipads_);
    last_aim_dir_ = heli_.forward_xz();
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

    auto enemies_res = load_enemy_specs(asset_path("data/enemies.json"));
    if (enemies_res.is_err()) {
        platform_.shutdown();
        return Result<void>::err(enemies_res.error().message);
    }
    enemy_specs_ = enemies_res.value();
    combat_.set_enemy_specs(enemy_specs_);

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
        chase_cam_.add_shake(0.85f);
    } else if (col.hit_prop) {
        chase_cam_.add_shake(0.25f);
    }

    last_aim_dir_ =
        combat_.compute_crosshair_aim_dir(heli_.state(), chase_cam_.position(1.0f),
                                          chase_cam_.look_target(1.0f), current_map_.terrain);

    CombatInput combat_in{};
    combat_in.fire_primary = input.fire_primary;
    combat_in.fire_secondary = input.fire_secondary;
    combat_in.aim_dir = last_aim_dir_;

    const auto combat_ev =
        combat_.step(dt, combat_in, heli_.mutable_state(), current_map_.terrain, particles_, rng_);
    if (combat_ev.camera_shake > 0.0f) {
        chase_cam_.add_shake(combat_ev.camera_shake);
    }

    helipads_.step(dt, heli_.mutable_state(), heli_.tuning(), combat_);
    if (heli_.state().fuel_empty_triggered && heli_.state().engine == EngineState::Falling) {
        chase_cam_.add_shake(0.35f);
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
    if (input.fire_secondary) {
        pending_fire_secondary_ = true;
    }

    const int steps = clock_.advance(dt_s);
    InputState step_in = input;
    step_in.toggle_engine = pending_toggle_engine_;
    step_in.reset_requested = pending_reset_;
    step_in.fire_secondary = pending_fire_secondary_;
    for (int i = 0; i < steps; ++i) {
        pending_toggle_engine_ = false;
        pending_reset_ = false;
        pending_fire_secondary_ = false;
        if (step_in.reset_requested) {
            const float spawn_gy = current_map_.terrain.height_at(current_map_.spawn_pos.x,
                                                                  current_map_.spawn_pos.y, true);
            heli_.reset(current_map_.spawn_pos, current_map_.spawn_yaw_deg, spawn_gy);
            chase_cam_.reset(heli_.state());
            particles_.clear();
            combat_.reset(current_spawns_, current_map_.terrain);
            helipads_.reset(current_helipads_);
            last_aim_dir_ = heli_.forward_xz();
            step_in.reset_requested = false;
            continue;
        }
        step_simulation(step_in);
        step_in.toggle_engine = false;
        step_in.reset_requested = false;
        step_in.fire_secondary = false;
    }

    const float alpha = clock_.alpha();
    FrameSnapshot snap{};
    snap.tick = clock_.total_ticks();
    snap.sim_time_s = clock_.sim_time_s();
    snap.heli = heli_.interpolated(alpha);
    snap.ground_y_under_heli =
        current_map_.terrain.height_at(snap.heli.pos.x, snap.heli.pos.z, true);
    snap.fuel_capacity = heli_.tuning().fuel_capacity;
    snap.cam_pos = chase_cam_.position(alpha);
    snap.cam_target = chase_cam_.look_target(alpha);
    snap.particles = &particles_;
    snap.combat = &combat_;
    snap.helipads = &helipads_;
    snap.map = &current_map_;
    snap.aim_dir = last_aim_dir_;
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
