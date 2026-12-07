#pragma once

#include "core/math/types.hpp"
#include "core/result.hpp"

#include <functional>

namespace h3d {

/// Platform abstraction owning the SDL2 window, GL context, main loop, and audio unlock state.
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

    /// Enters the main loop (blocking on native, rAF callback on Emscripten).
    void run(FrameCallback on_frame);

    void get_drawable_size(int& out_width, int& out_height) const;

  private:
    struct Impl;
    Impl* impl_ = nullptr;
    bool audio_unlocked_ = false;
};

} // namespace h3d
