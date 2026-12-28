// SPDX-License-Identifier: LGPL-3.0-only
#include "catalog.hpp"
#include "eta.hpp"
#include "pdf_signature.hpp"
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string_view>
#ifdef DARKELF_FUZZ_LIBTORRENT
#include <libtorrent/add_torrent_params.hpp>
#include <libtorrent/error_code.hpp>
#include <libtorrent/load_torrent.hpp>
#include <libtorrent/span.hpp>
#endif
static void require(bool value) {
    if (!value) std::abort();
}
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
    if (!size || size > 4096) return 0;
    const std::string_view bytes(reinterpret_cast<const char *>(data), size);
    if (darkelf::safe_filename(bytes)) {
        require(bytes != "." && bytes != ".." && size <= 240);
        for (unsigned char c : bytes)
            require(c >= 32 && c != 127 && c != '/' && c != '\\' && c != ':');
    }
    require(darkelf::pdf::has_pdf_signature(bytes) ==
            (size >= 5 && std::memcmp(data, "%PDF-", 5) == 0));
    const auto half = size / 2;
    (void)darkelf::matches(bytes.substr(0, half), bytes.substr(half));
    require(darkelf::matches(bytes, "*"));
    if (size >= 24) {
        std::int64_t total, done, rate;
        std::memcpy(&total, data, 8);
        std::memcpy(&done, data + 8, 8);
        std::memcpy(&rate, data + 16, 8);
        auto eta = darkelf::etaSeconds(total, done, rate);
        if (eta) {
            require(*eta >= 0);
            if (done < total) require(*eta > 0 && rate > 0);
        }
    }
#ifdef DARKELF_FUZZ_LIBTORRENT
    // Metadata parsing only: no torrent session, trackers, peers, or downloads.
    try {
        (void)libtorrent::load_torrent_buffer(
            libtorrent::span<const char>(bytes.data(), bytes.size()));
    } catch (const libtorrent::system_error &) {
        // Invalid bencoded data is an expected parser rejection.
    }
#endif
    return 0;
}
#ifdef DARKELF_FUZZ_STANDALONE
#include <array>
#include <random>
#include <iostream>
int main() {
    std::mt19937 random(20261227);
    std::array<std::uint8_t, 4096> data{};
    for (int i = 0; i < 20000; ++i) {
        const auto len = static_cast<std::size_t>(random() % (data.size() + 1));
        for (std::size_t j = 0; j < len; ++j)
            data[j] = static_cast<std::uint8_t>(random());
        LLVMFuzzerTestOneInput(data.data(), len);
    }
    for (auto seed : {std::string_view("%PDF-1.7"), std::string_view("../escape"),
                     std::string_view("wikipedia_en_all.zim"), std::string_view("*")})
        LLVMFuzzerTestOneInput(reinterpret_cast<const std::uint8_t *>(seed.data()), seed.size());
    std::cout << "20,000 deterministic parser inputs + seed cases passed\n";
}
#endif
