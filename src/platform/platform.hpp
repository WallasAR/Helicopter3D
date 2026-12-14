#pragma once

#include "core/input/touch_controls.hpp"
#include "core/math/types.hpp"
#include "core/result.hpp"

#include <functional>
#include <string>

struct ma_engine;

namespace h3d {

/// Platform abstraction owning the SDL2 window, GL context, main loop, audio, and save storage.
class Platform {
  public:
    using FrameCallback = std::function<bool(float dt_s, const InputState& input, int w, int h)>;

    Platform() = default;
    ~Platform();

    Platform(const Platform&) = delete;
    Platform& operator=(const Platform&) = delete;

    Result<void> init(const char* title, int width, int height);
    void shutdown();

    /// Unlocks/initializes audio output (must be triggered after a user gesture on Web).
    void unlock_audio();
    bool is_audio_unlocked() const {
        return audio_unlocked_;
    }

    /// Persistent profile path (`SDL_GetPrefPath` on native, `/save/profile.json` IDBFS on Web).
    std::string save_file_path() const;
    void flush_save_storage();
    bool poll_save_synced();
    void mark_idbfs_synced();

    void set_render_scale_cap(int max_scale);
    void set_touch_mode(int touch_mode);
    void set_mouse_look(bool enabled);
    bool is_mouse_look() const;
    const TouchControls& touch_controls() const;
    bool should_show_touch_controls() const;
    ma_engine* audio_engine() const;

    /// Enters the main loop (blocking on native, rAF callback on Emscripten).
    void run(FrameCallback on_frame);

    void get_drawable_size(int& out_width, int& out_height) const;

  private:
    struct Impl;
    Impl* impl_ = nullptr;
    bool audio_unlocked_ = false;
};

} // namespace h3d
