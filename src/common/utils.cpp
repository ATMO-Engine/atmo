#include "common/utils.hpp"
#include <algorithm>
#include <cctype>
#include <sstream>
#include <string>
#include <vector>

namespace atmo
{
    namespace common
    {

        bool Utils::GlobMatch(std::string_view pattern, std::string_view str)
        {
            size_t p = 0, s = 0, star = std::string::npos, match = 0;

            while (s < str.size()) {
                if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == str[s])) {
                    ++p;
                    ++s;
                } else if (p < pattern.size() && pattern[p] == '*') {
                    star = p++;
                    match = s;
                } else if (star != std::string::npos) {
                    p = star + 1;
                    s = ++match;
                } else {
                    return false;
                }
            }

            while (p < pattern.size() && pattern[p] == '*') {
                ++p;
            }

            return p == pattern.size();
        }

        std::string Utils::LowercaseExtension(const std::filesystem::path &path)
        {
            std::string ext = path.extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return ext;
        }
    } // namespace common
} // namespace atmo
