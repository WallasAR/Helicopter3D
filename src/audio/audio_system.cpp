#include "audio/audio_system.hpp"

#include "content/asset_path.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace h3d {

namespace {

constexpr ma_uint32 kChiptuneRate = 44100;

float midi_to_hz(int midi) {
    return 440.0f * std::pow(2.0f, static_cast<float>(midi - 69) / 12.0f);
}

ma_result chiptune_on_read(ma_data_source* pDataSource, void* pFramesOut, ma_uint64 frameCount,
                           ma_uint64* pFramesRead) {
    auto* src = reinterpret_cast<AudioSystem::ChiptuneDataSource*>(pDataSource);
    auto* out = static_cast<float*>(pFramesOut);

    // E-minor retro action 32-step chiptune pattern at 120 BPM (0.125s per step)
    static constexpr std::array<int, 32> kLeadNotes = {
        76, 0, 79, 0, 83, 0,  79, 76, 74, 0,  76, 0, 79, 0,  74, 0,
        72, 0, 76, 0, 79, 83, 81, 79, 76, 74, 72, 0, 71, 74, 76, 0,
    };
    static constexpr std::array<int, 32> kBassNotes = {
        40, 40, 52, 40, 43, 43, 55, 43, 45, 45, 57, 45, 47, 47, 59, 47,
        48, 48, 60, 48, 45, 45, 57, 45, 43, 43, 55, 43, 47, 47, 59, 47,
    };

    constexpr std::uint64_t kFramesPerStep = kChiptuneRate / 8; // 0.125 s
    constexpr std::uint64_t kLoopSteps = 32;

    for (ma_uint64 i = 0; i < frameCount; ++i) {
        const std::uint64_t sample_idx = src->sample_cursor++;
        const std::uint64_t step_idx = (sample_idx / kFramesPerStep) % kLoopSteps;
        const float step_t =
            static_cast<float>(sample_idx % kFramesPerStep) / static_cast<float>(kFramesPerStep);
        const float t_sec = static_cast<float>(sample_idx) / static_cast<float>(kChiptuneRate);

        float mix = 0.0f;

        // 1. Lead square wave (25% duty) with quick decay envelope
        const int lead_midi = kLeadNotes[static_cast<std::size_t>(step_idx)];
        if (lead_midi > 0) {
            const float f = midi_to_hz(lead_midi);
            const float phase = std::fmod(t_sec * f, 1.0f);
            const float sq = (phase < 0.25f) ? 1.0f : -1.0f;
            const float env = std::max(0.0f, 1.0f - step_t * 0.65f);
            mix += sq * env * 0.14f;
        }

        // 2. Driving triangle/pulse bass
        const int bass_midi = kBassNotes[static_cast<std::size_t>(step_idx)];
        if (bass_midi > 0) {
            const float f = midi_to_hz(bass_midi);
            const float phase = std::fmod(t_sec * f, 1.0f);
            const float tri = 4.0f * std::abs(phase - 0.5f) - 1.0f;
            const float env = std::max(0.2f, 1.0f - step_t * 0.45f);
            mix += tri * env * 0.18f;
        }

        // 3. Crisp 16th-note percussion tick on odd steps
        if ((step_idx % 2) == 1 && step_t < 0.18f) {
            src->noise_state = src->noise_state * 1664525U + 1013904223U;
            const float n = (static_cast<float>(src->noise_state >> 16) / 32768.0f) - 1.0f;
            mix += n * (1.0f - step_t / 0.18f) * 0.08f;
        }

        out[i * 2 + 0] = mix;
        out[i * 2 + 1] = mix;
    }

    if (pFramesRead != nullptr) {
        *pFramesRead = frameCount;
    }
    return MA_SUCCESS;
}

ma_result chiptune_on_seek(ma_data_source* pDataSource, ma_uint64 frameIndex) {
    auto* src = reinterpret_cast<AudioSystem::ChiptuneDataSource*>(pDataSource);
    src->sample_cursor = frameIndex;
    return MA_SUCCESS;
}

ma_result chiptune_on_get_data_format(ma_data_source* pDataSource, ma_format* pFormat,
                                      ma_uint32* pChannels, ma_uint32* pSampleRate,
                                      ma_channel* pChannelMap, size_t channelMapCap) {
    (void)pDataSource;
    (void)pChannelMap;
    (void)channelMapCap;
    if (pFormat != nullptr) {
        *pFormat = ma_format_f32;
    }
    if (pChannels != nullptr) {
        *pChannels = 2;
    }
    if (pSampleRate != nullptr) {
        *pSampleRate = kChiptuneRate;
    }
    return MA_SUCCESS;
}

ma_result chiptune_on_get_cursor(ma_data_source* pDataSource, ma_uint64* pCursor) {
    auto* src = reinterpret_cast<AudioSystem::ChiptuneDataSource*>(pDataSource);
    if (pCursor != nullptr) {
        *pCursor = src->sample_cursor;
    }
    return MA_SUCCESS;
}

const ma_data_source_vtable kChiptuneVtable = {
    chiptune_on_read,
    chiptune_on_seek,
    chiptune_on_get_data_format,
    chiptune_on_get_cursor,
    nullptr, // onGetLength
    nullptr, // onSetLooping
    0,       // flags
};

} // namespace

AudioSystem::~AudioSystem() {
    shutdown();
}

Result<void> AudioSystem::init(ma_engine* engine, const std::string& sfx_json_path,
                               const std::string& assets_dir) {
    shutdown();
    if (engine == nullptr) {
        return Result<void>::err("audio: null ma_engine");
    }

    auto text_res = read_text_file(sfx_json_path);
    if (text_res.is_err()) {
        return Result<void>::err(text_res.error().message);
    }
    const nlohmann::json root = nlohmann::json::parse(text_res.value(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return Result<void>::err("audio: invalid JSON in " + sfx_json_path);
    }

    engine_ = engine;
    if (ma_sound_group_init(engine_, 0, nullptr, &sfx_group_) != MA_SUCCESS ||
        ma_sound_group_init(engine_, 0, nullptr, &music_group_) != MA_SUCCESS) {
        shutdown();
        return Result<void>::err("audio: failed to init miniaudio sound groups");
    }
    groups_created_ = true;

    if (root.contains("groups") && root["groups"].is_object()) {
        for (auto it = root["groups"].begin(); it != root["groups"].end(); ++it) {
            if (!it.value().is_array()) {
                continue;
            }
            std::vector<std::string> items;
            for (const auto& name : it.value()) {
                if (name.is_string()) {
                    items.push_back(name.get<std::string>());
                }
            }
            if (!items.empty()) {
                groups_[it.key()] = std::move(items);
            }
        }
    }

    if (root.contains("sounds") && root["sounds"].is_object()) {
        const nlohmann::json& snds = root["sounds"];
        for (auto it = snds.begin(); it != snds.end(); ++it) {
            if (!it.value().is_object()) {
                continue;
            }
            const nlohmann::json& obj = it.value();
            const std::string rel_file = obj.value("file", "");
            if (rel_file.empty()) {
                continue;
            }

            SoundEntry& entry = sounds_[it.key()];
            entry.is_loop = obj.value("loop", false);
            entry.base_volume = obj.value("volume", 1.0f);
            if (obj.contains("pitch_range") && obj["pitch_range"].is_array() &&
                obj["pitch_range"].size() == 2) {
                entry.pitch_min = obj["pitch_range"][0].get<float>();
                entry.pitch_max = obj["pitch_range"][1].get<float>();
            }

            const std::string full_path = assets_dir + "/" + rel_file;
            const ma_uint32 flags = MA_SOUND_FLAG_DECODE;
            if (ma_sound_init_from_file(engine_, full_path.c_str(), flags, &sfx_group_, nullptr,
                                        &entry.sound) == MA_SUCCESS) {
                entry.loaded = true;
                ma_sound_set_volume(&entry.sound, entry.base_volume);
                ma_sound_set_looping(&entry.sound, entry.is_loop ? MA_TRUE : MA_FALSE);
            }
        }
    }

    // Initialize procedural chiptune music loop
    chiptune_ = ChiptuneDataSource{};
    ma_data_source_config ds_cfg = ma_data_source_config_init();
    ds_cfg.vtable = &kChiptuneVtable;
    if (ma_data_source_init(&ds_cfg, &chiptune_.base) == MA_SUCCESS) {
        if (ma_sound_init_from_data_source(engine_, &chiptune_.base, 0, &music_group_,
                                           &music_sound_) == MA_SUCCESS) {
            music_loaded_ = true;
            ma_sound_set_looping(&music_sound_, MA_TRUE);
            ma_sound_set_volume(&music_sound_, 0.65f);
            ma_sound_start(&music_sound_);
        }
    }

    prev_engine_ = EngineState::Off;
    prev_mg_ammo_ = 120;
    prev_missiles_ = 6;
    initialized_ = true;
    return Result<void>::ok();
}

void AudioSystem::shutdown() {
    if (music_loaded_) {
        ma_sound_uninit(&music_sound_);
        ma_data_source_uninit(&chiptune_.base);
        music_loaded_ = false;
    }
    for (auto& kv : sounds_) {
        if (kv.second.loaded) {
            ma_sound_uninit(&kv.second.sound);
            kv.second.loaded = false;
        }
    }
    sounds_.clear();
    groups_.clear();

    if (groups_created_) {
        ma_sound_group_uninit(&sfx_group_);
        ma_sound_group_uninit(&music_group_);
        groups_created_ = false;
    }
    engine_ = nullptr;
    initialized_ = false;
}

void AudioSystem::set_volumes(float sfx_volume, float music_volume) {
    if (!initialized_) {
        return;
    }
    ma_sound_group_set_volume(&sfx_group_, std::clamp(sfx_volume, 0.0f, 1.0f));
    ma_sound_group_set_volume(&music_group_, std::clamp(music_volume, 0.0f, 1.0f));
}

void AudioSystem::set_paused_mix(bool paused_or_menu) {
    if (!initialized_ || !music_loaded_) {
        return;
    }
    ma_sound_set_volume(&music_sound_, paused_or_menu ? 0.50f : 0.85f);
}

void AudioSystem::play_sfx(const std::string& id, float pitch) {
    if (!initialized_) {
        return;
    }
    auto it = sounds_.find(id);
    if (it == sounds_.end() || !it->second.loaded) {
        return;
    }
    SoundEntry& e = it->second;
    ma_sound_seek_to_pcm_frame(&e.sound, 0);
    ma_sound_set_volume(&e.sound, e.base_volume);
    ma_sound_set_pitch(&e.sound, std::clamp(pitch, 0.5f, 2.0f));
    ma_sound_start(&e.sound);
}

void AudioSystem::play_group(const std::string& group_name, Prng& rng) {
    if (!initialized_) {
        return;
    }
    auto it = groups_.find(group_name);
    if (it == groups_.end() || it->second.empty()) {
        play_sfx(group_name, 1.0f);
        return;
    }
    const auto& list = it->second;
    const std::size_t idx = static_cast<std::size_t>(rng.next_u32()) % list.size();
    const std::string& chosen = list[idx];
    auto sit = sounds_.find(chosen);
    if (sit == sounds_.end()) {
        return;
    }
    const float pitch = rng.range_float(sit->second.pitch_min, sit->second.pitch_max);
    play_sfx(chosen, pitch);
}

void AudioSystem::set_loop_active(const char* id, bool active, float vol_scale, float pitch) {
    auto it = sounds_.find(id);
    if (it == sounds_.end() || !it->second.loaded) {
        return;
    }
    SoundEntry& e = it->second;
    if (active) {
        ma_sound_set_volume(&e.sound, e.base_volume * std::clamp(vol_scale, 0.0f, 1.0f));
        ma_sound_set_pitch(&e.sound, std::clamp(pitch, 0.5f, 2.0f));
        if (!e.playing) {
            ma_sound_start(&e.sound);
            e.playing = true;
        }
    } else if (e.playing) {
        ma_sound_stop(&e.sound);
        e.playing = false;
    }
}

void AudioSystem::stop_gameplay_loops() {
    if (!initialized_) {
        return;
    }
    set_loop_active("turbine_loop", false);
    set_loop_active("rotor_chop_loop", false);
    set_loop_active("wind_loop", false);
    set_loop_active("lock_tone_loop", false);
    set_loop_active("missile_flight_loop", false);
    set_loop_active("warning_siren", false);
}

void AudioSystem::update_gameplay(const HelicopterState& heli, const CombatSim& combat,
                                  const CombatStepEvents& combat_ev,
                                  const HelipadStepEvents& pad_ev, const MissionSystem& mission,
                                  bool is_playing, Prng& rng) {
    if (!initialized_) {
        return;
    }

    if (!is_playing) {
        stop_gameplay_loops();
        prev_engine_ = heli.engine;
        prev_mg_ammo_ = combat.mg_ammo();
        prev_missiles_ = combat.missiles_ammo();
        return;
    }

    const float horiz_spd = std::hypot(heli.vel.x, heli.vel.z);
    const float spd_ratio = std::clamp(horiz_spd / 14.0f, 0.0f, 1.0f);

    // Continuous engine, rotor, wind, lock, missile, and danger loops
    const bool rotor_active = (heli.rotor_rpm > 0.04f && heli.engine != EngineState::Crashed);
    set_loop_active("turbine_loop", rotor_active, 0.45f + 0.55f * heli.rotor_rpm,
                    0.70f + 0.55f * heli.rotor_rpm + 0.15f * spd_ratio);
    set_loop_active("rotor_chop_loop", rotor_active, 0.40f + 0.60f * heli.rotor_rpm,
                    0.65f + 0.55f * heli.rotor_rpm + 0.18f * spd_ratio);
    set_loop_active("wind_loop", true, 0.25f + 0.75f * spd_ratio, 1.0f);
    set_loop_active("lock_tone_loop", combat.lock_ready(), 1.0f, 1.0f);

    bool any_missile_flying = false;
    for (const auto& pr : combat.projectiles()) {
        if (pr.active && pr.kind == ProjectileKind::Missile) {
            any_missile_flying = true;
            break;
        }
    }
    set_loop_active("missile_flight_loop", any_missile_flying, 1.0f, 1.0f);

    const bool danger = (combat.player_hp() > 0.0f && combat.player_hp() <= 25.0f) ||
                        (heli.fuel <= 0.0f && heli.agl_m > 1.0f);
    set_loop_active("warning_siren", danger && heli.engine != EngineState::Crashed, 1.0f, 1.0f);

    // Edge-triggered one-shot SFX
    if (prev_engine_ == EngineState::Off && heli.engine == EngineState::Spooling) {
        play_sfx("engine_start");
    } else if ((prev_engine_ == EngineState::On || prev_engine_ == EngineState::Spooling) &&
               heli.engine == EngineState::Off) {
        play_sfx("engine_stop");
    }

    if (combat.mg_ammo() < prev_mg_ammo_) {
        play_group("mg_shot", rng);
    }
    if (combat.missiles_ammo() < prev_missiles_) {
        play_sfx("missile_launch");
    }

    if (combat_ev.hit_marker_triggered) {
        play_group("hit_metal", rng);
    }
    if (combat_ev.enemies_killed_now > 0) {
        play_sfx("explosion_large");
    }
    if (combat_ev.damage_flash_triggered > 0.1f) {
        play_sfx("player_hit");
    }
    if (heli.crash_just_triggered || combat_ev.player_killed_now) {
        play_sfx("crash");
    }
    if (heli.touchdown_just_occurred) {
        play_sfx(pad_ev.perfect_landing_now ? "perfect_landing" : "touchdown");
    }
    if (pad_ev.service_completed_now) {
        play_sfx("ammo_reload");
    }
    if (mission.outcome() == MissionOutcome::Victory && prev_engine_ != EngineState::Crashed) {
        // Triggered cleanly once when outcome changes in App if needed
    }

    prev_engine_ = heli.engine;
    prev_mg_ammo_ = combat.mg_ammo();
    prev_missiles_ = combat.missiles_ammo();
}

} // namespace h3d
