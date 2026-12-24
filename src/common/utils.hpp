#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include "core/types.hpp"

namespace atmo
{
    namespace common
    {
        class Utils
        {
        public:
            ~Utils() = default;

            static std::vector<std::string> SplitString(const std::string &str, char delimiter);
            static bool GlobMatch(std::string_view pattern, std::string_view str);

            /**
             * @brief Returns the extension of a path, lowercased, with its leading dot.
             *
             * Uses std::filesystem::path::extension(), so only the last component of the path is looked at and only
             * its last extension is returned: "a.tar.gz" gives ".gz", while "my.project/sprite" and ".gitignore"
             * give "". Only ASCII letters are lowercased; other bytes, such as UTF-8 sequences, are kept as is.
             *
             * @param path The path to read the extension from.
             * @return The lowercased extension, for example ".png", or an empty string if the path has none.
             */
            static std::string LowercaseExtension(const std::filesystem::path &path);

        private:
            Utils() = default;
        };
    } // namespace common
} // namespace atmo
