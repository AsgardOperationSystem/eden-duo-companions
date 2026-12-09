// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The P5R build map (p5r_build.h): build-id forms, the D4B1 -> 1.0.0 offsets and hashes. With
// P5R_MAIN_100 set to the player's own 1.0.0 (708B) main image (the decompressed NSO segments
// laid out at their module offsets, bss included or not; the test applies its relative
// relocations as the loader does, for its own base), the module is also run over it: the
// resolve log must report every area matched on 1.0.0, and the same image presented as 1.0.2
// must not resolve. Without P5R_MAIN_100 that part is skipped (exit code 77). No game code is
// in this file or the repository.
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>
#include "core/mods/dsmod_module_abi.h"
#include "p5r_build.h"

extern "C" const EdenDsmodModuleApi* eden_dsmod_get_module(uint32_t host_abi_version,
                                                           uint64_t host_abi_hash);

namespace {
using p5r_build::AtFor;
using p5r_build::Build;
using U = uint64_t;

void check(bool ok, const char* what) {
    if (!ok) {
        std::cerr << "FAIL " << what << '\n';
        std::exit(1);
    }
}

void MapChecks() {
    // D4B1 is the identity; 1.0.0 shifts only the measured blocks.
    for (U off : {U{0x1c7d0}, U{0x8805c0}, U{0xce5740}, U{0x15e3eac}, U{0x2209f50}})
        check(AtFor(Build::V102, off) == off, "1.0.2 identity");
    check(AtFor(Build::V100, 0x8805c0) == 0x8805c0 && AtFor(Build::V100, 0x987da0) == 0x987da0,
          "1.0.0 low code unchanged");
    check(AtFor(Build::V100, 0xad0eb0) == 0xad0dc0, "1.0.0 field-task getter");
    check(AtFor(Build::V100, 0xce5740) == 0xce5550, "1.0.0 scene getter");
    check(AtFor(Build::V100, 0xee4204) == 0xee4014, "1.0.0 message slots");
    check(AtFor(Build::V100, 0x10a5a70) == 0x10a5870, "1.0.0 voice getter");
    check(AtFor(Build::V100, 0x15e3eac) == 0x15e3e7c && AtFor(Build::V100, 0x1671e34) == 0x1671e04,
          "1.0.0 rodata tables");
    check(AtFor(Build::V100, 0x2209f50) == 0x2209f50 && AtFor(Build::V100, 0x19056a8) == 0x19056a8,
          "1.0.0 data unchanged");
    // Not measured: fails closed instead of guessing.
    check(AtFor(Build::V100, 0x9a0000) == p5r_build::Unmapped &&
              AtFor(Build::V100, 0x1400000) == p5r_build::Unmapped,
          "1.0.0 unmeasured offsets refused");
    p5r_build::Select(Build::V100);
    check(p5r_build::FingerprintHash(0x890840, 1) == 0x67bd30b80175e75cULL &&
              p5r_build::FingerprintHash(0x872b70, 7) == 7,
          "1.0.0 fingerprint hashes");
    p5r_build::Select(Build::V102);
    check(p5r_build::FingerprintHash(0x890840, 1) == 1, "1.0.2 fingerprint hashes");

    // Build ids: the whole id, or Peanuts' 8-byte prefix, zero-padded.
    uint8_t id[32]{};
    std::memcpy(id, p5r_build::Id100.data(), 20);
    check(p5r_build::FromBytes(id) == Build::V100, "1.0.0 whole id");
    std::memset(id + 8, 0, 24);
    check(p5r_build::FromBytes(id) == Build::V100, "1.0.0 prefix");
    id[12] = 1;
    check(p5r_build::FromBytes(id) == Build::None, "1.0.0 wrong tail");
    std::memset(id, 0, sizeof(id));
    std::memcpy(id, p5r_build::Id102.data(), 8);
    check(p5r_build::FromBytes(id) == Build::V102, "1.0.2 prefix");
    id[7] ^= 1;
    check(p5r_build::FromBytes(id) == Build::None, "other build");
    check(p5r_build::FromHex("708bcaca873ea32b") == Build::V100 &&
              p5r_build::FromHex("D4B150B29A931CD381E2A30318FC299F2B0EE36D00000000") ==
                  Build::V102 &&
              p5r_build::FromHex("708BCACA873EA32") == Build::None &&
              p5r_build::FromHex("708BCACA873EA32B01") == Build::None,
          "hex ids");
}

struct Image {
    EdenDsmodHostApi api{};
    std::vector<uint8_t> main;
    std::vector<std::string> logs;
    U base = 0x80000000;
    static EdenDsmodBool mapped(void* p, U at, U n) {
        const auto& h = *static_cast<Image*>(p);
        return at >= h.base && n <= h.main.size() && at - h.base <= h.main.size() - n;
    }
    static EdenDsmodBool read(void* p, U at, void* out, size_t n) {
        auto& h = *static_cast<Image*>(p);
        if (!mapped(p, at, n))
            return 0;
        std::memcpy(out, h.main.data() + (at - h.base), n);
        return 1;
    }
    template <class T>
    T Get(U at) const {
        T v{};
        check(at <= main.size() && sizeof(T) <= main.size() - at, "image read in range");
        std::memcpy(&v, main.data() + at, sizeof(T));
        return v;
    }
    // MOD0 -> dynamic section -> DT_RELA / DT_RELASZ: R_AARCH64_RELATIVE slots get base + addend
    // (the pointer tables the readers follow, e.g. the item-name getters). Imports stay zero.
    void Relocate() {
        const U mod0 = Get<uint32_t>(4);
        check(Get<uint32_t>(mod0) == 0x30444f4d, "MOD0 header");
        U dyn = mod0 + static_cast<U>(static_cast<int64_t>(Get<int32_t>(mod0 + 4)));
        U rela{}, rela_size{};
        for (;; dyn += 16) {
            const auto tag = Get<int64_t>(dyn);
            if (tag == 0)
                break;
            if (tag == 7)
                rela = Get<U>(dyn + 8);
            if (tag == 8)
                rela_size = Get<U>(dyn + 8);
        }
        check(rela && rela_size, "DT_RELA");
        for (U at = rela; at < rela + rela_size; at += 24) {
            const U offset = Get<U>(at), info = Get<U>(at + 8), addend = Get<U>(at + 16);
            if ((info & 0xffffffff) != 0x403) // R_AARCH64_RELATIVE
                continue;
            const U value = base + addend;
            check(offset + 8 <= main.size(), "relocation in the image");
            std::memcpy(main.data() + offset, &value, 8);
        }
    }
    Image(std::vector<uint8_t> bytes, const uint8_t* build, size_t build_size)
        : main(std::move(bytes)) {
        Relocate();
        api.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION;
        api.struct_size = sizeof(api);
        api.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH;
        api.title_id = 0x01005ca01580e000;
        std::memcpy(api.build_id, build, build_size);
        api.userdata = this;
        api.main_base = base;
        api.main_size = main.size();
        api.is_mapped = mapped;
        api.read_memory = read;
        api.log = [](void* p, uint32_t, const char* line) {
            static_cast<Image*>(p)->logs.emplace_back(line ? line : "");
        };
        api.begin_output = [](void*) {};
        api.end_output = [](void*) {};
        api.publish_i64 = [](void*, const char*, int64_t) {};
        api.publish_f64 = [](void*, const char*, double) {};
        api.publish_text = [](void*, const char*, const char*) {};
    }
    std::string Resolve(const EdenDsmodModuleApi* m) {
        void* r = m->create(&api, "{}");
        check(r, "create over the main image");
        m->sample(r, &api);
        m->destroy(r);
        for (const auto& line : logs)
            if (line.starts_with("P5R resolve:"))
                return line;
        return {};
    }
};
} // namespace

int main() {
    MapChecks();
    std::cout << "PASS p5r build map (ids, offsets, hashes)\n";
    const char* path = std::getenv("P5R_MAIN_100");
    if (!path) {
        std::cout << "SKIP real 1.0.0 main: set P5R_MAIN_100 to its main image\n";
        return 77;
    }
    std::ifstream file{path, std::ios::binary};
    check(bool(file), "P5R_MAIN_100 readable");
    std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file), {}};
    check(bytes.size() > 0x18b9000, "P5R_MAIN_100 holds text, rodata and data");
    const auto* m =
        eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    check(m, "export");

    // As Peanuts' runtime passes it: the first 8 bytes.
    Image v100{bytes, p5r_build::Id100.data(), 8};
    const std::string line = v100.Resolve(m);
    std::cout << (line.empty() ? std::string{"(no resolve line)"} : line) << '\n';
    const std::string want =
        "P5R resolve: build 1.0.0; bgm=1 persona=1 derived=1 skill_list=1 social=1 menu=1 "
        "calendar=1 request=1 data2=1 battle2=1 roster=1 inventory=1 text=";
    check(line.starts_with(want), "every area resolves on the 1.0.0 main");
    const std::string text = line.substr(want.size());
    const auto slash = text.find('/');
    check(slash != std::string::npos && text.substr(0, slash) == text.substr(slash + 1),
          "every dialogue-substitution accessor resolves on the 1.0.0 main");

    // The same image named as 1.0.2: the D4B1 offsets do not resolve it.
    Image as102{bytes, p5r_build::Id102.data(), 20};
    check(as102.Resolve(m).empty(), "1.0.0 main refused as 1.0.2");
    std::cout << "PASS real 1.0.0 main: every reader area resolves through the build map\n";
    return 0;
}
