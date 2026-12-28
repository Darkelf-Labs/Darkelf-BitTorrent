// SPDX-License-Identifier: LGPL-3.0-only
#pragma once
#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <sstream>
namespace darkelf {
inline std::string normalize(std::string_view s) {
    std::string out;
    for (unsigned char c : s) {
        if (c == '_' || c == '-' || c == '.' || std::isspace(c)) out += ' ';
        else out += static_cast<char>(std::tolower(c));
    }
    return out;
}
inline bool matches(std::string_view title, std::string_view query) {
    const auto name=normalize(title);
    std::istringstream words(normalize(query));
    std::string word;
    while (words >> word) {
        if (word=="*") continue;
        if (name.find(word)==std::string::npos) return false;
    }
    return true;
}
inline bool safe_filename(std::string_view x) {
    return !x.empty() && x != "." && x != ".." && x.size() <= 240
        && std::none_of(x.begin(),x.end(),[](unsigned char c){
            return c<32 || c==127 || c=='/' || c=='\\' || c==':';
        });
}
}
