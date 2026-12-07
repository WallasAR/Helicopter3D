#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include "content/asset_path.hpp"
#include "core/math/types.hpp"
#include "core/result.hpp"
#include "core/rng/prng.hpp"
#include "core/sim/clock.hpp"

TEST_CASE("Prng is deterministic for identical seeds") {
    h3d::Prng a(42ULL);
    h3d::Prng b(42ULL);
    h3d::Prng c(99ULL);

    bool differs_from_other_seed = false;
    for (int i = 0; i < 64; ++i) {
        const auto va = a.next_u32();
        const auto vb = b.next_u32();
        const auto vc = c.next_u32();
        CHECK(va == vb);
        if (va != vc) {
            differs_from_other_seed = true;
        }
    }
    CHECK(differs_from_other_seed);
}

TEST_CASE("FixedStepClock accumulates and clamps catch-up steps") {
    h3d::FixedStepClock clock(h3d::kFixedDt, h3d::kMaxCatchupSteps);

    CHECK(clock.advance(0.008f) == 0);
    CHECK(clock.total_ticks() == 0);

    CHECK(clock.advance(0.010f) == 1);
    CHECK(clock.total_ticks() == 1);

    // Huge frame spike must be clamped to kMaxCatchupSteps.
    CHECK(clock.advance(1.5f) == h3d::kMaxCatchupSteps);
    CHECK(clock.total_ticks() == 1 + static_cast<std::uint64_t>(h3d::kMaxCatchupSteps));
}

TEST_CASE("Result carries values and error messages without exceptions") {
    auto ok_res = h3d::Result<int>::ok(123);
    REQUIRE(ok_res.is_ok());
    CHECK(ok_res.value() == 123);

    auto err_res = h3d::Result<int>::err("bad map");
    REQUIRE(err_res.is_err());
    CHECK(err_res.error().message == "bad map");
}

TEST_CASE("asset_path resolves normalized relative paths against assets root") {
    h3d::set_assets_root("/assets/");
    CHECK(h3d::assets_root() == "/assets");
    CHECK(h3d::asset_path("shaders/triangle.vert") == "/assets/shaders/triangle.vert");
    CHECK(h3d::asset_path("maps\\teste_01\\map.json") == "/assets/maps/teste_01/map.json");
}
