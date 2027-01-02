#include <catch2/catch_test_macros.hpp>

#include "common/utils.hpp"

TEST_CASE("GlobMatch", "[utils]")
{
    REQUIRE(atmo::common::Utils::GlobMatch("readme.txt", "readme.txt"));
    REQUIRE(atmo::common::Utils::GlobMatch("readme.???", "readme.txt"));
    REQUIRE(atmo::common::Utils::GlobMatch("*.txt", "readme.txt"));
    REQUIRE(atmo::common::Utils::GlobMatch("src/**/main.*", "src/core/main.cpp"));
    REQUIRE(atmo::common::Utils::GlobMatch("", ""));
    REQUIRE(atmo::common::Utils::GlobMatch("*", ""));

    REQUIRE_FALSE(atmo::common::Utils::GlobMatch("", "readme.txt"));
    REQUIRE_FALSE(atmo::common::Utils::GlobMatch("readme.???", "readme.md"));
    REQUIRE_FALSE(atmo::common::Utils::GlobMatch("*.txt", "readme.cpp"));
    REQUIRE_FALSE(atmo::common::Utils::GlobMatch("src/**/main.*", "src/core/app.cpp"));
}

TEST_CASE("LowercaseExtension", "[utils]")
{
    using atmo::common::Utils;

    REQUIRE(Utils::LowercaseExtension("a.png") == ".png");
    REQUIRE(Utils::LowercaseExtension("A.PNG") == ".png");
    REQUIRE(Utils::LowercaseExtension("Sprite.JpEg") == ".jpeg");
    REQUIRE(Utils::LowercaseExtension("sprite").empty());
    REQUIRE(Utils::LowercaseExtension("my.project/sprite").empty());
    REQUIRE(Utils::LowercaseExtension("/home/me/my.project/sprite.Atx") == ".atx");
    REQUIRE(Utils::LowercaseExtension(".gitignore").empty());
    REQUIRE(Utils::LowercaseExtension("a.tar.gz") == ".gz");
    REQUIRE(Utils::LowercaseExtension("").empty());
    REQUIRE(Utils::LowercaseExtension("photo.\xC3\x89TE") == ".\xC3\x89te");
}
