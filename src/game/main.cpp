#include "game/app.hpp"

#include <SDL.h>
#include <cstdio>
#include <memory>

int main(int /*argc*/, char* /*argv*/[]) {
    auto app = std::make_unique<h3d::App>();
    auto init_res = app->init();
    if (init_res.is_err()) {
        std::fprintf(stderr, "Initialization error: %s\n", init_res.error().message.c_str());
        return 1;
    }

    const int code = app->run();
    app->shutdown();
    return code;
}
