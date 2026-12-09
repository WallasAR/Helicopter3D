#include "platform/platform.hpp"

#include "content/asset_path.hpp"

#include <SDL.h>
#include <miniaudio.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#else
#include <glad/gl.h>
#endif

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace {
h3d::Platform* g_active_platform = nullptr;
} // namespace

extern "C" {
void h3d_unlock_audio() {
    if (g_active_platform != nullptr) {
        g_active_platform->unlock_audio();
    }
}

void h3d_on_idbfs_ready() {
    if (g_active_platform != nullptr) {
        g_active_platform->mark_idbfs_synced();
    }
}
}

namespace h3d {

struct Platform::Impl {
    SDL_Window* window = nullptr;
    SDL_GLContext gl_context = nullptr;
    ma_engine audio_engine{};
    bool audio_initialized = false;
    bool running = true;
    std::uint64_t last_counter = 0;
    double inv_freq = 0.0;
    std::string save_path;
    bool idbfs_synced_pending = false;
    FrameCallback on_frame;

#ifdef __EMSCRIPTEN__
    static void emscripten_frame_trampoline(void* userdata) {
        auto* impl = static_cast<Impl*>(userdata);
        if (impl != nullptr && impl->running) {
            impl->step_once();
        }
    }
#endif

    void step_once() {
        const std::uint64_t now = SDL_GetPerformanceCounter();
        const float dt = static_cast<float>(static_cast<double>(now - last_counter) * inv_freq);
        last_counter = now;

        InputState input{};
        SDL_Event ev;
        while (SDL_PollEvent(&ev) != 0) {
            if (ev.type == SDL_QUIT) {
                input.quit_requested = true;
                running = false;
            } else if (ev.type == SDL_KEYDOWN) {
                if (ev.key.keysym.sym == SDLK_ESCAPE && ev.key.repeat == 0) {
                    input.pause_pressed = true;
                } else if (ev.key.keysym.sym == SDLK_F3 && ev.key.repeat == 0) {
                    input.toggle_debug = true;
                } else if (ev.key.keysym.sym == SDLK_i && ev.key.repeat == 0) {
                    input.toggle_engine = true;
                } else if ((ev.key.keysym.sym == SDLK_RETURN ||
                            ev.key.keysym.sym == SDLK_KP_ENTER) &&
                           ev.key.repeat == 0) {
                    input.reset_requested = true;
                    input.menu_confirm = true;
                } else if (ev.key.keysym.sym == SDLK_SPACE && ev.key.repeat == 0) {
                    input.menu_confirm = true;
                } else if ((ev.key.keysym.sym == SDLK_UP || ev.key.keysym.sym == SDLK_w) &&
                           ev.key.repeat == 0) {
                    input.menu_up = true;
                } else if ((ev.key.keysym.sym == SDLK_DOWN || ev.key.keysym.sym == SDLK_s) &&
                           ev.key.repeat == 0) {
                    input.menu_down = true;
                } else if ((ev.key.keysym.sym == SDLK_LEFT || ev.key.keysym.sym == SDLK_a) &&
                           ev.key.repeat == 0) {
                    input.menu_left = true;
                } else if ((ev.key.keysym.sym == SDLK_RIGHT || ev.key.keysym.sym == SDLK_d) &&
                           ev.key.repeat == 0) {
                    input.menu_right = true;
                } else if (ev.key.keysym.sym == SDLK_r && ev.key.repeat == 0) {
                    input.fire_secondary = true;
                } else if (ev.key.keysym.sym == SDLK_TAB && ev.key.repeat == 0) {
                    input.next_map = true;
                } else if (ev.key.keysym.sym == SDLK_1 && ev.key.repeat == 0) {
                    input.select_map_index = 0;
                } else if (ev.key.keysym.sym == SDLK_2 && ev.key.repeat == 0) {
                    input.select_map_index = 1;
                } else if (ev.key.keysym.sym == SDLK_3 && ev.key.repeat == 0) {
                    input.select_map_index = 2;
                }
                if (g_active_platform != nullptr && !g_active_platform->is_audio_unlocked()) {
                    g_active_platform->unlock_audio();
                }
            } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
                if (ev.button.button == SDL_BUTTON_LEFT) {
                    input.mouse_clicked = true;
                }
                if (g_active_platform != nullptr && !g_active_platform->is_audio_unlocked()) {
                    g_active_platform->unlock_audio();
                }
            }
        }

        const Uint8* keys = SDL_GetKeyboardState(nullptr);
        if (keys[SDL_SCANCODE_W] != 0) {
            input.move_forward += 1.0f;
        }
        if (keys[SDL_SCANCODE_S] != 0) {
            input.move_forward -= 1.0f;
        }
        if (keys[SDL_SCANCODE_E] != 0) {
            input.move_right += 1.0f;
        }
        if (keys[SDL_SCANCODE_Q] != 0) {
            input.move_right -= 1.0f;
        }
        if (keys[SDL_SCANCODE_D] != 0) {
            input.yaw_input += 1.0f;
        }
        if (keys[SDL_SCANCODE_A] != 0) {
            input.yaw_input -= 1.0f;
        }
        if (keys[SDL_SCANCODE_SPACE] != 0) {
            input.collective += 1.0f;
        }
        if (keys[SDL_SCANCODE_LSHIFT] != 0 || keys[SDL_SCANCODE_RSHIFT] != 0) {
            input.collective -= 1.0f;
        }
        if (keys[SDL_SCANCODE_LEFT] != 0) {
            input.cam_orbit -= 1.0f;
        }
        if (keys[SDL_SCANCODE_RIGHT] != 0) {
            input.cam_orbit += 1.0f;
        }
        if (keys[SDL_SCANCODE_UP] != 0) {
            input.cam_pitch += 1.0f;
        }
        if (keys[SDL_SCANCODE_DOWN] != 0) {
            input.cam_pitch -= 1.0f;
        }
        if (keys[SDL_SCANCODE_MINUS] != 0) {
            input.cam_zoom += 1.0f;
        }
        if (keys[SDL_SCANCODE_EQUALS] != 0) {
            input.cam_zoom -= 1.0f;
        }
        if (keys[SDL_SCANCODE_M] != 0 ||
            (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0) {
            input.fire_primary = true;
        }

        int draw_w = 0;
        int draw_h = 0;
        SDL_GL_GetDrawableSize(window, &draw_w, &draw_h);

        int win_w = 1;
        int win_h = 1;
        SDL_GetWindowSize(window, &win_w, &win_h);
        int mx = 0;
        int my = 0;
        SDL_GetMouseState(&mx, &my);
        if (win_w > 0 && win_h > 0 && draw_w > 0 && draw_h > 0) {
            input.mouse_drawable_x = (mx * draw_w) / win_w;
            input.mouse_drawable_y = (my * draw_h) / win_h;
        }

        if (on_frame) {
            if (!on_frame(dt, input, draw_w, draw_h)) {
                running = false;
            }
        }

        SDL_GL_SwapWindow(window);
    }
};

Platform::~Platform() {
    shutdown();
}

Result<void> Platform::init(const char* title, int width, int height) {
    if (impl_ != nullptr) {
        return Result<void>::ok();
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        return Result<void>::err(std::string("SDL_Init failed: ") + SDL_GetError());
    }

#ifdef __EMSCRIPTEN__
    set_assets_root("/assets");
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#else
    if (char* base_path = SDL_GetBasePath()) {
        std::filesystem::path exe_assets = std::filesystem::path(base_path) / "assets";
        SDL_free(base_path);
        std::error_code ec;
        if (std::filesystem::is_directory(exe_assets, ec)) {
            set_assets_root(exe_assets.string());
        }
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    auto impl = std::make_unique<Impl>();
    const Uint32 window_flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    impl->window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width,
                                    height, window_flags);
    if (impl->window == nullptr) {
        SDL_Quit();
        return Result<void>::err(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
    }

    impl->gl_context = SDL_GL_CreateContext(impl->window);
    if (impl->gl_context == nullptr) {
        SDL_DestroyWindow(impl->window);
        SDL_Quit();
        return Result<void>::err(std::string("SDL_GL_CreateContext failed: ") + SDL_GetError());
    }

#ifndef __EMSCRIPTEN__
    if (gladLoadGL(reinterpret_cast<GLADloadfunc>(SDL_GL_GetProcAddress)) == 0) {
        SDL_GL_DeleteContext(impl->gl_context);
        SDL_DestroyWindow(impl->window);
        SDL_Quit();
        return Result<void>::err("Failed to initialize OpenGL 3.3 Core via glad");
    }
    SDL_GL_SetSwapInterval(1);
#endif

    impl->last_counter = SDL_GetPerformanceCounter();
    impl->inv_freq = 1.0 / static_cast<double>(SDL_GetPerformanceFrequency());

#ifdef __EMSCRIPTEN__
    impl->save_path = "/save/profile.json";
    emscripten_run_script(R"js(
        try { FS.mkdir('/save'); } catch (e) {}
        try {
            FS.mount(IDBFS, {}, '/save');
            FS.syncfs(true, function(err) {
                if (!err && typeof Module !== 'undefined' && Module.ccall) {
                    Module.ccall('h3d_on_idbfs_ready', null, [], []);
                }
            });
        } catch (e) { console.warn('IDBFS mount fallback:', e); }
    )js");
#else
    if (char* pref = SDL_GetPrefPath("Helicopter3D", "Remaster")) {
        impl->save_path = (std::filesystem::path(pref) / "profile.json").string();
        SDL_free(pref);
    } else {
        impl->save_path = "save/profile.json";
    }
#endif

    impl_ = impl.release();
    g_active_platform = this;

#ifndef __EMSCRIPTEN__
    // Desktop platforms do not require a browser user gesture to open the audio device.
    unlock_audio();
#endif

    return Result<void>::ok();
}

void Platform::shutdown() {
    if (impl_ == nullptr) {
        return;
    }
    if (g_active_platform == this) {
        g_active_platform = nullptr;
    }
    if (impl_->audio_initialized) {
        ma_engine_uninit(&impl_->audio_engine);
        impl_->audio_initialized = false;
    }
    if (impl_->gl_context != nullptr) {
        SDL_GL_DeleteContext(impl_->gl_context);
        impl_->gl_context = nullptr;
    }
    if (impl_->window != nullptr) {
        SDL_DestroyWindow(impl_->window);
        impl_->window = nullptr;
    }
    delete impl_;
    impl_ = nullptr;
    audio_unlocked_ = false;
    SDL_Quit();
}

void Platform::unlock_audio() {
    if (impl_ == nullptr || audio_unlocked_) {
        return;
    }
    ma_engine_config config = ma_engine_config_init();
    if (ma_engine_init(&config, &impl_->audio_engine) == MA_SUCCESS) {
        impl_->audio_initialized = true;
    }
    audio_unlocked_ = true;
}

void Platform::run(FrameCallback on_frame) {
    if (impl_ == nullptr) {
        return;
    }
    impl_->on_frame = std::move(on_frame);
    impl_->running = true;
    impl_->last_counter = SDL_GetPerformanceCounter();

#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop_arg(Impl::emscripten_frame_trampoline, impl_, 0, 1);
#else
    while (impl_->running) {
        impl_->step_once();
    }
#endif
}

void Platform::get_drawable_size(int& out_width, int& out_height) const {
    if (impl_ == nullptr || impl_->window == nullptr) {
        out_width = 0;
        out_height = 0;
        return;
    }
    SDL_GL_GetDrawableSize(impl_->window, &out_width, &out_height);
}

std::string Platform::save_file_path() const {
    return (impl_ != nullptr) ? impl_->save_path : "save/profile.json";
}

void Platform::flush_save_storage() {
#ifdef __EMSCRIPTEN__
    emscripten_run_script(R"js(
        try {
            FS.syncfs(false, function(err) {
                if (err) { console.warn('IDBFS flush warning:', err); }
            });
        } catch (e) {}
    )js");
#endif
}

bool Platform::poll_save_synced() {
    if (impl_ != nullptr && impl_->idbfs_synced_pending) {
        impl_->idbfs_synced_pending = false;
        return true;
    }
    return false;
}

void Platform::mark_idbfs_synced() {
    if (impl_ != nullptr) {
        impl_->idbfs_synced_pending = true;
    }
}

} // namespace h3d
