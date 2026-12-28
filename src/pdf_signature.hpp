// SPDX-License-Identifier: LGPL-3.0-only
#pragma once
#include <string_view>
namespace darkelf::pdf {
inline constexpr bool has_pdf_signature(std::string_view head) {
    return head.starts_with("%PDF-");
}
}
