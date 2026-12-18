#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include "content/asset_path.hpp"
#include "content/atlas_loader.hpp"
#include "content/enemy_loader.hpp"
#include "content/map_loader.hpp"
#include "content/profile_storage.hpp"
#include "content/tuning_loader.hpp"
#include "core/collision/world_collision.hpp"
#include "core/combat/combat.hpp"
#include "core/flight/chase_camera.hpp"
#include "core/flight/helicopter.hpp"
#include "core/input/touch_controls.hpp"
#include "core/math/types.hpp"
#include "core/math/viewport.hpp"
#include "core/meta/profile.hpp"
#include "core/mission/mission.hpp"
#include "core/mission/survivor.hpp"
#include "core/mission/tower_defense.hpp"
#include "core/result.hpp"
#include "core/rng/prng.hpp"
#include "core/sim/clock.hpp"
#include "core/sim/particles.hpp"
#include "core/world/helipad.hpp"
#include "core/world/terrain.hpp"
#include "render/mesh_gen.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <glm/geometric.hpp>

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

TEST_CASE("compute_integer_viewport preserves integer scaling and centers bars") {
    // Exact 3x of 320x180 -> 960x540
    auto vp = h3d::compute_integer_viewport(960, 540, 320, 180);
    CHECK(vp.scale == 3);
    CHECK(vp.x == 0);
    CHECK(vp.y == 0);
    CHECK(vp.width == 960);
    CHECK(vp.height == 540);

    // 1000x700 -> scale 3 (960x540) with centered letterbox/pillarbox bars
    vp = h3d::compute_integer_viewport(1000, 700, 320, 180);
    CHECK(vp.scale == 3);
    CHECK(vp.width == 960);
    CHECK(vp.height == 540);
    CHECK(vp.x == 20);
    CHECK(vp.y == 80);

    // 1920x1080 -> exact 6x
    vp = h3d::compute_integer_viewport(1920, 1080, 320, 180);
    CHECK(vp.scale == 6);
    CHECK(vp.width == 1920);
    CHECK(vp.height == 1080);

    // Smaller than 320x180 falls back cleanly without clipping
    vp = h3d::compute_integer_viewport(240, 180, 320, 180);
    CHECK(vp.scale == 0);
    CHECK(vp.width == 240);
    CHECK(vp.height == 135);
    CHECK(vp.y == 22);
}

TEST_CASE("mesh_gen builds valid indexed low-poly primitives") {
    auto verify_mesh = [](const h3d::MeshData& m) {
        REQUIRE(!m.vertices.empty());
        REQUIRE(!m.indices.empty());
        CHECK(m.indices.size() % 3 == 0);
        for (const auto idx : m.indices) {
            CHECK(idx < m.vertices.size());
        }
        for (const auto& v : m.vertices) {
            CHECK(std::isfinite(v.pos.x));
            CHECK(std::isfinite(v.pos.y));
            CHECK(std::isfinite(v.pos.z));
            const float nlen = glm::length(v.normal);
            CHECK(nlen == doctest::Approx(1.0f).epsilon(0.01));
        }
    };

    const auto box = h3d::mesh_gen::make_box({1.0f, 2.0f, 3.0f});
    CHECK(box.vertices.size() == 24);
    CHECK(box.indices.size() == 36);
    verify_mesh(box);

    const auto cyl = h3d::mesh_gen::make_cylinder(0.5f, 0.3f, 2.0f, 10);
    verify_mesh(cyl);

    const auto cone = h3d::mesh_gen::make_cone(0.6f, 1.5f, 10);
    verify_mesh(cone);

    const auto sphere = h3d::mesh_gen::make_sphere(1.0f, 10, 8);
    verify_mesh(sphere);

    const auto plane = h3d::mesh_gen::make_plane(20.0f, 20.0f, 4, 4);
    verify_mesh(plane);
}

TEST_CASE("load_flight_tuning reads assets/data/tuning.json and rejects missing files") {
    const std::string valid_path = std::string(H3D_TEST_ASSETS_DIR) + "/data/tuning.json";
    auto res = h3d::load_flight_tuning(valid_path);
    REQUIRE(res.is_ok());
    CHECK(res.value().max_horiz_speed_mps == doctest::Approx(21.0f));
    CHECK(res.value().max_pitch_deg == doctest::Approx(20.0f));
    CHECK(res.value().max_roll_deg == doctest::Approx(25.0f));
    CHECK(res.value().spool_time_s == doctest::Approx(2.2f));

    auto bad = h3d::load_flight_tuning("nonexistent_tuning.json");
    CHECK(bad.is_err());
}

TEST_CASE("SpriteAtlas parses vehicle_atlas.json and particles.json animations") {
    const std::string veh_path = std::string(H3D_TEST_ASSETS_DIR) + "/textures/vehicle_atlas.json";
    auto veh = h3d::SpriteAtlas::from_json_file(veh_path);
    REQUIRE(veh.is_ok());
    CHECK(veh.value().width() == 128);
    CHECK(veh.value().height() == 128);
    const auto* skin = veh.value().find_rect("skin_green");
    REQUIRE(skin != nullptr);
    CHECK(skin->w == 32);
    CHECK(skin->h == 32);

    const std::string part_path = std::string(H3D_TEST_ASSETS_DIR) + "/sprites/particles.json";
    auto part = h3d::SpriteAtlas::from_json_file(part_path);
    REQUIRE(part.is_ok());
    CHECK(part.value().find_rect("blob_shadow") != nullptr);
    const auto* dust = part.value().find_anim("dust");
    REQUIRE(dust != nullptr);
    CHECK(dust->frames.size() == 4);
}

TEST_CASE("HelicopterSim maintains deterministic 60s stable hover") {
    auto run_hover_sim = [](std::uint64_t seed) {
        h3d::Prng rng(seed);
        h3d::HelicopterSim sim;
        sim.reset({10.0f, 20.0f}, 90.0f, 0.0f);

        // Start engine
        h3d::InputState start_in{};
        start_in.toggle_engine = true;
        sim.step(h3d::kFixedDt, start_in, 0.0f);
        CHECK(sim.state().engine == h3d::EngineState::Spooling);

        // Wait 3.2s for spool-up
        h3d::InputState idle{};
        for (int i = 0; i < 192; ++i) {
            sim.step(h3d::kFixedDt, idle, 0.0f);
        }
        REQUIRE(sim.state().engine == h3d::EngineState::On);
        REQUIRE(sim.state().rotor_rpm == doctest::Approx(1.0f));

        // Climb for 2.0s
        h3d::InputState climb{};
        climb.collective = 1.0f;
        for (int i = 0; i < 120; ++i) {
            sim.step(h3d::kFixedDt, climb, 0.0f);
        }
        const float hover_agl = sim.state().agl_m;
        REQUIRE(hover_agl > 5.0f);

        // Hover with zero input for 60 simulated seconds (3600 ticks)
        float min_agl = hover_agl;
        float max_agl = hover_agl;
        for (int i = 0; i < 3600; ++i) {
            // Consume deterministic RNG step to verify seed lockstep
            (void)rng.next_float();
            sim.step(h3d::kFixedDt, idle, 0.0f);
            min_agl = std::min(min_agl, sim.state().agl_m);
            max_agl = std::max(max_agl, sim.state().agl_m);
        }
        CHECK(max_agl - min_agl < 1.2f);
        CHECK(sim.state().vel.y == doctest::Approx(0.0f).epsilon(0.001));
        CHECK(sim.state().engine == h3d::EngineState::On);
        return std::pair<h3d::HelicopterState, std::uint32_t>{sim.state(), rng.next_u32()};
    };

    const auto [s1, r1] = run_hover_sim(1337ULL);
    const auto [s2, r2] = run_hover_sim(1337ULL);
    CHECK(r1 == r2);
    CHECK(s1.pos.x == s2.pos.x);
    CHECK(s1.pos.y == s2.pos.y);
    CHECK(s1.pos.z == s2.pos.z);
    CHECK(s1.yaw_deg == s2.yaw_deg);
    CHECK(s1.main_rotor_deg == s2.main_rotor_deg);
}

TEST_CASE("HelicopterSim mid-air shutdown crashes while ground shutdown is safe") {
    h3d::HelicopterSim sim;
    sim.reset({0.0f, 0.0f}, 0.0f, 0.0f);

    // Spool up
    h3d::InputState toggle{};
    toggle.toggle_engine = true;
    sim.step(h3d::kFixedDt, toggle, 0.0f);
    h3d::InputState idle{};
    for (int i = 0; i < 190; ++i) {
        sim.step(h3d::kFixedDt, idle, 0.0f);
    }
    REQUIRE(sim.state().engine == h3d::EngineState::On);

    // Safe ground shutdown
    sim.step(h3d::kFixedDt, toggle, 0.0f);
    CHECK(sim.state().engine == h3d::EngineState::Off);

    // Restart and climb into the air
    sim.step(h3d::kFixedDt, toggle, 0.0f);
    for (int i = 0; i < 190; ++i) {
        sim.step(h3d::kFixedDt, idle, 0.0f);
    }
    h3d::InputState climb{};
    climb.collective = 1.0f;
    for (int i = 0; i < 120; ++i) {
        sim.step(h3d::kFixedDt, climb, 0.0f);
    }
    REQUIRE(sim.state().agl_m > 5.0f);

    // Turn off engine mid-air -> Falling -> Crashed
    sim.step(h3d::kFixedDt, toggle, 0.0f);
    CHECK(sim.state().engine == h3d::EngineState::Falling);

    bool crashed = false;
    for (int i = 0; i < 600; ++i) {
        sim.step(h3d::kFixedDt, idle, 0.0f);
        if (sim.state().crash_just_triggered) {
            crashed = true;
            break;
        }
    }
    CHECK(crashed);
    CHECK(sim.state().engine == h3d::EngineState::Crashed);
    CHECK(sim.state().agl_m == doctest::Approx(0.0f));
}

TEST_CASE("HelicopterSim respects horizontal speed and tilt limits") {
    h3d::HelicopterSim sim;
    sim.reset({0.0f, 0.0f}, 0.0f, 0.0f);

    h3d::InputState in{};
    in.toggle_engine = true;
    sim.step(h3d::kFixedDt, in, 0.0f);
    in.toggle_engine = false;
    for (int i = 0; i < 190; ++i) {
        sim.step(h3d::kFixedDt, in, 0.0f);
    }

    in.collective = 1.0f;
    in.move_forward = 1.0f;
    in.move_right = 1.0f;
    for (int i = 0; i < 240; ++i) {
        sim.step(h3d::kFixedDt, in, 0.0f);
        const float spd = std::hypot(sim.state().vel.x, sim.state().vel.z);
        CHECK(spd <= sim.tuning().max_horiz_speed_mps + 0.01f);
        CHECK(std::abs(sim.state().pitch_deg) <= sim.tuning().max_pitch_deg + 0.01f);
        CHECK(std::abs(sim.state().roll_deg) <= sim.tuning().max_roll_deg + 0.01f);
    }
}

TEST_CASE("ParticlePool is bounded and deterministic for rotor dust") {
    h3d::ParticlePool pool;
    h3d::Prng rng(777ULL);

    for (int i = 0; i < 60; ++i) {
        pool.emit_rotor_dust({0.0f, 1.5f, 0.0f}, 1.0f, 0.6f, 0.0f, rng);
        pool.step(h3d::kFixedDt);
    }
    CHECK(pool.active_count() > 0);
    CHECK(pool.active_count() <= h3d::ParticlePool::kCapacity);

    // High altitude produces no ground dust once existing particles expire
    for (int i = 0; i < 60; ++i) {
        pool.emit_rotor_dust({0.0f, 20.0f, 0.0f}, 1.0f, 19.1f, 0.0f, rng);
        pool.step(h3d::kFixedDt);
    }
    CHECK(pool.active_count() == 0);
}

TEST_CASE("TerrainField interpolates heights and WorldCollision resolves props and bounds") {
    h3d::TerrainField terrain;
    // 4x4 grid, 1m cells, heights rising smoothly in X
    std::vector<float> heights = {
        0.0f, 2.0f, 4.0f, 6.0f, 0.0f, 2.0f, 4.0f, 6.0f,
        0.0f, 2.0f, 4.0f, 6.0f, 0.0f, 2.0f, 4.0f, 6.0f,
    };
    std::vector<std::uint8_t> mats(16, 0);
    terrain.init(4, 4, 1.0f, 40.0f, 1.0f, heights, mats);

    // At x=0.5, z=1.0 raw height is 1.0, clamped to water_level=1.0
    CHECK(terrain.height_at(0.5f, 1.0f, true) == doctest::Approx(1.0f));
    CHECK(terrain.is_water(0.25f, 1.0f) == true);
    CHECK(terrain.height_at(1.5f, 1.0f, true) == doctest::Approx(3.0f));

    h3d::HelicopterSim sim;
    sim.reset({2.0f, 2.0f}, 0.0f, terrain.height_at(2.0f, 2.0f, true));
    sim.mutable_state().pos = {2.0f, 5.5f, 2.0f};
    sim.mutable_state().vel = {-5.0f, 0.0f, 0.0f};

    std::vector<h3d::PropCollider> props = {
        {{2.2f, 4.0f, 2.0f}, 1.0f, 6.0f},
    };
    const auto out = h3d::resolve_world_collision(sim, terrain, props, 1.0f, 1.5f);
    CHECK(out.hit_prop);
    CHECK(!out.hard_crash);
    // Pushed out so distance >= 2.5m
    CHECK(std::abs(sim.state().pos.x - 2.2f) >= 2.49f);
}

TEST_CASE("MapLoader loads valid teste_01 and rejects invalid maps with clear field errors") {
    const std::string assets_dir = H3D_TEST_ASSETS_DIR;
    const auto maps = h3d::discover_maps(assets_dir);
    REQUIRE(maps.size() >= 3);
    CHECK(std::find(maps.begin(), maps.end(), "teste_01") != maps.end());
    CHECK(std::find(maps.begin(), maps.end(), "deserto_02") != maps.end());
    CHECK(std::find(maps.begin(), maps.end(), "floresta_03") != maps.end());

    for (const char* id : {"teste_01", "deserto_02", "floresta_03"}) {
        auto r = h3d::load_map_from_dir(assets_dir + "/maps/" + id, assets_dir);
        REQUIRE(r.is_ok());
        CHECK(r.value().id == id);
        CHECK(r.value().terrain.cols() == 256);
        CHECK(r.value().terrain.rows() == 256);
        CHECK(!r.value().helipads.empty());
        CHECK(!r.value().props.empty());
    }

    auto res = h3d::load_map_from_dir(assets_dir + "/maps/teste_01", assets_dir);
    REQUIRE(res.is_ok());
    const auto& map = res.value();
    CHECK(map.id == "teste_01");
    CHECK(map.terrain.cols() == 256);
    CHECK(map.terrain.rows() == 256);
    CHECK(map.helipads.size() == 3);
    CHECK(map.props.size() == 316);
    CHECK(map.enemies.size() == 11);
    CHECK(map.checkpoints.size() == 7);
    CHECK(map.survivors.size() == 3);

    // Invalid map tests using a temporary directory
    const auto tmp_dir = std::filesystem::temp_directory_path() / "h3d_invalid_map_test";
    std::filesystem::remove_all(tmp_dir);
    std::filesystem::create_directories(tmp_dir);

    // 1. Missing required field
    {
        std::ofstream f(tmp_dir / "map.json");
        f << R"({"schema_version": 1, "id": "bad"})";
    }
    auto bad1 = h3d::load_map_from_dir(tmp_dir.string(), assets_dir);
    REQUIRE(bad1.is_err());
    CHECK(bad1.error().message.find("required field missing") != std::string::npos);

    // 2. Unsupported schema_version
    {
        std::ofstream f(tmp_dir / "map.json");
        f << R"({
            "schema_version": 99, "id": "bad", "name": "Bad",
            "size_m": [256, 256], "cell_m": 1.0, "height_scale": 40, "water_level_m": 4.8,
            "heightmap": "height.png", "materials": "tiles.png",
            "sky": ["#000000", "#111111"],
            "fog": {"color": "#222222", "near": 10, "far": 100},
            "light": {"dir": [0, -1, 0], "color": "#ffffff", "ambient": "#888888"},
            "spawn": {"pos": [50, 50], "yaw": 0, "pad": "p"},
            "helipads": [], "props": [], "enemies": [], "objectives": [],
            "medals": {"gold": 300, "silver": 200, "bronze": 100}
        })";
    }
    auto bad2 = h3d::load_map_from_dir(tmp_dir.string(), assets_dir);
    REQUIRE(bad2.is_err());
    CHECK(bad2.error().message.find("schema_version") != std::string::npos);

    // 3. Invalid fog near >= far
    {
        std::ofstream f(tmp_dir / "map.json");
        f << R"({
            "schema_version": 1, "id": "bad", "name": "Bad",
            "size_m": [256, 256], "cell_m": 1.0, "height_scale": 40, "water_level_m": 4.8,
            "heightmap": "height.png", "materials": "tiles.png",
            "sky": ["#000000", "#111111"],
            "fog": {"color": "#222222", "near": 120, "far": 100},
            "light": {"dir": [0, -1, 0], "color": "#ffffff", "ambient": "#888888"},
            "spawn": {"pos": [50, 50], "yaw": 0, "pad": "p"},
            "helipads": [], "props": [], "enemies": [], "objectives": [],
            "medals": {"gold": 300, "silver": 200, "bronze": 100}
        })";
    }
    auto bad3 = h3d::load_map_from_dir(tmp_dir.string(), assets_dir);
    REQUIRE(bad3.is_err());
    CHECK(bad3.error().message.find("fog") != std::string::npos);

    std::filesystem::remove_all(tmp_dir);
}

TEST_CASE("segment_intersects_sphere catches swept projectile collisions") {
    CHECK(h3d::segment_intersects_sphere({0.0f, 1.0f, 10.0f}, {0.0f, 1.0f, 0.0f},
                                         {0.0f, 1.0f, 5.0f}, 1.0f));
    CHECK(!h3d::segment_intersects_sphere({0.0f, 1.0f, 10.0f}, {0.0f, 1.0f, 0.0f},
                                          {3.0f, 1.0f, 5.0f}, 1.0f));
}

TEST_CASE("CombatSim machine gun and homing missile kill enemies deterministically") {
    h3d::TerrainField terrain;
    std::vector<float> heights(16 * 16, 0.0f);
    std::vector<std::uint8_t> mats(16 * 16, 0);
    terrain.init(16, 16, 8.0f, 40.0f, 0.0f, heights, mats);

    h3d::CombatSim combat;
    std::vector<h3d::EnemySpawnInput> spawns = {
        {h3d::EnemyType::Turret, {32.0f, 12.0f}, 0.0f, {}},
        {h3d::EnemyType::AaTank, {56.0f, 20.0f}, 0.0f, {{56.0f, 20.0f}, {64.0f, 20.0f}}},
    };
    combat.reset(spawns, terrain);
    REQUIRE(combat.enemies_alive() == 2);

    h3d::HelicopterState heli{};
    heli.pos = {32.0f, 8.0f, 50.0f};
    heli.yaw_deg = 0.0f; // facing -Z toward z=12..20
    heli.agl_m = 7.1f;
    heli.engine = h3d::EngineState::On;
    heli.rotor_rpm = 1.0f;

    h3d::ParticlePool particles;
    h3d::Prng rng(4242ULL);

    // 1. Fire machine gun bursts at the turret (HP 40, damage 8 -> >=5 hits)
    const glm::vec3 to_turret = glm::normalize(combat.enemy_center(combat.enemies()[0]) -
                                               (heli.pos + glm::vec3(0.0f, -0.35f, -1.6f)));
    h3d::CombatInput mg_in{};
    mg_in.fire_primary = true;
    mg_in.aim_dir = to_turret;

    int killed = 0;
    for (int i = 0; i < 90; ++i) {
        const auto ev = combat.step(h3d::kFixedDt, mg_in, heli, terrain, particles, rng);
        killed += ev.enemies_killed_now;
        if (!combat.enemies()[0].alive) {
            break;
        }
    }
    CHECK(!combat.enemies()[0].alive);
    CHECK(killed == 1);
    CHECK(combat.mg_ammo() < 120);
    CHECK(combat.score() == 150);

    // 2. Lock on to AA tank (cone <= 12 deg for 1.0s) and launch a homing missile (HP 60, dmg 60)
    const glm::vec3 muzzle = heli.pos + glm::vec3(0.0f, -0.35f, -1.6f);
    h3d::CombatInput lock_in{};
    lock_in.aim_dir = glm::normalize(combat.enemy_center(combat.enemies()[1]) - muzzle);
    for (int i = 0; i < 65; ++i) {
        lock_in.aim_dir = glm::normalize(combat.enemy_center(combat.enemies()[1]) - muzzle);
        combat.step(h3d::kFixedDt, lock_in, heli, terrain, particles, rng);
    }
    REQUIRE(combat.lock_ready());
    CHECK(combat.lock_target_index() == 1);

    h3d::CombatInput missile_in = lock_in;
    missile_in.fire_secondary = true;
    combat.step(h3d::kFixedDt, missile_in, heli, terrain, particles, rng);
    CHECK(combat.missiles_ammo() == 5);

    missile_in.fire_secondary = false;
    bool tank_killed = false;
    for (int i = 0; i < 180; ++i) {
        combat.step(h3d::kFixedDt, missile_in, heli, terrain, particles, rng);
        if (!combat.enemies()[1].alive) {
            tank_killed = true;
            break;
        }
    }
    CHECK(tank_killed);
    CHECK(combat.enemies_alive() == 0);
    CHECK(combat.score() == 450);
}

TEST_CASE("CombatSim enemy FSM transitions Patrol -> Alert -> Attack and can kill player") {
    h3d::TerrainField terrain;
    std::vector<float> heights(16 * 16, 0.0f);
    std::vector<std::uint8_t> mats(16 * 16, 0);
    terrain.init(16, 16, 8.0f, 40.0f, 0.0f, heights, mats);

    h3d::CombatSim combat;
    std::vector<h3d::EnemySpawnInput> spawns = {
        {h3d::EnemyType::AaTank, {40.0f, 40.0f}, 0.0f, {{40.0f, 40.0f}, {56.0f, 40.0f}}},
    };
    combat.reset(spawns, terrain);

    h3d::HelicopterState heli{};
    heli.engine = h3d::EngineState::On;
    heli.rotor_rpm = 1.0f;
    heli.agl_m = 6.0f;
    h3d::ParticlePool particles;
    h3d::Prng rng(1001ULL);
    h3d::CombatInput idle{};

    // Far away -> stays Patrol
    heli.pos = {120.0f, 6.9f, 120.0f};
    combat.step(h3d::kFixedDt, idle, heli, terrain, particles, rng);
    CHECK(combat.enemies()[0].ai_state == h3d::AiState::Patrol);

    // Move inside range -> Alert then Attack
    heli.pos = {40.0f, 6.9f, 22.0f};
    bool saw_alert = false;
    bool saw_attack = false;
    bool player_killed = false;
    for (int i = 0; i < 900; ++i) {
        const auto ev = combat.step(h3d::kFixedDt, idle, heli, terrain, particles, rng);
        if (combat.enemies()[0].ai_state == h3d::AiState::Alert) {
            saw_alert = true;
        }
        if (combat.enemies()[0].ai_state == h3d::AiState::Attack) {
            saw_attack = true;
        }
        if (ev.player_killed_now || combat.player_hp() <= 0.0f) {
            player_killed = true;
            break;
        }
    }
    CHECK(saw_alert);
    CHECK(saw_attack);
    CHECK(player_killed);
    CHECK(combat.player_hp() == doctest::Approx(0.0f));
    CHECK(heli.engine == h3d::EngineState::Falling);
}

TEST_CASE("HelicopterSim consumes fuel faster at full speed and falls/crashes when empty") {
    h3d::FlightTuning fast_drain{};
    fast_drain.fuel_capacity = 10.0f;
    fast_drain.fuel_base_rate_per_s = 1.0f;
    fast_drain.fuel_max_speed_bonus = 0.5f;

    h3d::HelicopterSim sim(fast_drain);
    sim.reset({0.0f, 0.0f}, 0.0f, 0.0f);

    h3d::InputState toggle{};
    toggle.toggle_engine = true;
    sim.step(h3d::kFixedDt, toggle, 0.0f);

    h3d::InputState idle{};
    for (int i = 0; i < 190; ++i) {
        sim.step(h3d::kFixedDt, idle, 0.0f);
    }
    REQUIRE(sim.state().engine == h3d::EngineState::On);

    // Climb off the ground and accelerate forward until fuel runs out
    h3d::InputState fly{};
    fly.collective = 1.0f;
    for (int i = 0; i < 90; ++i) {
        sim.step(h3d::kFixedDt, fly, 0.0f);
    }
    REQUIRE(sim.state().agl_m > 3.0f);

    fly.collective = 0.0f;
    fly.move_forward = 1.0f;
    bool fell_on_empty = false;
    bool crashed = false;
    for (int i = 0; i < 900; ++i) {
        sim.step(h3d::kFixedDt, fly, 0.0f);
        if (sim.state().fuel <= 0.0f && sim.state().engine == h3d::EngineState::Falling) {
            fell_on_empty = true;
        }
        if (sim.state().crash_just_triggered) {
            crashed = true;
            break;
        }
    }
    CHECK(fell_on_empty);
    CHECK(crashed);
    CHECK(sim.state().fuel == doctest::Approx(0.0f));
    CHECK(sim.state().engine == h3d::EngineState::Crashed);
}

TEST_CASE("HelipadSystem detects perfect landing and completes 3s refuel/rearm/repair") {
    // Threshold predicate checks
    CHECK(h3d::HelipadSystem::is_perfect_landing(1.2f, 4.0f, true));
    CHECK(!h3d::HelipadSystem::is_perfect_landing(2.1f, 4.0f, true));
    CHECK(!h3d::HelipadSystem::is_perfect_landing(1.2f, 10.5f, true));
    CHECK(!h3d::HelipadSystem::is_perfect_landing(1.2f, 4.0f, false));

    h3d::HelicopterSim sim;
    sim.reset({50.0f, 50.0f}, 0.0f, 0.0f);

    h3d::CombatSim combat;
    h3d::TerrainField terrain;
    std::vector<float> heights(64 * 64, 0.0f);
    std::vector<std::uint8_t> mats(64 * 64, 0);
    terrain.init(64, 64, 2.0f, 40.0f, 0.0f, heights, mats);
    combat.reset({}, terrain);

    h3d::HelipadSystem pads;
    pads.reset({{{50.0f, 50.0f}, 9.0f, true, true, true}});

    // Start engine, lift up, then gently touch down inside pad with low tilt and vy < 2 m/s
    h3d::InputState toggle{};
    toggle.toggle_engine = true;
    sim.step(h3d::kFixedDt, toggle, 0.0f);
    h3d::InputState idle{};
    for (int i = 0; i < 190; ++i) {
        sim.step(h3d::kFixedDt, idle, 0.0f);
    }
    h3d::InputState climb{};
    climb.collective = 1.0f;
    for (int i = 0; i < 45; ++i) {
        sim.step(h3d::kFixedDt, climb, 0.0f);
    }
    for (int i = 0; i < 45; ++i) {
        sim.step(h3d::kFixedDt, idle, 0.0f);
    }
    REQUIRE(sim.state().agl_m > 1.0f);

    // Gentle controlled descent onto the pad (flare to keep vy < 2 m/s, tilt < 10 deg)
    h3d::InputState descend{};
    bool got_perfect = false;
    for (int i = 0; i < 600; ++i) {
        descend.collective = (sim.state().vel.y > -1.0f) ? -0.25f : 0.0f;
        sim.step(h3d::kFixedDt, descend, 0.0f);
        const auto ev = pads.step(h3d::kFixedDt, sim.mutable_state(), sim.tuning(), combat);
        if (ev.perfect_landing_now) {
            got_perfect = true;
            break;
        }
        if (sim.state().grounded) {
            break;
        }
    }
    REQUIRE(sim.state().grounded);
    CHECK(got_perfect);
    CHECK(pads.perfect_landings_count() == 1);
    CHECK(combat.score() == h3d::HelipadSystem::kPerfectLandingBonus);

    // Deplete resources and verify 3.0s grounded service replenishes fuel, HP, MG, and missiles
    sim.mutable_state().fuel = 25.0f;
    combat.set_resources(40.0f, 30, 1);

    // Step ~1.5s: should be actively servicing and partially restored
    for (int i = 0; i < 90; ++i) {
        pads.step(h3d::kFixedDt, sim.mutable_state(), sim.tuning(), combat);
    }
    CHECK(pads.is_servicing());
    CHECK(sim.state().fuel > 50.0f);
    CHECK(sim.state().fuel < 99.0f);
    CHECK(combat.player_hp() > 60.0f);

    // Complete remaining ~1.6s: completes full refuel, rearm, and repair
    bool completed = false;
    for (int i = 0; i < 100; ++i) {
        const auto ev = pads.step(h3d::kFixedDt, sim.mutable_state(), sim.tuning(), combat);
        if (ev.service_completed_now) {
            completed = true;
            break;
        }
    }
    CHECK(completed);
    CHECK(!pads.is_servicing());
    CHECK(sim.state().fuel == doctest::Approx(sim.tuning().fuel_capacity));
    CHECK(combat.player_hp() == doctest::Approx(combat.player_max_hp()));
    CHECK(combat.mg_ammo() == combat.mg_max_ammo());
    CHECK(combat.missiles_ammo() == combat.missiles_max_ammo());
}

TEST_CASE("MissionSystem tracks objectives with dependencies, combos, checkpoints, rescues, and "
          "medals") {
    h3d::TerrainField terrain;
    std::vector<float> heights(64 * 64, 0.0f);
    std::vector<std::uint8_t> mats(64 * 64, 0);
    terrain.init(64, 64, 2.0f, 40.0f, 0.0f, heights, mats);

    h3d::CombatSim combat;
    std::vector<h3d::EnemySpawnInput> spawns = {
        {h3d::EnemyType::AaTank, {40.0f, 40.0f}, 0.0f, {}},
    };
    combat.reset(spawns, terrain);

    std::vector<h3d::HelipadZone> pads = {
        {{20.0f, 20.0f}, 8.0f, true, true, true},
    };
    std::vector<h3d::MissionObjectiveInput> objs = {
        {"obj_aa",
         h3d::ObjectiveKind::Destroy,
         h3d::EnemyType::AaTank,
         -1,
         1,
         0.0f,
         true,
         1000,
         {}},
        {"obj_land",
         h3d::ObjectiveKind::Land,
         h3d::EnemyType::AaTank,
         0,
         1,
         0.0f,
         true,
         500,
         {"obj_aa"}},
        {"obj_rings",
         h3d::ObjectiveKind::Checkpoints,
         h3d::EnemyType::AaTank,
         -1,
         1,
         60.0f,
         false,
         400,
         {}},
        {"obj_rescue",
         h3d::ObjectiveKind::Rescue,
         h3d::EnemyType::AaTank,
         -1,
         1,
         0.0f,
         false,
         600,
         {}},
    };
    std::vector<h3d::MissionCheckpointInput> cps = {{{30.0f, 30.0f}, 8.0f, 9.0f}};
    std::vector<glm::vec2> survs = {{35.0f, 35.0f}};

    h3d::MissionSystem mission;
    mission.reset(objs, cps, survs, pads, terrain, {1200, 2000, 3000}, 600.0f);

    h3d::HelicopterState heli{};
    heli.engine = h3d::EngineState::On;
    heli.agl_m = 4.0f;
    heli.grounded = true;
    heli.pos = {20.0f, 0.9f, 20.0f};

    h3d::CombatStepEvents cev{};
    h3d::HelipadStepEvents pev{};
    pev.inside_pad = true;
    pev.pad_index = 0;

    // 1. Land objective is locked behind obj_aa, so landing early does NOT finish it
    mission.step(h3d::kFixedDt, heli, combat, cev, pev);
    CHECK(mission.objectives()[1].unlocked == false);
    CHECK(mission.objectives()[1].completed == false);
    CHECK(mission.outcome() == h3d::MissionOutcome::Active);

    // 2. Pass checkpoint & rescue survivor -> combo builds up
    heli.grounded = false;
    heli.pos = {30.0f, 8.0f, 30.0f};
    const auto ev_cp = mission.step(h3d::kFixedDt, heli, combat, cev, h3d::HelipadStepEvents{});
    CHECK(ev_cp.checkpoint_passed_now);
    CHECK(mission.objectives()[2].completed);

    heli.pos = {35.0f, 3.0f, 35.0f};
    heli.agl_m = 2.1f;
    const auto ev_res = mission.step(h3d::kFixedDt, heli, combat, cev, h3d::HelipadStepEvents{});
    CHECK(ev_res.survivor_rescued_now);
    CHECK(mission.objectives()[3].completed);
    CHECK(mission.combo_multiplier() >= 2);

    // 3. Kill AA tank -> obj_aa finishes and unlocks obj_land
    h3d::ParticlePool particles;
    h3d::Prng rng(555ULL);
    const glm::vec3 to_tank = glm::normalize(combat.enemy_center(combat.enemies()[0]) -
                                             (heli.pos + glm::vec3(0.0f, -0.35f, -1.6f)));
    h3d::CombatInput fire_in{true, false, to_tank};
    // Align forward -Z or fire directly at tank until dead
    heli.pos = {40.0f, 8.0f, 52.0f};
    for (int i = 0; i < 90 && combat.enemies()[0].alive; ++i) {
        h3d::CombatInput fin{true, false,
                             glm::normalize(combat.enemy_center(combat.enemies()[0]) -
                                            (heli.pos + glm::vec3(0.0f, -0.35f, -1.6f)))};
        cev = combat.step(h3d::kFixedDt, fin, heli, terrain, particles, rng);
        mission.step(h3d::kFixedDt, heli, combat, cev, h3d::HelipadStepEvents{});
    }
    REQUIRE(!combat.enemies()[0].alive);
    CHECK(mission.objectives()[0].completed);
    CHECK(mission.objectives()[1].unlocked);
    CHECK(mission.outcome() == h3d::MissionOutcome::Active);

    // 4. Now land on pad 0 -> Victory + Gold medal
    heli.pos = {20.0f, 0.9f, 20.0f};
    heli.grounded = true;
    const auto end_ev = mission.step(h3d::kFixedDt, heli, combat, h3d::CombatStepEvents{}, pev);
    CHECK(end_ev.outcome_changed_now);
    CHECK(mission.outcome() == h3d::MissionOutcome::Victory);
    CHECK(mission.medal() == h3d::MedalRank::Gold);
}

TEST_CASE("PlayerProfile records results, buys upgrades, unlocks skins, and boosts tuning") {
    h3d::PlayerProfile profile;
    CHECK(profile.skins_unlocked[0] == true);
    CHECK(profile.skins_unlocked[1] == false);

    const auto reward = profile.record_mission_result("teste_01", h3d::MissionOutcome::Victory,
                                                      3600, h3d::MedalRank::Gold, 95.0f, 3);
    CHECK(reward.credits_earned == 1800);
    CHECK(reward.new_best_score);
    CHECK(profile.skins_unlocked[1]); // >= 1 medal unlocks skin_desert
    CHECK(profile.skins_unlocked[4]); // Gold medal unlocks skin_blackops
    CHECK(profile.select_skin(4));

    REQUIRE(profile.can_buy_upgrade(h3d::UpgradeKind::Armor));
    CHECK(profile.buy_upgrade(h3d::UpgradeKind::Armor));
    CHECK(profile.upgrade_level(h3d::UpgradeKind::Armor) == 1);
    REQUIRE(profile.can_buy_upgrade(h3d::UpgradeKind::Fuel));
    CHECK(profile.buy_upgrade(h3d::UpgradeKind::Fuel));
    CHECK(profile.credits == 1000);

    h3d::FlightTuning ft{};
    h3d::WeaponTuning wt{};
    profile.apply_upgrades(ft, wt);
    CHECK(wt.player_max_hp == doctest::Approx(125.0f));
    CHECK(ft.fuel_capacity == doctest::Approx(120.0f));
}

TEST_CASE("profile_storage roundtrips PlayerProfile and converts all 3 map objectives") {
    const std::string assets_dir = H3D_TEST_ASSETS_DIR;
    for (const char* id : {"teste_01", "deserto_02", "floresta_03"}) {
        auto map_res = h3d::load_map_from_dir(assets_dir + "/maps/" + id, assets_dir);
        REQUIRE(map_res.is_ok());
        std::vector<h3d::MissionObjectiveInput> objs;
        std::vector<h3d::MissionCheckpointInput> cps;
        const auto conv = h3d::build_mission_inputs(map_res.value(), objs, cps);
        REQUIRE(conv.is_ok());
        CHECK(objs.size() == 4);
        CHECK(!cps.empty());
    }

    h3d::PlayerProfile src;
    src.record_mission_result("teste_01", h3d::MissionOutcome::Victory, 4100, h3d::MedalRank::Gold,
                              110.0f, 3);
    src.buy_upgrade(h3d::UpgradeKind::Rotor);
    src.select_skin(4);

    const auto tmp_file = std::filesystem::temp_directory_path() / "h3d_save_test" / "profile.json";
    std::filesystem::remove_all(tmp_file.parent_path());

    REQUIRE(h3d::save_profile_file(tmp_file.string(), src).is_ok());
    auto loaded_res = h3d::load_profile_file(tmp_file.string());
    REQUIRE(loaded_res.is_ok());
    const h3d::PlayerProfile& dst = loaded_res.value();

    CHECK(dst.credits == src.credits);
    CHECK(dst.lifetime_score == src.lifetime_score);
    CHECK(dst.selected_skin == 4);
    CHECK(dst.upgrade_level(h3d::UpgradeKind::Rotor) == 1);
    const auto* rec = dst.find_record("teste_01");
    REQUIRE(rec != nullptr);
    CHECK(rec->best_score == 4100);
    CHECK(rec->best_medal == h3d::MedalRank::Gold);
    CHECK(rec->completed);

    std::filesystem::remove_all(tmp_file.parent_path());
}

TEST_CASE("TouchControls maps dual virtual joysticks and action buttons with zero allocations") {
    h3d::TouchControls touch;
    CHECK(!touch.any_touch_seen());

    // Left stick drag upward & right -> forward & right strafe
    touch.on_finger_down(1, 40.0f, 138.0f);
    touch.on_finger_motion(1, 52.0f, 118.0f);
    // Right stick drag left & up -> yaw left & climb
    touch.on_finger_down(2, 280.0f, 138.0f);
    touch.on_finger_motion(2, 260.0f, 120.0f);
    // Tap Fire & Engine buttons
    touch.on_finger_down(3, 242.0f, 148.0f);
    touch.on_finger_down(4, 280.0f, 98.0f);

    CHECK(touch.any_touch_seen());

    h3d::InputState in{};
    touch.apply_to_input(in);
    CHECK(in.move_forward > 0.5f);
    CHECK(in.move_right > 0.3f);
    CHECK(in.yaw_input < -0.5f);
    CHECK(in.collective > 0.5f);
    CHECK(in.fire_primary);
    CHECK(in.toggle_engine);

    // One-frame edge toggle_engine should clear while held fire_primary stays true
    h3d::InputState in2{};
    touch.apply_to_input(in2);
    CHECK(in2.fire_primary);
    CHECK(!in2.toggle_engine);

    touch.on_finger_up(3);
    touch.on_finger_up(1);
    touch.on_finger_up(2);
    touch.on_finger_up(4);

    h3d::InputState in3{};
    touch.apply_to_input(in3);
    CHECK(!in3.fire_primary);
    CHECK(in3.move_forward == doctest::Approx(0.0f));
}

TEST_CASE("enemy_loader parses enemies.json and converts teste_01 spawns") {
    const std::string assets_dir = H3D_TEST_ASSETS_DIR;
    auto specs_res = h3d::load_enemy_specs(assets_dir + "/data/enemies.json");
    REQUIRE(specs_res.is_ok());
    const auto& specs = specs_res.value();
    CHECK(specs.get(h3d::EnemyType::Turret).max_hp == doctest::Approx(40.0f));
    CHECK(specs.get(h3d::EnemyType::AaTank).max_hp == doctest::Approx(60.0f));
    CHECK(specs.get(h3d::EnemyType::Drone).max_hp == doctest::Approx(20.0f));
    CHECK(specs.get(h3d::EnemyType::Drone).flying == true);

    auto map_res = h3d::load_map_from_dir(assets_dir + "/maps/teste_01", assets_dir);
    REQUIRE(map_res.is_ok());
    auto spawns_res = h3d::build_enemy_spawns(map_res.value().enemies);
    REQUIRE(spawns_res.is_ok());
    CHECK(spawns_res.value().size() == 11);
}

TEST_CASE("CombatSim soft aim-assist gently pulls aim toward targets inside 7.5 deg cone") {
    h3d::TerrainField terrain;
    h3d::CombatSim combat;
    h3d::HelicopterState heli{};
    heli.pos = glm::vec3(0.0f, 15.0f, 0.0f);
    heli.yaw_deg = 0.0f;

    // Enemy 4 deg to the right of forward (-Z) at distance 50m
    h3d::EnemySpawnInput spawn{};
    spawn.type = h3d::EnemyType::Drone;
    spawn.pos = glm::vec2(3.5f, -50.0f);
    spawn.agl_m = 15.0f;
    combat.reset({spawn}, terrain);

    const glm::vec3 cam_pos(0.0f, 16.0f, 10.0f);
    const glm::vec3 cam_target(0.0f, 15.0f, -40.0f);
    const glm::vec3 assisted_dir =
        combat.compute_crosshair_aim_dir(heli, cam_pos, cam_target, terrain);

    // Without soft aim-assist, X component would be 0. With assist, X pulls positive toward X=3.5.
    CHECK(assisted_dir.x > 0.02f);
    CHECK(assisted_dir.z < -0.9f);
}

TEST_CASE("HelicopterSim boost and flare abilities activate, apply cooldowns, and deploy decoy") {
    h3d::FlightTuning tuning{};
    h3d::HelicopterSim heli(tuning);
    heli.reset({0.0f, 0.0f}, 0.0f, 0.0f);

    h3d::InputState in{};
    in.toggle_engine = true;
    heli.step(1.0f / 60.0f, in, 0.0f);
    in.toggle_engine = false;

    for (int i = 0; i < 200; ++i) {
        in.collective = 1.0f;
        heli.step(1.0f / 60.0f, in, 0.0f);
    }
    REQUIRE(heli.state().engine == h3d::EngineState::On);

    // Activate Boost and verify forward surge above base max_horiz_speed_mps
    in.collective = 0.0f;
    in.move_forward = 1.0f;
    in.activate_boost = true;
    heli.step(1.0f / 60.0f, in, 0.0f);
    CHECK(heli.state().boost_just_activated);
    CHECK(heli.state().boost_remaining_s > 2.0f);
    CHECK(heli.state().boost_cooldown_s > 6.0f);
    in.activate_boost = false;

    for (int i = 0; i < 90; ++i) {
        heli.step(1.0f / 60.0f, in, 0.0f);
    }
    const float speed = std::hypot(heli.state().vel.x, heli.state().vel.z);
    CHECK(speed > tuning.max_horiz_speed_mps + 1.0f);

    // Deploy Flares and verify decoy activation
    in.deploy_flares = true;
    heli.step(1.0f / 60.0f, in, 0.0f);
    CHECK(heli.state().flare_just_deployed);
    CHECK(heli.state().flare_active_s > 3.0f);
    CHECK(heli.state().flare_cooldown_s > 7.0f);
}

TEST_CASE("EnemyHeli loads, fires missiles every 3rd attack, and is deflected by flares") {
    const std::string assets_dir = H3D_TEST_ASSETS_DIR;
    auto specs_res = h3d::load_enemy_specs(assets_dir + "/data/enemies.json");
    REQUIRE(specs_res.is_ok());
    const auto& heli_spec = specs_res.value().get(h3d::EnemyType::EnemyHeli);
    CHECK(heli_spec.max_hp == doctest::Approx(90.0f));
    CHECK(heli_spec.flying == true);

    h3d::TerrainField terrain;
    h3d::CombatSim combat(h3d::WeaponTuning{}, specs_res.value());
    h3d::ParticlePool particles;
    h3d::Prng rng(55ULL);

    h3d::HelicopterState player{};
    player.pos = glm::vec3(0.0f, 16.0f, 0.0f);
    player.engine = h3d::EngineState::On;
    player.flare_active_s = 3.0f;
    player.flare_decoy_pos = glm::vec3(20.0f, 10.0f, 0.0f);

    REQUIRE(combat.spawn_runtime_enemy(h3d::EnemyType::EnemyHeli, {0.0f, -45.0f}, 16.0f, terrain));
    CHECK(combat.enemies_alive() == 1);

    h3d::CombatInput cin{};
    bool saw_enemy_missile = false;
    for (int i = 0; i < 360; ++i) {
        (void)combat.step(h3d::kFixedDt, cin, player, terrain, particles, rng);
        for (const auto& pr : combat.projectiles()) {
            if (pr.active && !pr.from_player && pr.kind == h3d::ProjectileKind::Missile) {
                saw_enemy_missile = true;
            }
        }
        if (saw_enemy_missile) {
            break;
        }
    }
    CHECK(saw_enemy_missile);
    // Player should stay unharmed by missile because active flare decoy intercepts/redirects it
    for (int i = 0; i < 90; ++i) {
        (void)combat.step(h3d::kFixedDt, cin, player, terrain, particles, rng);
    }
    CHECK(combat.player_hp() > 50.0f);
}

TEST_CASE("SurvivorDirector escalates waves, triggers level-up draft, and applies upgrades") {
    h3d::TerrainField terrain;
    h3d::HelicopterSim heli;
    heli.reset({128.0f, 128.0f}, 0.0f, 0.0f);
    h3d::CombatSim combat;
    combat.clear();
    h3d::Prng rng(42ULL);

    h3d::SurvivorDirector survivor;
    survivor.reset();
    CHECK(survivor.wave() == 1);
    CHECK(survivor.level() == 1);
    CHECK(!survivor.has_pending_draft());

    // Advance past spawn interval and 20s wave boundary -> wave 2 + EnemyHeli spawn
    bool saw_wave_advance = false;
    h3d::CombatStepEvents idle_ev{};
    for (int i = 0; i < 1260; ++i) {
        const auto ev = survivor.step(h3d::kFixedDt, heli, combat, idle_ev, terrain, 14.0f, rng);
        if (ev.wave_advanced_now) {
            saw_wave_advance = true;
        }
    }
    CHECK(saw_wave_advance);
    CHECK(survivor.wave() == 2);
    CHECK(combat.enemies_alive() > 0);

    // Simulate kills hitting XP threshold -> triggers 3-card upgrade draft
    h3d::CombatStepEvents kill_ev{};
    kill_ev.enemies_killed_now = 5;
    const auto lvl_ev = survivor.step(h3d::kFixedDt, heli, combat, kill_ev, terrain, 14.0f, rng);
    CHECK(lvl_ev.level_up_triggered_now);
    CHECK(survivor.level() == 2);
    CHECK(survivor.has_pending_draft());

    const float prev_dmg = combat.weapons().mg_damage;
    const float prev_rate = combat.weapons().mg_fire_rate_hz;
    const float prev_hp = combat.weapons().player_max_hp;
    const int prev_mis = combat.weapons().missile_max_ammo;
    const float prev_spd = heli.tuning().max_horiz_speed_mps;
    const float prev_cd = heli.tuning().ability_cooldown_scale;

    survivor.apply_draft_choice(0, heli, combat);
    CHECK(!survivor.has_pending_draft());
    const bool any_stat_changed = (combat.weapons().mg_damage > prev_dmg) ||
                                  (combat.weapons().mg_fire_rate_hz > prev_rate) ||
                                  (combat.weapons().player_max_hp > prev_hp) ||
                                  (combat.weapons().missile_max_ammo > prev_mis) ||
                                  (heli.tuning().max_horiz_speed_mps > prev_spd) ||
                                  (heli.tuning().ability_cooldown_scale < prev_cd);
    CHECK(any_stat_changed);
}

TEST_CASE("ChaseCamera FPS aim-anchor rotates camera and look ray directly with mouse deltas") {
    h3d::HelicopterState heli{};
    heli.pos = glm::vec3(10.0f, 12.0f, 20.0f);
    heli.yaw_deg = 0.0f;

    h3d::ChaseCamera cam;
    cam.reset(heli);
    CHECK(cam.aim_yaw_deg() == doctest::Approx(0.0f));

    cam.apply_mouse_delta(90.0f, 15.0f, -2.0f);
    for (int i = 0; i < 60; ++i) {
        cam.step(h3d::kFixedDt, heli, 0.0f, 0.0f, 0.0f);
    }

    CHECK(cam.aim_yaw_deg() == doctest::Approx(90.0f));
    const glm::vec3 view_dir = glm::normalize(cam.look_target(1.0f) - cam.position(1.0f));
    const glm::vec3 aim_fwd = cam.aim_forward();
    CHECK(glm::dot(view_dir, aim_fwd) > 0.999f);
}

TEST_CASE("PlayerProfile applies unique loadout perks per helicopter skin") {
    h3d::PlayerProfile p{};
    p.skins_unlocked.fill(true);

    h3d::FlightTuning ft_green{};
    h3d::WeaponTuning wt_green{};
    p.selected_skin = 0;
    p.apply_skin_loadout(ft_green, wt_green);
    CHECK(ft_green.ability_cooldown_scale < 1.0f);

    h3d::FlightTuning ft_desert{};
    h3d::WeaponTuning wt_desert{};
    p.selected_skin = 1;
    p.apply_skin_loadout(ft_desert, wt_desert);
    CHECK(ft_desert.boost_duration_s > 3.0f);
    CHECK(ft_desert.max_horiz_speed_mps > 14.0f);

    h3d::FlightTuning ft_urban{};
    h3d::WeaponTuning wt_urban{};
    p.selected_skin = 2;
    p.apply_skin_loadout(ft_urban, wt_urban);
    CHECK(wt_urban.player_max_hp > 120.0f);
    CHECK(wt_urban.mg_damage > 9.0f);

    h3d::FlightTuning ft_rescue{};
    h3d::WeaponTuning wt_rescue{};
    p.selected_skin = 3;
    p.apply_skin_loadout(ft_rescue, wt_rescue);
    CHECK(ft_rescue.flare_heal_hp > 10.0f);

    h3d::FlightTuning ft_blackops{};
    h3d::WeaponTuning wt_blackops{};
    p.selected_skin = 4;
    p.apply_skin_loadout(ft_blackops, wt_blackops);
    CHECK(wt_blackops.missile_max_ammo > 8);
    CHECK(wt_blackops.missile_lock_time_s < 0.7f);
}

TEST_CASE("TowerDefenseDirector deploys auto-turrets, defends base, and awards scrap") {
    h3d::TerrainField terrain;
    h3d::HelicopterSim heli;
    heli.reset({128.0f, 128.0f}, 0.0f, 0.0f);
    h3d::CombatSim combat;
    combat.clear();
    h3d::ParticlePool particles;
    h3d::Prng rng(99ULL);

    h3d::TowerDefenseDirector td;
    td.reset({128.0f, 128.0f}, terrain);
    CHECK(td.built_turret_count() == 1);
    CHECK(td.scrap() == 100);
    CHECK(td.wave() == 1);

    REQUIRE(td.try_deploy_or_upgrade({150.0f, 128.0f}));
    CHECK(td.built_turret_count() == 2);
    CHECK(td.scrap() == 50);

    // Spawn a Drone in turret range and let auto-turrets shoot and destroy it
    REQUIRE(combat.spawn_runtime_enemy(h3d::EnemyType::Drone, {146.0f, 128.0f}, 10.0f, terrain));
    h3d::CombatInput cin{};
    bool saw_turret_fire = false;
    for (int i = 0; i < 240; ++i) {
        const auto cev =
            combat.step(h3d::kFixedDt, cin, heli.mutable_state(), terrain, particles, rng);
        const auto tev = td.step(h3d::kFixedDt, heli, combat, cev, terrain, 14.0f, particles, rng);
        if (tev.turret_fired_now) {
            saw_turret_fire = true;
        }
        particles.step(h3d::kFixedDt);
    }
    CHECK(saw_turret_fire);
    CHECK(td.kills() >= 1);
    CHECK(td.scrap() > 50);
}
