#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "SDL3/SDL_surface.h"

#include "core/resource/atx/atmo_format.hpp"
#include "core/resource/atx/sprite_sheet.hpp"

using namespace atmo::image::extension;
using atmo::core::types::Color;

namespace
{
    const Color red{ 1.0f, 0.0f, 0.0f, 1.0f };
    const Color green{ 0.0f, 1.0f, 0.0f, 1.0f };

    void Fill(AtmoFormat &image, const Color &color)
    {
        for (auto &row : image.currentFrame()->frame)
            for (auto &pixel : row) pixel = color;
    }

    std::uint32_t ReadUint32(const std::string &bytes, std::size_t offset)
    {
        Reader reader(std::string_view(bytes).substr(offset));
        return reader.pod<std::uint32_t>();
    }

    // The example of the layout in atmo_format.hpp
    AtmoFormat MakeCharacter()
    {
        AtmoFormat image;
        image.reset(32, 32);
        REQUIRE(image.renameAnimation("default", "idle"));
        image.renameLayer("Layer 1", "outline");
        image.addLayer("body");
        image.setFrameNumber(10);
        REQUIRE(image.setAnimationPlayback("idle", 8.0f, LoopMode::Loop));

        REQUIRE(image.addAnimation("run"));
        REQUIRE(image.selectAnimation("run"));
        image.renameLayer("Layer 1", "body");
        image.setFrameNumber(16);
        REQUIRE(image.setAnimationPlayback("run", 12.0f, LoopMode::PingPong));
        return image;
    }
} // namespace

TEST_CASE("atx animations have their own layers and number of frames", "[resource][atx]")
{
    AtmoFormat image = MakeCharacter();

    REQUIRE(image.animations().size() == 2);
    REQUIRE(image.frameCount() == 16);
    REQUIRE(image.layerNames() == std::vector<std::string>{ "body" });

    image.addFrame();
    image.addLayer("shadow");
    REQUIRE(image.findAnimation("run")->frame_nb == 17);
    REQUIRE(image.findAnimation("idle")->frame_nb == 10);

    REQUIRE(image.selectAnimation("idle"));
    REQUIRE(image.frameCount() == 10);
    REQUIRE(image.layerNames() == std::vector<std::string>{ "outline", "body" });
}

TEST_CASE("atx files are read back as they were written", "[resource][atx]")
{
    AtmoFormat image = MakeCharacter();
    image.selectFrame(3);
    Fill(image, Color(std::uint8_t{ 1 }, std::uint8_t{ 127 }, std::uint8_t{ 254 }, std::uint8_t{ 200 }));
    REQUIRE(image.selectAnimation("idle"));
    image.setLayerVisible("body", false);

    const std::string bytes = image.serialize();
    AtmoFormat loaded = AtmoFormat::Parse(bytes);

    REQUIRE(loaded.width() == 32);
    REQUIRE(loaded.height() == 32);
    REQUIRE(loaded.animations().size() == 2);

    const Animation &idle = loaded.animations()[0];
    REQUIRE(idle.name == "idle");
    REQUIRE(idle.fps == 8.0f);
    REQUIRE(idle.loop == LoopMode::Loop);
    REQUIRE(idle.frame_nb == 10);
    REQUIRE(idle.layer_list.size() == 2);
    REQUIRE(idle.layer_list[0].visible);
    REQUIRE_FALSE(idle.layer_list[1].visible);

    const Animation &run = loaded.animations()[1];
    REQUIRE(run.name == "run");
    REQUIRE(run.loop == LoopMode::PingPong);
    REQUIRE(run.layer_list[0].frame_list.size() == 16);
    REQUIRE(ToRgba8(run.layer_list[0].frame_list[3].frame[31][31]) == std::array<std::uint8_t, 4>{ 1, 127, 254, 200 });

    REQUIRE(loaded.serialize() == bytes);
}

TEST_CASE("atx files match the documented layout", "[resource][atx]")
{
    const std::string bytes = MakeCharacter().serialize();

    REQUIRE(bytes.size() == 147583);
    REQUIRE(ReadUint32(bytes, 8) == VERSION);
    REQUIRE(bytes.substr(12, 4) == "HEAD");
    REQUIRE(ReadUint32(bytes, 24) == 32);
    REQUIRE(bytes.substr(32, 4) == "ANIM");
    REQUIRE(ReadUint32(bytes, 36) == 81962);
    REQUIRE(bytes.substr(48, 4) == "idle");
    REQUIRE(ReadUint32(bytes, 57) == 10);
    REQUIRE(ReadUint32(bytes, 61) == 2);
    REQUIRE(bytes.substr(69, 7) == "outline");
    REQUIRE(bytes.substr(41041, 4) == "body");
    REQUIRE(bytes.substr(82006, 4) == "ANIM");
    REQUIRE(ReadUint32(bytes, 82010) == 65565);
    REQUIRE(ReadUint32(bytes, 82030) == 16);
}

TEST_CASE("every 8-bit color survives an atx file", "[resource][atx]")
{
    for (int value = 0; value < 256; ++value) {
        const float component = static_cast<float>(value) / 255.0f;
        REQUIRE(ToRgba8(Color(component, component, component, component))[0] == value);
    }
    REQUIRE(ToRgba8(Color(-1.0f, 2.0f, 0.0f, 1.0f)) == std::array<std::uint8_t, 4>{ 0, 255, 0, 255 });
}

TEST_CASE("unknown atx chunks are skipped", "[resource][atx]")
{
    AtmoFormat image;
    image.reset(2, 2);

    Writer extra;
    extra.string("from a newer editor");
    Writer unknown;
    unknown.chunk("ZZZZ", extra);

    REQUIRE(AtmoFormat::Parse(image.serialize() + unknown.data()).animations().size() == 1);
}

TEST_CASE("malformed atx files are rejected", "[resource][atx]")
{
    AtmoFormat image;
    image.reset(2, 2);
    const std::string bytes = image.serialize();

    REQUIRE_THROWS_AS(AtmoFormat::Parse(""), std::runtime_error);
    REQUIRE_THROWS_AS(AtmoFormat::Parse("not an atmo image"), std::runtime_error);

    constexpr std::size_t head_end = 32;
    for (std::size_t size = 0; size < bytes.size(); ++size) {
        if (size != head_end)
            REQUIRE_THROWS_AS(AtmoFormat::Parse(bytes.substr(0, size)), std::runtime_error);
    }

    std::string newer = bytes;
    newer[8] = static_cast<char>(VERSION + 1);
    REQUIRE_THROWS_AS(AtmoFormat::Parse(newer), std::runtime_error);

    std::string empty_frames = bytes;
    empty_frames[24] = 0;
    REQUIRE_THROWS_AS(AtmoFormat::Parse(empty_frames), std::runtime_error);
}

TEST_CASE("atx animation names stay unique and one animation always remains", "[resource][atx]")
{
    AtmoFormat image = MakeCharacter();

    REQUIRE_FALSE(image.addAnimation("idle"));
    REQUIRE_FALSE(image.addAnimation(""));
    REQUIRE_FALSE(image.renameAnimation("run", "idle"));
    REQUIRE_FALSE(image.selectAnimation("missing"));
    REQUIRE_FALSE(image.setAnimationPlayback("run", 0.0f, LoopMode::Once));

    REQUIRE(image.currentAnimationIndex() == 1);
    REQUIRE(image.removeAnimation("idle"));
    REQUIRE(image.currentAnimationIndex() == 0);
    REQUIRE(image.frameCount() == 16);
    REQUIRE_FALSE(image.removeAnimation("run"));
}

TEST_CASE("appended animations share the largest frame size, padded around their center", "[resource][atx]")
{
    AtmoFormat tall;
    tall.reset(2, 4);
    REQUIRE(tall.renameAnimation("default", "run"));
    Fill(tall, red);

    AtmoFormat wide;
    wide.reset(5, 1);
    REQUIRE(wide.renameAnimation("default", "run"));
    Fill(wide, green);
    REQUIRE(wide.addAnimation("jump"));

    REQUIRE(tall.appendAnimations(wide) == std::vector<std::string>{ "run_2", "jump" });
    REQUIRE(tall.width() == 5);
    REQUIRE(tall.height() == 4);
    REQUIRE(tall.currentAnimationIndex() == 0);

    // 2 -> 5 wide: 1 column on the left, 2 on the right
    const auto &run = tall.findAnimation("run")->layer_list[0].frame_list[0].frame;
    REQUIRE(run.size() == 4);
    for (const auto &row : run) {
        REQUIRE(row.size() == 5);
        REQUIRE(ToRgba8(row[0]) == ToRgba8(Color::TRANSPARENT_COL));
        REQUIRE(ToRgba8(row[1]) == ToRgba8(red));
        REQUIRE(ToRgba8(row[2]) == ToRgba8(red));
        REQUIRE(ToRgba8(row[3]) == ToRgba8(Color::TRANSPARENT_COL));
    }

    // 1 -> 4 high: 1 row on the top, 2 on the bottom
    const auto &run_2 = tall.findAnimation("run_2")->layer_list[0].frame_list[0].frame;
    REQUIRE(run_2.size() == 4);
    for (std::size_t y = 0; y < run_2.size(); y++) REQUIRE(ToRgba8(run_2[y][4]) == ToRgba8(y == 1 ? green : Color::TRANSPARENT_COL));

    REQUIRE(AtmoFormat::Parse(tall.serialize()).animations().size() == 3);
}

TEST_CASE("renderAnimation leaves hidden layers out", "[resource][atx]")
{
    AtmoFormat image;
    image.reset(1, 1);
    Fill(image, red);
    image.addLayer("below");
    image.selectLayer("below");
    Fill(image, green);

    REQUIRE(ToRgba8(image.renderAnimation(image.animations()[0])[0].frame[0][0]) == ToRgba8(red));
    image.setLayerVisible("Layer 1", false);
    REQUIRE(ToRgba8(image.renderAnimation(image.animations()[0])[0].frame[0][0]) == ToRgba8(green));
}

TEST_CASE("renderFrame renders any frame without selecting it", "[resource][atx]")
{
    AtmoFormat image;
    image.reset(1, 1);
    image.setFrameNumber(2);
    Fill(image, red);
    image.selectFrame(1);
    Fill(image, green);
    image.selectFrame(0);

    REQUIRE(ToRgba8(image.renderFrame(1).frame[0][0]) == ToRgba8(green));
    REQUIRE(ToRgba8(image.renderFrame(0).frame[0][0]) == ToRgba8(red));
    REQUIRE(image.renderFrame(2).frame[0][0].a == 0.0f);
    REQUIRE(image.currentFrameIndex() == 0);
}

TEST_CASE("sprite sheets are sliced left to right then top to bottom", "[resource][atx]")
{
    constexpr int columns = 3;
    constexpr int rows = 2;
    constexpr int frame_width = 4;
    constexpr int frame_height = 2;

    SDL_Surface *sheet = SDL_CreateSurface(columns * frame_width, rows * frame_height, SDL_PIXELFORMAT_RGBA32);
    REQUIRE(sheet);
    for (int y = 0; y < sheet->h; ++y)
        for (int x = 0; x < sheet->w; ++x) {
            auto *px = static_cast<std::uint8_t *>(sheet->pixels) + (y * sheet->pitch) + (x * 4);
            px[0] = static_cast<std::uint8_t>(x);
            px[1] = static_cast<std::uint8_t>(y);
            px[2] = 0;
            px[3] = 255;
        }

    const SheetGrid grid{ .frame_size = { frame_width, frame_height } };
    const AtmoFormat image = SliceSpriteSheet(*sheet, grid, 5);
    REQUIRE(image.width() == frame_width);
    REQUIRE(image.height() == frame_height);
    REQUIRE(image.animations().size() == 1);

    const Animation &animation = image.animations()[0];
    REQUIRE(animation.frame_nb == 5);
    REQUIRE(animation.layer_list.size() == 1);

    const auto &frame = animation.layer_list[0].frame_list[4].frame;
    REQUIRE(ToRgba8(frame[0][0]) == std::array<std::uint8_t, 4>{ 4, 2, 0, 255 });
    REQUIRE(ToRgba8(frame[1][3]) == std::array<std::uint8_t, 4>{ 7, 3, 0, 255 });

    REQUIRE_THROWS_AS(SliceSpriteSheet(*sheet, grid, 7), std::invalid_argument);
    REQUIRE_THROWS_AS(SliceSpriteSheet(*sheet, grid, 0), std::invalid_argument);
    REQUIRE_THROWS_AS(SliceSpriteSheet(*sheet, { .frame_size = { 0, frame_height } }, 1), std::invalid_argument);
    REQUIRE_THROWS_AS(SliceSpriteSheet(*sheet, { .frame_size = { sheet->w + 1, frame_height } }, 1), std::invalid_argument);
    REQUIRE_THROWS_AS(SliceSpriteSheet(*sheet, { .frame_size = { frame_width, frame_height }, .margin = { -1, 0 } }, 1), std::invalid_argument);

    const SheetGrid spaced_grid{ .frame_size = { 2, 2 }, .margin = { 1, 1 }, .spacing = { 2, 2 } };
    const AtmoFormat spaced = SliceSpriteSheet(*sheet, spaced_grid, 3);
    const auto &spaced_frames = spaced.animations()[0].layer_list[0].frame_list;
    REQUIRE(ToRgba8(spaced_frames[0].frame[0][0]) == std::array<std::uint8_t, 4>{ 1, 1, 0, 255 });
    REQUIRE(ToRgba8(spaced_frames[2].frame[1][1]) == std::array<std::uint8_t, 4>{ 10, 2, 0, 255 });
    REQUIRE_THROWS_AS(SliceSpriteSheet(*sheet, spaced_grid, 4), std::invalid_argument);

    SDL_DestroySurface(sheet);
}

TEST_CASE("a sheet only has the sprites that fit entirely in it", "[resource][atx]")
{
    using Cells = std::vector<atmo::core::types::Vector2i>;
    const auto cells = [](const atmo::core::types::Vector2i &size, const SheetGrid &grid) {
        Cells corners;
        for (const auto &cell : SheetCells(size, grid)) corners.push_back(cell);
        return corners;
    };
    const auto same = [](const Cells &a, const Cells &b) {
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](auto l, auto r) { return l.x == r.x && l.y == r.y; });
    };

    REQUIRE(same(cells({ 8, 4 }, { .frame_size = { 4, 4 } }), Cells{ { 0, 0 }, { 4, 0 } }));
    REQUIRE(same(cells({ 9, 4 }, { .frame_size = { 4, 4 } }), Cells{ { 0, 0 }, { 4, 0 } }));
    REQUIRE(same(cells({ 10, 6 }, { .frame_size = { 4, 4 }, .margin = { 1, 1 }, .spacing = { 2, 2 } }), Cells{ { 1, 1 } }));
    REQUIRE(same(cells({ 11, 6 }, { .frame_size = { 4, 4 }, .margin = { 1, 1 }, .spacing = { 2, 2 } }), Cells{ { 1, 1 }, { 7, 1 } }));
    REQUIRE(same(cells({ 8, 8 }, { .frame_size = { 4, 4 } }), Cells{ { 0, 0 }, { 4, 0 }, { 0, 4 }, { 4, 4 } }));
    REQUIRE(cells({ 3, 4 }, { .frame_size = { 4, 4 } }).empty());
    REQUIRE(cells({ 8, 4 }, { .frame_size = { 0, 4 } }).empty());
    REQUIRE(cells({ 8, 4 }, { .frame_size = { 4, 4 }, .spacing = { -1, 0 } }).empty());
}

TEST_CASE("a row or a column of squares is guessed as square sprites", "[resource][atx]")
{
    const auto guess = [](int w, int h) {
        const auto size = GuessFrameSize({ w, h });
        return std::array<int, 2>{ size.x, size.y };
    };
    REQUIRE(guess(256, 64) == std::array<int, 2>{ 64, 64 });
    REQUIRE(guess(32, 128) == std::array<int, 2>{ 32, 32 });
    REQUIRE(guess(100, 64) == std::array<int, 2>{ 100, 64 });
    REQUIRE(guess(64, 64) == std::array<int, 2>{ 64, 64 });
    REQUIRE(guess(0, 0) == std::array<int, 2>{ 0, 0 });
}

TEST_CASE("atx files can be saved and loaded from the disk", "[resource][atx]")
{
    const auto path = (std::filesystem::temp_directory_path() / "atmo_format_test.atx").string();
    const AtmoFormat image = MakeCharacter();
    REQUIRE(image.save(path));

    AtmoFormat loaded;
    REQUIRE(loaded.load(path));
    REQUIRE(loaded.serialize() == image.serialize());

    std::filesystem::remove(path);
    REQUIRE_FALSE(loaded.load(path));
    REQUIRE(loaded.animations().size() == 2);
}
