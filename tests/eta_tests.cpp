// SPDX-License-Identifier: LGPL-3.0-only
#include "eta.hpp"
#include <iostream>
#define CHECK(x) do { if(!(x)){std::cerr << "ETA test failed: " << #x << "\n";return 1;} } while(false)
#include <limits>
int main(){
    using darkelf::etaSeconds;
    CHECK(!etaSeconds(-1,0,100));
    CHECK(!etaSeconds(100,0,0));
    CHECK(!etaSeconds(100,-1,5));
    CHECK(etaSeconds(100,100,0)==0);
    CHECK(etaSeconds(100,101,5)==0);
    CHECK(etaSeconds(100,40,7)==9);
    CHECK(etaSeconds(100,99,500)==1);
    CHECK(etaSeconds(std::numeric_limits<long long>::max(),0,1)==std::numeric_limits<long long>::max());
}
