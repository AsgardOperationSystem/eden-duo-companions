// SPDX-FileCopyrightText: Copyright 2026 Sickops
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <cstring>
#include <string_view>

namespace za {

// The verified executable: Pokemon Legends Z-A 2.0.2. The 20-byte build id is followed by
// zero padding in the host's 32-byte (64 hex digit) form, exactly as in the load plan name.
// Every live memory reader, the guest helper and its load plan are built for this one alone.
inline constexpr std::string_view kBuildHex =
    "B1F12FD919EAE86AB8A978317677E64BCE443D1F000000000000000000000000";
inline constexpr std::uint8_t kBuildId[32] = {
    0xB1, 0xF1, 0x2F, 0xD9, 0x19, 0xEA, 0xE8, 0x6A, 0xB8, 0xA9, 0x78, 0x31, 0x76, 0x77, 0xE6, 0x4B,
    0xCE, 0x44, 0x3D, 0x1F, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

// Update v65536 (main 7222E13E...): a save-only build. The module reads its save file, which
// has the same SCBlock format as 2.0.2's, and never reads or writes the game's memory: none
// of 2.0.2's addresses apply to this executable, and there is no load plan for it.
inline constexpr std::string_view kSaveOnlyBuildHex =
    "7222E13ECF6ADB3249B5DD5C57FA40B102245FCE000000000000000000000000";
inline constexpr std::uint8_t kSaveOnlyBuildId[32] = {
    0x72, 0x22, 0xE1, 0x3E, 0xCF, 0x6A, 0xDB, 0x32, 0x49, 0xB5, 0xDD, 0x5C, 0x57, 0xFA, 0x40, 0xB1,
    0x02, 0x24, 0x5F, 0xCE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
// Peanuts Native's host knows a build by the first 8 bytes of its id and passes those, zero
// padded, unless its launcher hands it the whole id. For the save-only build that prefix is
// enough: nothing build-specific is read from memory, so a wrong match costs no more than a
// save page for a save the parser validates on its own.
inline constexpr std::size_t kSaveOnlyPrefixBytes = 8;

// Compares all 32 bytes of the host's build id.
inline bool BuildMatches(const std::uint8_t* build_id) {
    return build_id && std::memcmp(build_id, kBuildId, sizeof(kBuildId)) == 0;
}

// The save-only build: the whole id, or its first 8 bytes followed by zeros.
inline bool SaveOnlyBuildMatches(const std::uint8_t* build_id) {
    if (!build_id) return false;
    if (std::memcmp(build_id, kSaveOnlyBuildId, sizeof(kSaveOnlyBuildId)) == 0) return true;
    if (std::memcmp(build_id, kSaveOnlyBuildId, kSaveOnlyPrefixBytes) != 0) return false;
    for (std::size_t i = kSaveOnlyPrefixBytes; i < sizeof(kSaveOnlyBuildId); ++i)
        if (build_id[i] != 0) return false;
    return true;
}

// The host passes the running build id as upper-case hex. For 2.0.2 accept the exact 64 digit
// id, or the bare 40 digit id when the host trimmed the zero padding. Nothing shorter. For the
// save-only build also accept its 16 digit prefix, bare or zero padded to 64 digits.
inline bool SupportsBuildHex(const char* hex) {
    if (!hex) return false;
    const std::string_view given{hex};
    if (given == kBuildHex || given == kBuildHex.substr(0, 40)) return true;
    if (given == kSaveOnlyBuildHex || given == kSaveOnlyBuildHex.substr(0, 40)) return true;
    const auto prefix = kSaveOnlyBuildHex.substr(0, kSaveOnlyPrefixBytes * 2);
    if (given == prefix) return true;
    if (given.size() != kSaveOnlyBuildHex.size() || given.substr(0, prefix.size()) != prefix)
        return false;
    return given.substr(prefix.size()).find_first_not_of('0') == std::string_view::npos;
}

}  // namespace za
