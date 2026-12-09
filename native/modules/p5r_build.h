// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The two P5R main builds the module reads, and the one place that turns the readers' D4B1
// main offsets into the running build's.
//   D4B150B2... update 1.0.2 (v65536): the build every offset and hash in the readers is written
//               for.
//   708BCACA... base game 1.0.0 (v0): the same code for every routine the readers match. A few
//               code and rodata blocks and one bss slot sit at other offsets (Shifts100);
//               19 fingerprinted routines hash differently and 4 exactly-matched words differ
//               only because ADRP/ADD/LDR/BL immediates reach moved code, rodata or bss
//               (Hashes100, Words100). Part of bss moved by -0x20 in 1.0.0; the readers decode
//               those globals from the game's own ADRP pairs, so they follow the build.
// Measured on the 1.0.0 main: each 1.0.2 fingerprint equals the 1.0.0 bytes once those
// immediates are re-encoded for the 1.0.2 layout (code from F14260 on +0x200, rodata +0x30),
// and with this map every reader area resolves on the 1.0.0 main (p5r_build_test.cpp). The
// fixed data/bss offsets were checked one by one against 1.0.0 code that uses them.
//
// Build ID: a host may pass the whole 20-byte NSO id, or (Peanuts' runtime) only a prefix of it
// padded with zeros: its first 16 bytes on Linux unless the launcher sets PN_BUILD_ID, 8 in
// supports_build's hex. Any such prefix of at least 8 bytes is accepted for both builds; a
// shorter one, or one that differs from both builds, is refused.

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <string_view>

namespace p5r_build {

using u8 = std::uint8_t;
using u64 = std::uint64_t;
using s64 = std::int64_t;

enum class Build : u8 { None, V102, V100 };

inline constexpr std::array<u8, 20> Id102{0xd4, 0xb1, 0x50, 0xb2, 0x9a, 0x93, 0x1c,
                                          0xd3, 0x81, 0xe2, 0xa3, 0x03, 0x18, 0xfc,
                                          0x29, 0x9f, 0x2b, 0x0e, 0xe3, 0x6d};
inline constexpr std::array<u8, 20> Id100{0x70, 0x8b, 0xca, 0xca, 0x87, 0x3e, 0xa3,
                                          0x2b, 0xd8, 0x2e, 0x00, 0xe8, 0x3a, 0x1e,
                                          0x26, 0xbe, 0xa9, 0x7e, 0x7c, 0x88};
inline constexpr std::string_view Hex102 = "D4B150B29A931CD381E2A30318FC299F2B0EE36D";
inline constexpr std::string_view Hex100 = "708BCACA873EA32BD82E00E83A1E26BEA97E7C88";
inline constexpr size_t PrefixBytes = 8; // what Peanuts' runtime knows of a build

// Which build a host's 32-byte build_id names: the whole id, or any prefix of it of at least
// PrefixBytes with everything after it zero. Peanuts' host passes the first 16 bytes of the id
// (zero-padded) unless the launcher sets PN_BUILD_ID, and Eden passes the whole id.
inline Build FromBytes(const u8* id) {
    if (!id)
        return Build::None;
    size_t n = 32;
    while (n > PrefixBytes && id[n - 1] == 0)
        --n;
    if (n > 20)
        return Build::None;
    for (const auto& [bytes, build] :
         {std::pair{&Id102, Build::V102}, std::pair{&Id100, Build::V100}})
        if (std::equal(id, id + n, bytes->begin()))
            return build;
    return Build::None;
}

// The same for supports_build's hex string (16..64 digits, any case): trailing zeros are
// padding, but never below the 16-digit prefix.
inline Build FromHex(const char* text) {
    if (!text)
        return Build::None;
    std::string_view id{text};
    if (id.size() < 2 * PrefixBytes || id.size() > 64)
        return Build::None;
    char up[64]{};
    for (size_t i = 0; i < id.size(); ++i) {
        char c = id[i];
        if (c >= 'a' && c <= 'f')
            c = static_cast<char>(c - 'a' + 'A');
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F')))
            return Build::None;
        up[i] = c;
    }
    size_t n = id.size();
    while (n > 2 * PrefixBytes && up[n - 1] == '0')
        --n;
    const std::string_view value{up, n};
    for (const auto& [hex, build] : {std::pair{Hex102, Build::V102}, std::pair{Hex100, Build::V100}})
        if (hex.starts_with(value))
            return build;
    return Build::None;
}

// The build the readers translate for; set by Reader::Resolve after the build check. A module
// instance serves one running game, so one process-wide value is enough; it defaults to the
// build the offsets are written for.
inline std::atomic<Build> active{Build::V102};
inline void Select(Build b) {
    active.store(b == Build::V100 ? Build::V100 : Build::V102, std::memory_order_relaxed);
}

struct Shift {
    u64 begin, end; // D4B1 offsets [begin, end)
    s64 delta;      // 1.0.0 offset = D4B1 offset + delta
};
// Measured on the 1.0.0 main. Each range only spans the offsets the readers use (anchors named);
// D4B1 code from 0 to 987FFF is at the same offset (fingerprints from 15FC to 8A3E10, accessors
// up to 987DA0 match unchanged).
inline constexpr u64 SameBelow = 0x988000;
inline constexpr std::array<Shift, 5> Shifts100{{
    {0xad0000, 0xad1000, -0xf0},    // AD0EB0 / AD0EBC cached field-task getter
    {0xce1000, 0xee5000, -0x1f0},   // CE1A10 language getters .. EE4204 message slots
    {0x10a5000, 0x10a7000, -0x200}, // 10A5A70 / 10A6D00 BGM voice getter and start
    {0x15e3000, 0x1672000, -0x30},  // rodata 15E3EAC .. 1671E34 jump and icon tables
    // bss: the road-map building table. D4B1 B7F460 (1.0.0 B7F370) reads it through the
    // getter at 1.0.0 A99840 (ldr x8,[x8,#0x78]).
    {0x22c5090, 0x22c5098, -0x18},
}};
// No mapping (a D4B1 offset in code or rodata outside the measured ranges): far outside any
// main image, so every read and InMain check at it fails closed.
inline constexpr u64 Unmapped = u64{1} << 60;
// Data and bss start here in both builds. The fixed data/bss offsets the readers use are at the
// same place in 1.0.0 (each checked against 1.0.0 code that uses it), except the one listed in
// Shifts100; globals the readers decode from ADRP pairs follow the running build by themselves
// (part of bss moved by -0x20 in 1.0.0, e.g. the scene and message slots).
inline constexpr u64 DataBegin = 0x18b9000;

// A D4B1 main offset in build `b`.
inline u64 AtFor(Build b, u64 offset) {
    if (b != Build::V100)
        return offset;
    for (const auto& s : Shifts100)
        if (offset >= s.begin && offset < s.end)
            return static_cast<u64>(static_cast<s64>(offset) + s.delta);
    return offset < SameBelow || offset >= DataBegin ? offset : Unmapped;
}
// A D4B1 main offset in the running build.
inline u64 At(u64 offset) {
    return AtFor(active.load(std::memory_order_relaxed), offset);
}

// FNV-1a of a fingerprinted routine in the running build, keyed by its D4B1 offset. A routine
// that is not listed hashes the same in both builds (no immediate reaches moved code or rodata).
struct Hash {
    u64 offset, hash;
};
inline constexpr std::array<Hash, 19> Hashes100{{
    {0x721690, 0x43e5372cabf6b3ffULL},
    {0x77af2c, 0x7428e8d511990a5eULL},
    {0x77ee30, 0xcc2433707396eaf1ULL},
    {0x7fa610, 0xb57361dfe7ce02f7ULL},
    {0x7fedc0, 0x7107256abca9c5acULL},
    {0x81cbc4, 0xa9a4d899d2fb69c7ULL},
    {0x857c20, 0x5fb4bee2cdf61f19ULL},
    {0x85a1e0, 0xe21bc6684c1d2d9bULL},
    {0x701c80, 0xa11e36af5bdef6a5ULL},
    {0x7e3ae0, 0x77311d5570256a1cULL},
    {0x7ed450, 0x1b5b454dfa48c1ceULL},
    {0x80c150, 0xe316f068957ca81aULL},
    {0x890840, 0x67bd30b80175e75cULL},
    {0x899240, 0x02cc158f4836d77aULL},
    {0x899440, 0x1839891346d9b476ULL},
    {0x8a3e10, 0x34205e76e3c3eb18ULL},
    {0xe58490, 0x26ffab3d61610a6bULL},
    {0xe97070, 0xf71d383213c80d31ULL},
    {0xec49f0, 0xdcb5d7b959040272ULL},
}};
inline u64 FingerprintHash(u64 offset, u64 hash102) {
    if (active.load(std::memory_order_relaxed) != Build::V100)
        return hash102;
    for (const auto& h : Hashes100)
        if (h.offset == offset)
            return h.hash;
    return hash102;
}

// An instruction word a reader matches exactly, in the running build, keyed by its D4B1 offset.
// The listed 1.0.0 words differ only in an ADD/LDR imm12 or ADRP page that reaches moved
// rodata (Shifts100) or a moved slot; every other word is the same in both builds.
struct Word {
    u64 offset;
    std::uint32_t word;
};
inline constexpr std::array<Word, 4> Words100{{
    {0x722bf4, 0x9106e129}, // weather name table (rodata, -0x30): add x9,x9,#0x1b8
    {0x722c20, 0x91047129}, // weather jump table (rodata, -0x30): add x9,x9,#0x11c
    {0x78df54, 0x910742d6}, // confidant reveal flags (rodata, -0x30): add x22,x22,#0x1d0
    {0xee41fc, 0x911ee108}, // message slots (bss, -0x20): add x8,x8,#0x7b8
}};
inline std::uint32_t Expect(u64 offset, std::uint32_t word102) {
    if (active.load(std::memory_order_relaxed) != Build::V100)
        return word102;
    for (const auto& w : Words100)
        if (w.offset == offset)
            return w.word;
    return word102;
}

} // namespace p5r_build
