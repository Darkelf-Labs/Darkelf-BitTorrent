// SPDX-License-Identifier: LGPL-3.0-only
#pragma once
#include <cstdint>
#include <optional>
namespace darkelf {
inline std::optional<std::int64_t> etaSeconds(std::int64_t total, std::int64_t done, std::int64_t rate) {
    if(total<=0 || done<0) return {};
    if(done>=total) return 0;
    if(rate<=0) return {};
    auto left=total-done;
    return left/rate+(left%rate!=0);
}
}
