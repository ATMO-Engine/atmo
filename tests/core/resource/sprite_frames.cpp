#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <utility>

#include <catch2/catch_test_macros.hpp>

#include "SDL3/SDL_surface.h"
#include "core/resource/resource_manager.hpp"
#include "core/resource/sprite_frames.hpp"
#include "server/rendering/rendering_server.hpp"

using namespace atmo::core::resource;
using namespace atmo::image::extension;
using atmo::core::types::Color;
using atmo::server::rendering::Rect2;
using atmo::server::rendering::RenderingServer;

namespace
{
    using Rgba = std::array<std::uint8_t, 4>;

    // Each frame is filled with a red of its own: 1, 2, 3...
    AtmoFormat MakeImage(int width, int height, int idle_frames, int run_frames)
    {
        AtmoFormat image;
        image.reset(static_cast<std::uint16_t>(width), static_cast<std::uint16_t>(height));
        REQUIRE(image.renameAnimation("default", "idle"));
        REQUIRE(image.addAnimation("run"));

        std::uint8_t red = 0;
        for (const auto &[name, count] : { std::pair{ "idle", idle_frames }, std::pair{ "run", run_frames } }) {
            REQUIRE(image.selectAnimation(name));
            image.setFrameNumber(static_cast<std::uint8_t>(count));
            for (int f = 0; f < count; ++f) {
                image.selectFrame(static_cast<std::uint8_t>(f));
                ++red;
                for (auto &row : image.currentFrame()->frame)
                    for (auto &pixel : row) pixel = Color(red, std::uint8_t{ 0 }, std::uint8_t{ 0 }, std::uint8_t{ 255 });
            }
        }
        return image;
    }

    Rgba PixelAt(const SpriteAtlas &atlas, int x, int y)
    {
        const std::size_t offset = ((static_cast<std::size_t>(y) * static_cast<std::size_t>(atlas.size.x)) + static_cast<std::size_t>(x)) * 4;
        Rgba pixel{};
        for (std::size_t i = 0; i < pixel.size(); ++i) pixel[i] = std::to_integer<std::uint8_t>(atlas.pixels[offset + i]);
        return pixel;
    }
} // namespace

TEST_CASE("every frame of every animation is in the atlas, with its edges repeated", "[resource][atx]")
{
    const SpriteAtlas atlas = SpriteFrames::PackAtlas(MakeImage(4, 2, 2, 3));

    REQUIRE(atlas.pixels.size() == static_cast<std::size_t>(atlas.size.x) * static_cast<std::size_t>(atlas.size.y) * 4);
    REQUIRE(atlas.animations.size() == 2);
    REQUIRE(atlas.animations[0].name == "idle");
    REQUIRE(atlas.animations[0].frames.size() == 2);
    REQUIRE(atlas.animations[1].name == "run");
    REQUIRE(atlas.animations[1].frames.size() == 3);

    std::uint8_t red = 0;
    for (const auto &animation : atlas.animations) {
        for (const Rect2 &region : animation.frames) {
            ++red;
            REQUIRE(region.size.x == 4.0f);
            REQUIRE(region.size.y == 2.0f);
            const int left = static_cast<int>(region.position.x);
            const int top = static_cast<int>(region.position.y);
            for (int y = top - 1; y <= top + 2; ++y)
                for (int x = left - 1; x <= left + 4; ++x) REQUIRE(PixelAt(atlas, x, y) == Rgba{ red, 0, 0, 255 });
        }
    }
}

TEST_CASE("the atlas stays within the maximum size", "[resource][atx]")
{
    // With its border, a frame takes 6x4 pixels
    const AtmoFormat image = MakeImage(4, 2, 5, 5);

    const SpriteAtlas tight = SpriteFrames::PackAtlas(image, 18);
    REQUIRE(tight.size.x <= 18);
    REQUIRE(tight.size.y <= 18);

    REQUIRE_THROWS_AS(SpriteFrames::PackAtlas(image, 12), std::runtime_error);
    REQUIRE_THROWS_AS(SpriteFrames::PackAtlas(image, 3), std::runtime_error);
}

TEST_CASE("animations without frames are left out of the atlas", "[resource][atx]")
{
    const SpriteAtlas atlas = SpriteFrames::PackAtlas(MakeImage(4, 2, 0, 1));
    REQUIRE(atlas.animations.size() == 1);
    REQUIRE(atlas.animations[0].name == "run");

    REQUIRE_THROWS_AS(SpriteFrames::PackAtlas(MakeImage(4, 2, 0, 0)), std::runtime_error);
}

TEST_CASE("a frame that is alone covers the whole atlas", "[resource][atx]")
{
    const SpriteAtlas atlas = SpriteFrames::PackAtlas(MakeImage(4, 2, 0, 1));
    REQUIRE(atlas.size.x == 4);
    REQUIRE(atlas.size.y == 2);

    const Rect2 &region = atlas.animations[0].frames[0];
    REQUIRE(region.position.x == 0.0f);
    REQUIRE(region.position.y == 0.0f);
    REQUIRE(region.size.x == 4.0f);
    REQUIRE(region.size.y == 2.0f);
}

TEST_CASE("an image is one animation of one frame", "[resource][atx]")
{
    auto &server = RenderingServer::Instance();
    REQUIRE(server.init({ .platform = atmo::server::rendering::PlatformKind::Null, .render_thread = false }));

    const auto path = (std::filesystem::temp_directory_path() / "atmo_sprite_frames_test.bmp").string();
    SDL_Surface *surface = SDL_CreateSurface(6, 3, SDL_PIXELFORMAT_RGBA32);
    REQUIRE(surface);
    REQUIRE(SDL_SaveBMP(surface, path.c_str()));
    SDL_DestroySurface(surface);
    {
        auto &resources = ResourceManager::GetInstance();
        auto frames = resources.getResource<SpriteFrames>(path);
        REQUIRE(frames);
        REQUIRE(frames->texture() == resources.getResource<Texture2d>(path));
        REQUIRE(frames->frameSize().x == 6);
        REQUIRE(frames->frameSize().y == 3);
        REQUIRE(frames->animations().size() == 1);
        REQUIRE(frames->animations()[0].name == DEFAULT_ANIMATION_NAME);
        REQUIRE(frames->animations()[0].frames.size() == 1);

        const Rect2 &region = frames->animations()[0].frames[0];
        REQUIRE(region.position.x == 0.0f);
        REQUIRE(region.position.y == 0.0f);
        REQUIRE(region.size.x == 6.0f);
        REQUIRE(region.size.y == 3.0f);
    }

    std::filesystem::remove(path);
    server.shutdown();
}

TEST_CASE("the resource manager loads .atx files", "[resource][atx]")
{
    auto &server = RenderingServer::Instance();
    REQUIRE(server.init({ .platform = atmo::server::rendering::PlatformKind::Null, .render_thread = false }));

    const auto path = (std::filesystem::temp_directory_path() / "atmo_sprite_frames_test.atx").string();
    REQUIRE(MakeImage(4, 2, 2, 3).save(path));
    {
        auto frames = ResourceManager::GetInstance().getResource<SpriteFrames>(path);
        REQUIRE(frames);
        REQUIRE(frames->texture());
        REQUIRE(frames->texture()->rid().isValid());
        REQUIRE(frames->frameSize().x == 4);
        REQUIRE(frames->frameSize().y == 2);
        REQUIRE(frames->findAnimation("run")->frames.size() == 3);
        REQUIRE(frames->findAnimation("missing") == nullptr);
        REQUIRE(ResourceManager::GetInstance().getResource<SpriteFrames>(path) == frames);
    }

    std::ofstream(path, std::ios::trunc) << "not an atmo image";
    REQUIRE_THROWS_AS(ResourceManager::GetInstance().getResource<SpriteFrames>(path), Resource<SpriteFrames>::LoadException);

    std::filesystem::remove(path);
    server.shutdown();
}
