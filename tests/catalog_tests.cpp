// SPDX-License-Identifier: LGPL-3.0-only
#include "catalog.hpp"
#include <iostream>
int main() {
    int failed=0;
    auto check=[&](bool b,const char* name){ if(!b){ ++failed; std::cerr<<name<<" failed\n"; }};
    check(darkelf::matches("wikipedia_de_chemistry_maxi_2026-10.zim","chemistry"),"chemistry");
    check(darkelf::matches("wikipedia_en_all_maxi_2026-10.zim","wikipedia en maxi"),"language and edition");
    check(darkelf::matches("wikipedia_vi_all_mini.zim","ZIM"),"extension");
    check(darkelf::matches("wikipedia_en_all.zim","*"),"all archives");
    check(!darkelf::matches("wikipedia_en_all.zim","hello"),"no matching archive");
    check(!darkelf::matches("debian-arm64.iso.torrent","amd64"),"architecture");
    check(!darkelf::safe_filename("../file"),"path traversal");
    check(!darkelf::safe_filename("a\\b"),"windows path");
    check(darkelf::safe_filename("wikipedia_en.zim"),"normal filename");
    return failed?1:0;
}
