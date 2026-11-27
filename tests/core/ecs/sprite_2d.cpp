#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <flecs.h>

#include "core/ecs/components.hpp"
#include "core/ecs/entities/2d/sprite_2d/sprite_2d.hpp"
#include "core/ecs/entities/2d/sprite_2d/sprite_playback.hpp"
#include "core/ecs/entity_registry.hpp"
#include "core/ecs/world_context.hpp"
#include "core/resource/atx/atmo_format.hpp"
#include "server/rendering/rendering_server.hpp"

using atmo::core::components::SpriteAnimations;
using atmo::core::components::SpritePlayback;
using atmo::core::ecs::EntityRegistry;
using atmo::core::ecs::entities::Entity;
using atmo::core::ecs::entities::Sprite2d;
using atmo::image::extension::AtmoFormat;
using atmo::image::extension::LoopMode;
using atmo::server::rendering::RenderingServer;

namespace
{
    constexpr float FPS = 8.0f;
    constexpr float ONE_FRAME = 0.125f;

    std::vector<int> Play(int frame_count, LoopMode loop, std::size_t steps)
    {
        SpritePlayback playback;
        std::vector<int> frames{ playback.frame };
        for (std::size_t i = 0; i < steps; ++i) {
            playback.advance(frame_count, 1.0f, loop);
            frames.push_back(playback.frame);
        }
        return frames;
    }

    // "idle" loops on 2 frames, "attack" plays once on 3 frames
    std::string SaveImage()
    {
        AtmoFormat image;
        image.reset(4, 2);
        REQUIRE(image.renameAnimation("default", "idle"));
        image.setFrameNumber(2);
        REQUIRE(image.setAnimationPlayback("idle", FPS, LoopMode::Loop));
        REQUIRE(image.addAnimation("attack"));
        REQUIRE(image.selectAnimation("attack"));
        image.setFrameNumber(3);
        REQUIRE(image.setAnimationPlayback("attack", FPS, LoopMode::Once));

        std::string path = (std::filesystem::temp_directory_path() / "atmo_sprite_2d_test.atx").string();
        REQUIRE(image.save(path));
        return path;
    }

    class SpriteWorld
    {
    public:
        explicit SpriteWorld(bool editor = false) : m_path(SaveImage())
        {
            REQUIRE(RenderingServer::Instance().init({ .platform = atmo::server::rendering::PlatformKind::Null, .render_thread = false }));
            m_world = std::make_unique<flecs::world>();
            m_world->init_builtin_components();
            atmo::core::components::register_core_components(*m_world);
            m_world->set<atmo::core::components::WorldContext>({ .is_editor_isolated = editor });
            Entity::RegisterSystems(m_world.get());
            Sprite2d::RegisterSystems(m_world.get());

            m_sprite = EntityRegistry::CreateIn<Sprite2d>(m_world.get(), "Entity::Entity2d::Sprite2d");
            REQUIRE(m_sprite);
            m_sprite->setTexturePath(m_path);
        }

        SpriteWorld(const SpriteWorld &) = delete;
        SpriteWorld &operator=(const SpriteWorld &) = delete;

        ~SpriteWorld()
        {
            m_sprite.reset();
            m_world.reset();
            RenderingServer::Instance().shutdown();
            std::filesystem::remove(m_path);
        }

        Sprite2d &sprite()
        {
            return *m_sprite;
        }

        void tick(float delta_time = ONE_FRAME)
        {
            m_world->progress(delta_time);
        }

    private:
        std::string m_path;
        std::unique_ptr<flecs::world> m_world;
        std::shared_ptr<Sprite2d> m_sprite;
    };
} // namespace

TEST_CASE("each loop mode orders the frames its own way", "[sprite]")
{
    REQUIRE(Play(3, LoopMode::Once, 4) == std::vector<int>{ 0, 1, 2, 2, 2 });
    REQUIRE(Play(3, LoopMode::Loop, 4) == std::vector<int>{ 0, 1, 2, 0, 1 });
    REQUIRE(Play(3, LoopMode::PingPong, 6) == std::vector<int>{ 0, 1, 2, 1, 0, 1, 2 });
    REQUIRE(Play(2, LoopMode::PingPong, 3) == std::vector<int>{ 0, 1, 0, 1 });
    for (LoopMode loop : { LoopMode::Once, LoopMode::Loop, LoopMode::PingPong }) REQUIRE(Play(1, loop, 2) == std::vector<int>{ 0, 0, 0 });
}

TEST_CASE("the last frame of an animation that plays once is shown entirely before it finishes", "[sprite]")
{
    SpritePlayback playback;
    REQUIRE_FALSE(playback.advance(2, 1.0f, LoopMode::Once));
    REQUIRE_FALSE(playback.advance(2, 0.5f, LoopMode::Once));
    REQUIRE_FALSE(playback.finished);
    REQUIRE(playback.advance(2, 0.5f, LoopMode::Once));
    REQUIRE(playback.finished);
    REQUIRE_FALSE(playback.advance(2, 1.0f, LoopMode::Once));
}

TEST_CASE("slow games skip frames, and time never goes back", "[sprite]")
{
    for (const auto &[loop, frame] : { std::pair{ LoopMode::Once, 2 }, std::pair{ LoopMode::Loop, 1 }, std::pair{ LoopMode::PingPong, 1 } }) {
        SpritePlayback playback;
        playback.advance(3, 7.0f, loop);
        REQUIRE(playback.frame == frame);
    }

    SpritePlayback playback;
    playback.advance(3, 1e30f, LoopMode::PingPong);
    REQUIRE(playback.frame >= 0);
    REQUIRE(playback.frame < 3);

    const int frame = playback.frame;
    playback.advance(3, -5.0f, LoopMode::Loop);
    REQUIRE(playback.frame == frame);
}

TEST_CASE("a sprite plays its first animation by itself", "[sprite]")
{
    SpriteWorld world;
    Sprite2d &sprite = world.sprite();
    REQUIRE(sprite.getTextureSize().x == 4.0f);
    REQUIRE(sprite.getTextureSize().y == 2.0f);
    REQUIRE(sprite.getAnimations() == std::vector<std::string>{ "idle", "attack" });
    REQUIRE(sprite.getAnimation() == "idle");

    world.tick();
    REQUIRE(sprite.isPlaying());
    REQUIRE(sprite.getFrame() == 1);
    world.tick();
    REQUIRE(sprite.getFrame() == 0);
}

TEST_CASE("a sprite without autoplay waits for play", "[sprite]")
{
    SpriteWorld world;
    Sprite2d &sprite = world.sprite();
    sprite.getComponentMutable<atmo::core::components::Sprite2d>().autoplay = false;

    world.tick();
    REQUIRE_FALSE(sprite.isPlaying());
    REQUIRE(sprite.getFrame() == 0);

    REQUIRE(sprite.play());
    world.tick();
    REQUIRE(sprite.getFrame() == 1);
}

TEST_CASE("an animation that plays once stays on its last frame and tells it has finished", "[sprite]")
{
    SpriteWorld world;
    Sprite2d &sprite = world.sprite();
    int finished = 0;
    sprite.getSignal<>("animation_finished").connect([&finished]() { ++finished; });

    // Called every frame, as a script would do
    for (int i = 0; i < 2; ++i) {
        REQUIRE(sprite.play("attack"));
        REQUIRE(sprite.getFrame() == i);
        world.tick();
    }
    REQUIRE(sprite.getFrame() == 2);
    REQUIRE_FALSE(sprite.isFinished());

    world.tick();
    world.tick();
    REQUIRE(finished == 1);
    REQUIRE(sprite.isFinished());
    REQUIRE_FALSE(sprite.isPlaying());
    REQUIRE(sprite.getFrame() == 2);

    REQUIRE(sprite.play("attack"));
    REQUIRE(sprite.getFrame() == 0);
    REQUIRE(sprite.isPlaying());

    REQUIRE_FALSE(sprite.play("missing"));
    REQUIRE(sprite.getAnimation() == "attack");
}

TEST_CASE("a sprite can be paused, resumed, stopped and moved to a frame", "[sprite]")
{
    SpriteWorld world;
    Sprite2d &sprite = world.sprite();
    world.tick();

    sprite.pause();
    world.tick();
    REQUIRE(sprite.getFrame() == 1);

    REQUIRE(sprite.play());
    REQUIRE(sprite.getFrame() == 1);

    sprite.stop();
    world.tick();
    REQUIRE(sprite.getFrame() == 0);

    sprite.setFrame(50);
    REQUIRE(sprite.getFrame() == 1);
    sprite.setFrame(-1);
    REQUIRE(sprite.getFrame() == 0);
}

TEST_CASE("the fields of a sprite replace the settings of its file", "[sprite]")
{
    SpriteWorld world;
    Sprite2d &sprite = world.sprite();
    auto &fields = sprite.getComponentMutable<atmo::core::components::Sprite2d>();

    SECTION("animation and loop")
    {
        fields.animation = "attack";
        fields.animations.entries["attack"].loop = LoopMode::Loop;
        for (int i = 0; i < 3; ++i) world.tick();
        REQUIRE(sprite.getAnimation() == "attack");
        REQUIRE(sprite.getFrame() == 0);
        REQUIRE_FALSE(sprite.isFinished());
    }

    SECTION("speed")
    {
        fields.animations.entries["idle"].fps = FPS * 2.0f;
        fields.speed_scale = 0.25f;
        world.tick();
        REQUIRE(sprite.getFrame() == 0);
        world.tick();
        REQUIRE(sprite.getFrame() == 1);
    }

    SECTION("only the animation that has settings")
    {
        fields.animations.entries["idle"].fps = FPS / 2.0f;
        fields.animations.entries["missing"].fps = FPS;
        world.tick();
        REQUIRE(sprite.getFrame() == 0);

        REQUIRE(sprite.play("attack"));
        world.tick();
        REQUIRE(sprite.getFrame() == 1);
    }

    SECTION("an unknown animation changes nothing")
    {
        fields.animation = "attack";
        world.tick();
        fields.animation = "missing";
        world.tick();
        REQUIRE(sprite.getAnimation() == "attack");
        REQUIRE(sprite.getFrame() == 2);
    }
}

TEST_CASE("a sprite only keeps the settings that are not those of its file", "[sprite]")
{
    const atmo::core::resource::SpriteAnimation file{ .name = "attack", .fps = FPS, .loop = LoopMode::Once };
    SpriteAnimations animations;
    REQUIRE(animations.fps(file) == FPS);
    REQUIRE(animations.loop(file) == LoopMode::Once);

    animations.set(file, { .fps = 20.0f, .loop = LoopMode::Once });
    REQUIRE(animations.fps(file) == 20.0f);
    REQUIRE_FALSE(animations.get("attack").loop);

    animations.set(file, { .fps = FPS, .loop = LoopMode::Loop });
    REQUIRE(animations.loop(file) == LoopMode::Loop);
    REQUIRE_FALSE(animations.get("attack").fps);

    animations.set(file, { .fps = FPS });
    REQUIRE(animations.entries.empty());
}

TEST_CASE("the settings of the animations are saved with a sprite", "[sprite]")
{
    atmo::core::components::Sprite2d sprite;
    REQUIRE_FALSE(glz::read_json(sprite, R"({"animations":{"attack":{"fps":20,"loop":"once"},"run":{"loop":"ping_pong"}}})"));
    REQUIRE(sprite.animations.get("attack").fps == 20.0f);
    REQUIRE(sprite.animations.get("attack").loop == LoopMode::Once);
    REQUIRE_FALSE(sprite.animations.get("run").fps);
    REQUIRE(sprite.animations.get("run").loop == LoopMode::PingPong);

    const std::string json = glz::write_json(sprite).value_or("");
    REQUIRE(json.contains(R"("animations":{"attack":{"fps":20,"loop":"once"},"run":{"loop":"ping_pong"}})"));

    REQUIRE_FALSE(glz::read_json(sprite, R"({"animations":{"run":{"fps":6}}})"));
    REQUIRE(sprite.animations.entries.size() == 1);
    REQUIRE_FALSE(sprite.animations.get("run").loop);
}

TEST_CASE("a sprite doesn't move in the scene editor", "[sprite]")
{
    SpriteWorld world(true);
    world.sprite().getComponentMutable<atmo::core::components::Sprite2d>().animation = "attack";
    world.tick();
    world.tick();
    REQUIRE(world.sprite().getAnimation() == "attack");
    REQUIRE(world.sprite().getFrame() == 0);
}
