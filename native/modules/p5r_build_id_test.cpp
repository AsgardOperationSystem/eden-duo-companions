// p5r_build::FromBytes, create's byte form of the build id, with no game files: the whole id, or a
// zero-padded prefix of 8 to 20 bytes. Peanuts' Linux host passes 16 bytes when the launcher sets
// no PN_BUILD_ID; only 8 or 20 were accepted, so the module refused to start on a Thor ("The
// dual-screen module could not initialize").
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include "p5r_build.h"

static void check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        std::exit(1);
    }
}

int main() {
    using p5r_build::Build;
    for (std::size_t n : {std::size_t{8}, std::size_t{12}, std::size_t{16}, std::size_t{20}}) {
        std::uint8_t id[32]{};
        std::copy_n(p5r_build::Id100.begin(), n, id);
        check(p5r_build::FromBytes(id) == Build::V100, "1.0.0 prefix accepted");
        std::copy_n(p5r_build::Id102.begin(), n, id);
        check(p5r_build::FromBytes(id) == Build::V102, "1.0.2 prefix accepted");
    }
    std::uint8_t id[32]{};
    std::copy_n(p5r_build::Id100.begin(), 7, id);
    check(p5r_build::FromBytes(id) == Build::None, "7-byte prefix refused");
    std::copy_n(p5r_build::Id100.begin(), 16, id);
    id[15] ^= 1;
    check(p5r_build::FromBytes(id) == Build::None, "wrong 16-byte prefix refused");
    std::uint8_t tail[32]{};
    std::copy_n(p5r_build::Id100.begin(), 20, tail);
    tail[24] = 1;
    check(p5r_build::FromBytes(tail) == Build::None, "bytes past the 20-byte id refused");
    check(p5r_build::FromBytes(nullptr) == Build::None, "no id");
    std::puts("ok");
}
