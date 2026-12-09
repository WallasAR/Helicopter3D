#pragma once

#include "core/combat/combat.hpp"
#include "core/flight/helicopter.hpp"
#include "core/mission/mission.hpp"
#include "core/result.hpp"
#include "core/rng/prng.hpp"
#include "core/world/helipad.hpp"

#include <miniaudio.h>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace h3d {

/// Manages miniaudio SFX playback, dynamic helicopter/alert loops, and synthesized chiptune music.
class AudioSystem {
  public:
    struct ChiptuneDataSource {
        ma_data_source_base base{};
        std::uint64_t sample_cursor = 0;
        std::uint32_t noise_state = 0x12345678U;
    };

    AudioSystem() = default;
    ~AudioSystem();

    AudioSystem(const AudioSystem&) = delete;
    AudioSystem& operator=(const AudioSystem&) = delete;

    Result<void> init(ma_engine* engine, const std::string& sfx_json_path,
                      const std::string& assets_dir);
    void shutdown();

    bool is_initialized() const {
        return initialized_;
    }

    void set_volumes(float sfx_volume, float music_volume);
    void set_paused_mix(bool paused_or_menu);

    void play_sfx(const std::string& id, float pitch = 1.0f);
    void play_group(const std::string& group_name, Prng& rng);

    void update_gameplay(const HelicopterState& heli, const CombatSim& combat,
                         const CombatStepEvents& combat_ev, const HelipadStepEvents& pad_ev,
                         const MissionSystem& mission, bool is_playing, Prng& rng);
    void stop_gameplay_loops();

  private:
    struct SoundEntry {
        ma_sound sound{};
        bool loaded = false;
        bool is_loop = false;
        bool playing = false;
        float base_volume = 1.0f;
        float pitch_min = 1.0f;
        float pitch_max = 1.0f;
    };

    std::unordered_map<std::string, SoundEntry> sounds_;
    std::unordered_map<std::string, std::vector<std::string>> groups_;

    ChiptuneDataSource chiptune_{};
    ma_sound music_sound_{};
    bool music_loaded_ = false;

    void set_loop_active(const char* id, bool active, float vol_scale = 1.0f, float pitch = 1.0f);

    ma_engine* engine_ = nullptr;
    ma_sound_group sfx_group_{};
    ma_sound_group music_group_{};
    bool groups_created_ = false;

    EngineState prev_engine_ = EngineState::Off;
    int prev_mg_ammo_ = 120;
    int prev_missiles_ = 6;
    bool initialized_ = false;
};

} // namespace h3d
