#include "game/app.hpp"

#include "content/asset_path.hpp"
#include "content/enemy_loader.hpp"
#include "content/profile_storage.hpp"
#include "content/tuning_loader.hpp"
#include "core/collision/world_collision.hpp"
#include "core/math/viewport.hpp"
#include "game/strings.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace h3d {

void App::ensure_audio_initialized() {
    if (!audio_.is_initialized() && platform_.audio_engine() != nullptr) {
        auto res =
            audio_.init(platform_.audio_engine(), asset_path("audio/sfx/sfx.json"), assets_root());
        if (res.is_err()) {
            std::fprintf(stderr, "Audio init warning: %s\n", res.error().message.c_str());
            return;
        }
        apply_user_settings();
        audio_.set_paused_mix(ui_.screen != GameScreen::Playing);
    }
}

void App::apply_user_settings() {
    audio_.set_volumes(profile_.settings.sfx_volume, profile_.settings.music_volume);
    platform_.set_render_scale_cap(profile_.settings.render_scale);
    platform_.set_touch_mode(profile_.settings.touch_mode);
}

void App::adjust_setting(int row, int dir) {
    if (row == 0) {
        profile_.settings.sfx_volume =
            std::clamp(profile_.settings.sfx_volume + static_cast<float>(dir) * 0.1f, 0.0f, 1.0f);
    } else if (row == 1) {
        profile_.settings.music_volume =
            std::clamp(profile_.settings.music_volume + static_cast<float>(dir) * 0.1f, 0.0f, 1.0f);
    } else if (row == 2) {
        profile_.settings.render_scale = (profile_.settings.render_scale + dir + 5) % 5;
    } else if (row == 3) {
        profile_.settings.touch_mode = (profile_.settings.touch_mode + dir + 3) % 3;
    }
    apply_user_settings();
    save_profile_now();
    audio_.play_sfx("ui_move");
}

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

    std::vector<MissionObjectiveInput> objs;
    std::vector<MissionCheckpointInput> cps;
    auto miss_res = build_mission_inputs(map_res.value(), objs, cps);
    if (miss_res.is_err()) {
        return Result<void>::err(miss_res.error().message);
    }

    current_map_ = std::move(map_res.value());
    current_spawns_ = std::move(spawns_res.value());
    current_objectives_ = std::move(objs);
    current_checkpoints_ = std::move(cps);
    current_map_index_ = index;
    ui_.selected_map_index = static_cast<int>(index);

    current_helipads_.clear();
    current_helipads_.reserve(current_map_.helipads.size());
    for (const auto& hp : current_map_.helipads) {
        current_helipads_.push_back({hp.pos, hp.radius_m, hp.refuel, hp.rearm, hp.repair});
    }

    auto ren_map = renderer_.set_map(current_map_);
    if (ren_map.is_err()) {
        return ren_map;
    }

    start_active_mission();
    return Result<void>::ok();
}

void App::start_active_mission() {
    FlightTuning tuned_flight = base_tuning_;
    tuned_flight.max_altitude_m = current_map_.max_altitude_m;
    WeaponTuning tuned_weapons = base_weapons_;
    profile_.apply_skin_loadout(tuned_flight, tuned_weapons);
    profile_.apply_upgrades(tuned_flight, tuned_weapons);

    heli_.set_tuning(tuned_flight);
    combat_.set_weapon_tuning(tuned_weapons);
    (void)renderer_.set_heli_skin(PlayerProfile::skin_id(profile_.selected_skin));

    const float spawn_gy =
        current_map_.terrain.height_at(current_map_.spawn_pos.x, current_map_.spawn_pos.y, true);
    heli_.reset(current_map_.spawn_pos, current_map_.spawn_yaw_deg, spawn_gy);
    chase_cam_.reset(heli_.state());
    particles_.clear();
    survivor_.reset();
    td_.reset(current_map_.spawn_pos, current_map_.terrain);
    if (ui_.mode == GameMode::Survivor || ui_.mode == GameMode::TowerDefense) {
        combat_.reset({}, current_map_.terrain);
        helipads_.reset(current_helipads_);
        mission_.clear();
    } else {
        combat_.reset(current_spawns_, current_map_.terrain);
        helipads_.reset(current_helipads_);
        mission_.reset(
            current_objectives_, current_checkpoints_, current_map_.survivors, current_helipads_,
            current_map_.terrain,
            {current_map_.medals.bronze, current_map_.medals.silver, current_map_.medals.gold},
            static_cast<float>(current_map_.time_limit_s));
    }

    last_aim_dir_ = heli_.forward_xz();
    result_delay_s_ = 0.0f;
    result_recorded_ = false;
    pending_toggle_engine_ = false;
    pending_reset_ = false;
    pending_fire_secondary_ = false;
    pending_activate_boost_ = false;
    pending_deploy_flares_ = false;
    pending_build_turret_ = false;
    audio_.stop_gameplay_loops();
}

void App::save_profile_now() {
    const auto res = save_profile_file(platform_.save_file_path(), profile_);
    if (res.is_err()) {
        std::fprintf(stderr, "Save error: %s\n", res.error().message.c_str());
        return;
    }
    platform_.flush_save_storage();
}

void App::finish_mission_to_result() {
    if (!result_recorded_) {
        if (ui_.mode == GameMode::Survivor) {
            const int earned = std::max(50, combat_.score() / 10 + survivor_.kills() * 5);
            profile_.credits += earned;
            profile_.lifetime_score += combat_.score();
            ui_.last_credits_earned = earned;
            ui_.unlocked_skin_index = -1;
            ui_.survivor_wave = survivor_.wave();
            ui_.survivor_kills = survivor_.kills();
            ui_.survivor_level = survivor_.level();
            ui_.survivor_elapsed_s = survivor_.elapsed_s();
            result_recorded_ = true;
            save_profile_now();

            audio_.stop_gameplay_loops();
            audio_.set_paused_mix(true);
            audio_.play_sfx("mission_failed");
        } else if (ui_.mode == GameMode::TowerDefense) {
            const bool won = (td_.outcome() == MissionOutcome::Victory);
            const int earned = won ? std::max(150, combat_.score() / 4 + td_.kills() * 8)
                                   : std::max(40, combat_.score() / 10 + td_.kills() * 4);
            profile_.credits += earned;
            profile_.lifetime_score += combat_.score();
            ui_.last_credits_earned = earned;
            ui_.unlocked_skin_index = -1;
            ui_.td_wave = td_.wave();
            ui_.td_kills = td_.kills();
            ui_.td_base_hp = td_.base_hp();
            ui_.td_victory = won;
            result_recorded_ = true;
            save_profile_now();

            audio_.stop_gameplay_loops();
            audio_.set_paused_mix(true);
            audio_.play_sfx(won ? "mission_complete" : "mission_failed");
        } else {
            const MedalRank medal = (mission_.outcome() == MissionOutcome::Victory)
                                        ? mission_.medal()
                                        : MedalRank::None;
            const auto reward = profile_.record_mission_result(
                current_map_.id, mission_.outcome(), mission_.total_score(), medal,
                mission_.elapsed_s(), mission_.survivors_rescued());
            ui_.last_credits_earned = reward.credits_earned;
            ui_.unlocked_skin_index = reward.new_skin_unlocked ? reward.unlocked_skin_index : -1;
            result_recorded_ = true;
            save_profile_now();

            audio_.stop_gameplay_loops();
            audio_.set_paused_mix(true);
            audio_.play_sfx(mission_.outcome() == MissionOutcome::Victory ? "mission_complete"
                                                                          : "mission_failed");
        }
    }
    ui_.result_cursor = 0;
    ui_.screen = GameScreen::Result;
}

void App::update_ui_mouse(const InputState& input, int draw_w, int draw_h) {
    const ViewportRect vp = compute_integer_viewport(
        draw_w, draw_h, kInternalWidth, kInternalHeight, profile_.settings.render_scale);
    if (vp.width > 0 && vp.height > 0) {
        const float lx =
            static_cast<float>(input.mouse_drawable_x - vp.x) / static_cast<float>(vp.width);
        const float ly =
            static_cast<float>(input.mouse_drawable_y - vp.y) / static_cast<float>(vp.height);
        ui_.ui_mouse_x = lx * static_cast<float>(kInternalWidth);
        ui_.ui_mouse_y = ly * static_cast<float>(kInternalHeight);
        ui_.ui_mouse_active = (lx >= 0.0f && lx <= 1.0f && ly >= 0.0f && ly <= 1.0f);
    } else {
        ui_.ui_mouse_active = false;
    }
}

void App::cycle_unlocked_skin(int delta) {
    for (int step = 1; step <= PlayerProfile::kSkinCount; ++step) {
        const int idx = (profile_.selected_skin + delta * step + PlayerProfile::kSkinCount * 4) %
                        PlayerProfile::kSkinCount;
        if (profile_.select_skin(idx)) {
            (void)renderer_.set_heli_skin(PlayerProfile::skin_id(profile_.selected_skin));
            save_profile_now();
            audio_.play_sfx("ui_move");
            return;
        }
    }
}

bool App::handle_ui_input(const InputState& input, int draw_w, int draw_h) {
    update_ui_mouse(input, draw_w, draw_h);

    if (ui_.screen == GameScreen::Menu) {
        if (input.pause_pressed) {
#ifndef __EMSCRIPTEN__
            return false;
#endif
        }
        if (input.menu_up) {
            ui_.menu_cursor = (ui_.menu_cursor + 5) % 6;
            audio_.play_sfx("ui_move");
        } else if (input.menu_down) {
            ui_.menu_cursor = (ui_.menu_cursor + 1) % 6;
            audio_.play_sfx("ui_move");
        }

        int activate = input.menu_confirm ? ui_.menu_cursor : -1;
        if (input.mouse_clicked && ui_.ui_mouse_active) {
            for (int i = 0; i < 6; ++i) {
                if (MenuRenderer::main_menu_button(i).contains(ui_.ui_mouse_x, ui_.ui_mouse_y)) {
                    ui_.menu_cursor = i;
                    activate = i;
                    break;
                }
            }
        }
        if (activate == 0 || activate == 3) {
            ui_.mode = GameMode::Mission;
            audio_.play_sfx("ui_confirm");
            ui_.screen = GameScreen::MapSelect;
        } else if (activate == 1) {
            ui_.mode = GameMode::Survivor;
            audio_.play_sfx("ui_confirm");
            ui_.screen = GameScreen::MapSelect;
        } else if (activate == 2) {
            ui_.mode = GameMode::TowerDefense;
            audio_.play_sfx("ui_confirm");
            ui_.screen = GameScreen::MapSelect;
        } else if (activate == 4) {
            audio_.play_sfx("ui_confirm");
            ui_.settings_return_screen = GameScreen::Menu;
            ui_.settings_cursor = 0;
            ui_.screen = GameScreen::Settings;
        } else if (activate == 5) {
#ifndef __EMSCRIPTEN__
            return false;
#endif
        }
    } else if (ui_.screen == GameScreen::MapSelect) {
        if (input.pause_pressed) {
            audio_.play_sfx("ui_back");
            ui_.screen = GameScreen::Menu;
            return true;
        }

        const int map_count = static_cast<int>(available_maps_.size());
        if (input.next_map && map_count > 0) {
            (void)load_map_by_index((current_map_index_ + 1) % available_maps_.size());
            audio_.play_sfx("ui_move");
        } else if (input.select_map_index >= 0 && input.select_map_index < map_count) {
            (void)load_map_by_index(static_cast<std::size_t>(input.select_map_index));
            audio_.play_sfx("ui_move");
        }

        if (input.menu_up) {
            ui_.workshop_cursor = (ui_.workshop_cursor + 4) % 5;
            audio_.play_sfx("ui_move");
        } else if (input.menu_down) {
            ui_.workshop_cursor = (ui_.workshop_cursor + 1) % 5;
            audio_.play_sfx("ui_move");
        } else if (input.menu_left) {
            cycle_unlocked_skin(-1);
        } else if (input.menu_right) {
            cycle_unlocked_skin(1);
        }

        if (input.mouse_clicked && ui_.ui_mouse_active) {
            for (int i = 0; i < std::min(3, map_count); ++i) {
                if (MenuRenderer::map_card_rect(i).contains(ui_.ui_mouse_x, ui_.ui_mouse_y)) {
                    (void)load_map_by_index(static_cast<std::size_t>(i));
                    audio_.play_sfx("ui_move");
                }
            }
            for (int i = 0; i < 4; ++i) {
                if (MenuRenderer::upgrade_row_rect(i).contains(ui_.ui_mouse_x, ui_.ui_mouse_y)) {
                    ui_.workshop_cursor = i;
                    if (profile_.buy_upgrade(static_cast<UpgradeKind>(i))) {
                        save_profile_now();
                        audio_.play_sfx("ui_confirm");
                    } else {
                        audio_.play_sfx("ui_error");
                    }
                }
            }
            if (MenuRenderer::skin_prev_rect().contains(ui_.ui_mouse_x, ui_.ui_mouse_y)) {
                cycle_unlocked_skin(-1);
            } else if (MenuRenderer::skin_next_rect().contains(ui_.ui_mouse_x, ui_.ui_mouse_y)) {
                cycle_unlocked_skin(1);
            } else if (MenuRenderer::footer_back_rect().contains(ui_.ui_mouse_x, ui_.ui_mouse_y)) {
                audio_.play_sfx("ui_back");
                ui_.screen = GameScreen::Menu;
                return true;
            } else if (MenuRenderer::footer_go_rect().contains(ui_.ui_mouse_x, ui_.ui_mouse_y)) {
                audio_.play_sfx("ui_confirm");
                ui_.screen = GameScreen::Briefing;
                return true;
            }
        }

        if (input.menu_confirm) {
            audio_.play_sfx("ui_confirm");
            ui_.screen = GameScreen::Briefing;
        }
    } else if (ui_.screen == GameScreen::Briefing) {
        if (input.pause_pressed) {
            audio_.play_sfx("ui_back");
            ui_.screen = GameScreen::MapSelect;
            return true;
        }
        bool launch = input.menu_confirm;
        if (input.mouse_clicked && ui_.ui_mouse_active) {
            if (MenuRenderer::briefing_back_rect().contains(ui_.ui_mouse_x, ui_.ui_mouse_y)) {
                audio_.play_sfx("ui_back");
                ui_.screen = GameScreen::MapSelect;
                return true;
            }
            if (MenuRenderer::briefing_go_rect().contains(ui_.ui_mouse_x, ui_.ui_mouse_y)) {
                launch = true;
            }
        }
        if (launch) {
            audio_.play_sfx("ui_start");
            start_active_mission();
            audio_.set_paused_mix(false);
            ui_.screen = GameScreen::Playing;
            if (!platform_.should_show_touch_controls()) {
                platform_.set_mouse_look(true);
            }
        }
    } else if (ui_.screen == GameScreen::Paused) {
        if (input.pause_pressed) {
            audio_.play_sfx("ui_confirm");
            audio_.set_paused_mix(false);
            ui_.screen = GameScreen::Playing;
            return true;
        }
        if (input.menu_up) {
            ui_.pause_cursor = (ui_.pause_cursor + 3) % 4;
            audio_.play_sfx("ui_move");
        } else if (input.menu_down) {
            ui_.pause_cursor = (ui_.pause_cursor + 1) % 4;
            audio_.play_sfx("ui_move");
        }

        int activate = input.menu_confirm ? ui_.pause_cursor : -1;
        if (input.mouse_clicked && ui_.ui_mouse_active) {
            for (int i = 0; i < 4; ++i) {
                if (MenuRenderer::pause_button_rect(i).contains(ui_.ui_mouse_x, ui_.ui_mouse_y)) {
                    ui_.pause_cursor = i;
                    activate = i;
                    break;
                }
            }
        }

        if (activate == 0) {
            audio_.play_sfx("ui_confirm");
            audio_.set_paused_mix(false);
            ui_.screen = GameScreen::Playing;
        } else if (activate == 1) {
            audio_.play_sfx("ui_confirm");
            ui_.settings_return_screen = GameScreen::Paused;
            ui_.settings_cursor = 0;
            ui_.screen = GameScreen::Settings;
        } else if (activate == 2) {
            audio_.play_sfx("ui_start");
            start_active_mission();
            audio_.set_paused_mix(false);
            ui_.screen = GameScreen::Playing;
        } else if (activate == 3) {
            audio_.play_sfx("ui_back");
            ui_.screen = GameScreen::MapSelect;
        }
    } else if (ui_.screen == GameScreen::Settings) {
        if (input.pause_pressed) {
            audio_.play_sfx("ui_back");
            ui_.screen = ui_.settings_return_screen;
            return true;
        }
        if (input.menu_up) {
            ui_.settings_cursor = (ui_.settings_cursor + 4) % 5;
            audio_.play_sfx("ui_move");
        } else if (input.menu_down) {
            ui_.settings_cursor = (ui_.settings_cursor + 1) % 5;
            audio_.play_sfx("ui_move");
        } else if (input.menu_left && ui_.settings_cursor < 4) {
            adjust_setting(ui_.settings_cursor, -1);
        } else if (input.menu_right && ui_.settings_cursor < 4) {
            adjust_setting(ui_.settings_cursor, 1);
        }

        if (input.mouse_clicked && ui_.ui_mouse_active) {
            for (int i = 0; i < 4; ++i) {
                const UiRect r = MenuRenderer::settings_row_rect(i);
                if (r.contains(ui_.ui_mouse_x, ui_.ui_mouse_y)) {
                    ui_.settings_cursor = i;
                    const int dir = (ui_.ui_mouse_x < r.x + r.w * 0.5f) ? -1 : 1;
                    adjust_setting(i, dir);
                }
            }
            if (MenuRenderer::settings_back_rect().contains(ui_.ui_mouse_x, ui_.ui_mouse_y)) {
                audio_.play_sfx("ui_back");
                ui_.screen = ui_.settings_return_screen;
                return true;
            }
        }

        if (input.menu_confirm) {
            if (ui_.settings_cursor < 4) {
                adjust_setting(ui_.settings_cursor, 1);
            } else {
                audio_.play_sfx("ui_back");
                ui_.screen = ui_.settings_return_screen;
            }
        }
    } else if (ui_.screen == GameScreen::Result) {
        if (input.pause_pressed) {
            audio_.play_sfx("ui_back");
            ui_.screen = GameScreen::MapSelect;
            return true;
        }
        if (input.menu_left) {
            ui_.result_cursor = (ui_.result_cursor + 2) % 3;
            audio_.play_sfx("ui_move");
        } else if (input.menu_right) {
            ui_.result_cursor = (ui_.result_cursor + 1) % 3;
            audio_.play_sfx("ui_move");
        }
        int activate = input.menu_confirm ? ui_.result_cursor : -1;
        if (input.mouse_clicked && ui_.ui_mouse_active) {
            for (int i = 0; i < 3; ++i) {
                if (MenuRenderer::result_button_rect(i).contains(ui_.ui_mouse_x, ui_.ui_mouse_y)) {
                    ui_.result_cursor = i;
                    activate = i;
                    break;
                }
            }
        }
        if (activate == 0) {
            audio_.play_sfx("ui_start");
            start_active_mission();
            audio_.set_paused_mix(false);
            ui_.screen = GameScreen::Playing;
        } else if (activate == 1) {
            audio_.play_sfx("ui_confirm");
            ui_.screen = GameScreen::MapSelect;
        } else if (activate == 2) {
            audio_.play_sfx("ui_back");
            ui_.screen = GameScreen::Menu;
        }
    }
    return true;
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

    auto prof_res = load_profile_file(platform_.save_file_path());
    if (prof_res.is_ok()) {
        profile_ = prof_res.value();
    } else {
        std::fprintf(stderr, "Profile load warning: %s\n", prof_res.error().message.c_str());
    }
    apply_user_settings();

    available_maps_ = discover_maps(assets_root());
    if (available_maps_.empty()) {
        platform_.shutdown();
        return Result<void>::err("No valid map folders discovered in " + assets_root() + "/maps");
    }

    std::sort(available_maps_.begin(), available_maps_.end(),
              [](const std::string& a, const std::string& b) {
                  if (a == "teste_01") {
                      return true;
                  }
                  if (b == "teste_01") {
                      return false;
                  }
                  return a < b;
              });

    const std::string& root = assets_root();
    map_catalog_.clear();
    for (const auto& id : available_maps_) {
        MapCatalogEntry entry{id, id, 1200, 2500, 4000};
        auto mr = load_map_from_dir(root + "/maps/" + id, root);
        if (mr.is_ok()) {
            entry.name = mr.value().name;
            entry.bronze = mr.value().medals.bronze;
            entry.silver = mr.value().medals.silver;
            entry.gold = mr.value().medals.gold;
        }
        map_catalog_.push_back(std::move(entry));
    }

    auto ren_res = renderer_.init();
    if (ren_res.is_err()) {
        platform_.shutdown();
        return ren_res;
    }
    renderer_.set_map_catalog(map_catalog_);

    ui_.screen = GameScreen::Menu;
    ui_.map_count = static_cast<int>(available_maps_.size());

    auto map_res = load_map_by_index(0);
    if (map_res.is_err()) {
        renderer_.shutdown();
        platform_.shutdown();
        return map_res;
    }

    ensure_audio_initialized();

    clock_.reset();
    fps_smoothed_ = 60.0f;
    show_debug_overlay_ = true;
    return Result<void>::ok();
}

void App::step_simulation(const InputState& input) {
    const float dt = clock_.step_dt();

    if (ui_.screen == GameScreen::Paused || ui_.screen == GameScreen::Settings) {
        return;
    }

    if (ui_.screen == GameScreen::Playing && ui_.mode == GameMode::Survivor &&
        survivor_.has_pending_draft()) {
        return;
    }

    if (ui_.screen != GameScreen::Playing) {
        chase_cam_.step(dt, heli_.state(), 0.22f, 0.0f, 0.0f);
        particles_.step(dt);
        return;
    }

    const HelicopterState& st = heli_.state();
    const float ground_y = current_map_.terrain.height_at(st.pos.x, st.pos.z, true);

    // Helicopter smoothly aligns yaw to FPS mouse crosshair unless pilot steers manually with A/D.
    InputState heli_in = input;
    if (heli_.state().engine == EngineState::On || heli_.state().engine == EngineState::Spooling) {
        if (std::abs(input.yaw_input) > 0.05f) {
            chase_cam_.apply_mouse_delta(input.yaw_input * heli_.tuning().yaw_rate_deg_s * dt, 0.0f,
                                         0.0f);
        } else {
            float diff = std::fmod(chase_cam_.aim_yaw_deg() - heli_.state().yaw_deg, 360.0f);
            if (diff > 180.0f) {
                diff -= 360.0f;
            } else if (diff < -180.0f) {
                diff += 360.0f;
            }
            heli_in.yaw_input = std::clamp(diff / 18.0f, -1.0f, 1.0f);
        }
    }

    heli_.step(dt, heli_in, ground_y);

    if (heli_.state().boost_just_activated) {
        audio_.play_sfx("checkpoint");
        chase_cam_.add_shake(0.18f);
    }
    if (heli_.state().boost_remaining_s > 0.0f) {
        const glm::vec3 tail_pos = heli_.state().pos - heli_.forward_xz() * 1.4f;
        particles_.emit_boost_trail(tail_pos, -heli_.forward_xz() * 16.0f, rng_);
    }
    if (heli_.state().flare_just_deployed) {
        audio_.play_sfx("explosion_small");
        particles_.emit_flare_burst(heli_.state().flare_decoy_pos, -heli_.forward_xz() * 5.0f,
                                    rng_);
        if (heli_.tuning().flare_heal_hp > 0.0f) {
            combat_.set_resources(combat_.player_hp() + heli_.tuning().flare_heal_hp,
                                  combat_.mg_ammo(), combat_.missiles_ammo());
        }
    }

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

    const auto pad_ev = helipads_.step(dt, heli_.mutable_state(), heli_.tuning(), combat_);
    if (heli_.state().fuel_empty_triggered && heli_.state().engine == EngineState::Falling) {
        chase_cam_.add_shake(0.35f);
    }

    if (ui_.mode == GameMode::Survivor) {
        const auto surv_ev = survivor_.step(dt, heli_, combat_, combat_ev, current_map_.terrain,
                                            current_map_.soft_margin_m, rng_);
        if (surv_ev.wave_advanced_now) {
            audio_.play_sfx("objective_complete");
        }
        if (surv_ev.level_up_triggered_now) {
            audio_.play_sfx("checkpoint");
        }
        audio_.update_gameplay(heli_.state(), combat_, combat_ev, pad_ev, mission_, true, rng_);

        if (combat_.player_hp() <= 0.0f || heli_.state().engine == EngineState::Crashed) {
            result_delay_s_ += dt;
            if (result_delay_s_ >= 1.5f) {
                finish_mission_to_result();
            }
        }
    } else if (ui_.mode == GameMode::TowerDefense) {
        if (input.build_turret) {
            if (td_.try_deploy_or_upgrade({heli_.state().pos.x, heli_.state().pos.z})) {
                audio_.play_sfx("ui_confirm");
            } else {
                audio_.play_sfx("ui_error");
            }
        }
        const auto td_ev = td_.step(dt, heli_, combat_, combat_ev, current_map_.terrain,
                                    current_map_.soft_margin_m, particles_, rng_);
        if (td_ev.wave_advanced_now) {
            audio_.play_sfx("objective_complete");
        }
        if (td_ev.turret_fired_now) {
            audio_.play_sfx("mg_shot");
        }
        audio_.update_gameplay(heli_.state(), combat_, combat_ev, pad_ev, mission_, true, rng_);

        if (td_.outcome() != MissionOutcome::Active) {
            result_delay_s_ += dt;
            if (result_delay_s_ >= 1.5f) {
                finish_mission_to_result();
            }
        }
    } else {
        const auto mission_ev = mission_.step(dt, heli_.state(), combat_, combat_ev, pad_ev);
        if (mission_ev.checkpoint_passed_now) {
            audio_.play_sfx("checkpoint");
        }
        if (mission_ev.survivor_rescued_now) {
            audio_.play_sfx("rescue_pickup");
        }
        if (mission_ev.objective_completed_now) {
            audio_.play_sfx("objective_complete");
        }

        audio_.update_gameplay(heli_.state(), combat_, combat_ev, pad_ev, mission_, true, rng_);

        if (mission_.outcome() != MissionOutcome::Active) {
            result_delay_s_ += dt;
            if (result_delay_s_ >= 1.5f) {
                finish_mission_to_result();
            }
        }
    }

    chase_cam_.step(dt, heli_.state(), input.cam_orbit, input.cam_pitch, input.cam_zoom);

    const float post_gy =
        current_map_.terrain.height_at(heli_.state().pos.x, heli_.state().pos.z, true);
    particles_.emit_rotor_dust(heli_.state().pos, heli_.state().rotor_rpm, heli_.state().agl_m,
                               post_gy, rng_);
    particles_.step(dt);
}

bool App::tick_and_render(float dt_s, const InputState& input, int draw_w, int draw_h) {
    if (input.quit_requested) {
        return false;
    }

    ensure_audio_initialized();

    if (platform_.poll_save_synced()) {
        auto synced = load_profile_file(platform_.save_file_path());
        if (synced.is_ok()) {
            profile_ = synced.value();
            apply_user_settings();
            (void)renderer_.set_heli_skin(PlayerProfile::skin_id(profile_.selected_skin));
        }
    }

    if (input.toggle_debug) {
        show_debug_overlay_ = !show_debug_overlay_;
    }

    if (dt_s > 0.0001f && dt_s < 0.5f) {
        const float inst_fps = 1.0f / dt_s;
        fps_smoothed_ = fps_smoothed_ * 0.9f + inst_fps * 0.1f;
    }

    if (ui_.screen != GameScreen::Playing) {
        if (platform_.is_mouse_look()) {
            platform_.set_mouse_look(false);
        }
        if (!handle_ui_input(input, draw_w, draw_h)) {
            return false;
        }
    } else {
        if (input.pause_pressed) {
            if (platform_.is_mouse_look()) {
                platform_.set_mouse_look(false);
            }
            ui_.pause_cursor = 0;
            ui_.screen = GameScreen::Paused;
            audio_.stop_gameplay_loops();
            audio_.set_paused_mix(true);
            audio_.play_sfx("ui_back");
        } else {
            if (ui_.mode == GameMode::Survivor && survivor_.has_pending_draft()) {
                if (platform_.is_mouse_look()) {
                    platform_.set_mouse_look(false);
                }
                update_ui_mouse(input, draw_w, draw_h);
                int picked = (input.select_map_index >= 0 && input.select_map_index < 3)
                                 ? input.select_map_index
                                 : -1;
                if (picked < 0 && input.mouse_clicked && ui_.ui_mouse_active) {
                    for (int c = 0; c < 3; ++c) {
                        if (MenuRenderer::survivor_draft_card_rect(c).contains(ui_.ui_mouse_x,
                                                                               ui_.ui_mouse_y)) {
                            picked = c;
                            break;
                        }
                    }
                }
                if (picked >= 0) {
                    survivor_.apply_draft_choice(picked, heli_, combat_);
                    audio_.play_sfx("ui_confirm");
                    if (!platform_.should_show_touch_controls()) {
                        platform_.set_mouse_look(true);
                    }
                }
            } else {
                if (input.toggle_mouse_look) {
                    platform_.set_mouse_look(!platform_.is_mouse_look());
                } else if (input.mouse_clicked && !platform_.is_mouse_look() &&
                           !platform_.should_show_touch_controls()) {
                    platform_.set_mouse_look(true);
                }
                if (!platform_.should_show_touch_controls() &&
                    (input.mouse_cam_orbit_deg != 0.0f || input.mouse_cam_pitch_m != 0.0f ||
                     input.mouse_cam_zoom_m != 0.0f)) {
                    chase_cam_.apply_mouse_delta(input.mouse_cam_orbit_deg, input.mouse_cam_pitch_m,
                                                 input.mouse_cam_zoom_m);
                }
                if (ui_.mode == GameMode::Mission) {
                    if (input.next_map && !available_maps_.empty()) {
                        auto res =
                            load_map_by_index((current_map_index_ + 1) % available_maps_.size());
                        if (res.is_err()) {
                            std::fprintf(stderr, "Map switch error: %s\n",
                                         res.error().message.c_str());
                        }
                    } else if (input.select_map_index >= 0 &&
                               static_cast<std::size_t>(input.select_map_index) <
                                   available_maps_.size()) {
                        auto res =
                            load_map_by_index(static_cast<std::size_t>(input.select_map_index));
                        if (res.is_err()) {
                            std::fprintf(stderr, "Map switch error: %s\n",
                                         res.error().message.c_str());
                        }
                    }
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
                if (input.activate_boost) {
                    pending_activate_boost_ = true;
                }
                if (input.deploy_flares) {
                    pending_deploy_flares_ = true;
                }
                if (input.build_turret) {
                    pending_build_turret_ = true;
                }
            }
        }
    }

    const int steps = clock_.advance(dt_s);
    InputState step_in = input;
    step_in.toggle_engine = pending_toggle_engine_;
    step_in.reset_requested = pending_reset_;
    step_in.fire_secondary = pending_fire_secondary_;
    step_in.activate_boost = pending_activate_boost_;
    step_in.deploy_flares = pending_deploy_flares_;
    step_in.build_turret = pending_build_turret_;
    for (int i = 0; i < steps; ++i) {
        pending_toggle_engine_ = false;
        pending_reset_ = false;
        pending_fire_secondary_ = false;
        pending_activate_boost_ = false;
        pending_deploy_flares_ = false;
        pending_build_turret_ = false;
        if (ui_.screen == GameScreen::Playing && step_in.reset_requested) {
            start_active_mission();
            step_in.reset_requested = false;
            continue;
        }
        step_simulation(step_in);
        step_in.toggle_engine = false;
        step_in.reset_requested = false;
        step_in.fire_secondary = false;
        step_in.activate_boost = false;
        step_in.deploy_flares = false;
        step_in.build_turret = false;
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
    snap.mission =
        (ui_.screen == GameScreen::Playing && ui_.mode != GameMode::Mission) ? nullptr : &mission_;
    snap.survivor = (ui_.mode == GameMode::Survivor) ? &survivor_ : nullptr;
    snap.tower_defense = (ui_.mode == GameMode::TowerDefense) ? &td_ : nullptr;
    snap.profile = &profile_;
    snap.map = &current_map_;
    snap.ui = ui_;
    snap.aim_dir = last_aim_dir_;
    snap.fps = fps_smoothed_;
    snap.interpolation_alpha = alpha;
    snap.max_render_scale = profile_.settings.render_scale;
    snap.show_debug_overlay = show_debug_overlay_;
    snap.show_touch_controls =
        (ui_.screen == GameScreen::Playing) && platform_.should_show_touch_controls();

    const TouchVisualState tvis = platform_.touch_controls().visual_state(snap.show_touch_controls);
    snap.touch_left_knob = tvis.left_knob;
    snap.touch_right_knob = tvis.right_knob;
    snap.touch_fire_pressed = tvis.btn_fire.pressed;
    snap.touch_missile_pressed = tvis.btn_missile.pressed;
    snap.touch_engine_pressed = tvis.btn_engine.pressed;
    snap.touch_pause_pressed = tvis.btn_pause.pressed;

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
    audio_.shutdown();
    renderer_.shutdown();
    platform_.shutdown();
}

} // namespace h3d
