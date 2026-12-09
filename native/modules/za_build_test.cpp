// SPDX-FileCopyrightText: Copyright 2026 Sickops
// SPDX-License-Identifier: GPL-3.0-or-later
#include "za_build.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

int main() {
    // The hex form and the byte form must describe the same build.
    static constexpr char digits[] = "0123456789ABCDEF";
    std::string hex;
    for (const auto byte : za::kBuildId) {
        hex += digits[byte >> 4];
        hex += digits[byte & 15];
    }
    assert(hex == za::kBuildHex);
    assert(za::BuildMatches(za::kBuildId));
    assert(za::SupportsBuildHex(hex.c_str()));
    assert(za::SupportsBuildHex(hex.substr(0, 40).c_str()));

    // A build that shares the first 8 bytes (the old, weaker check) must be refused.
    std::uint8_t other[32];
    std::memcpy(other, za::kBuildId, sizeof(other));
    other[19] ^= 1;
    assert(!za::BuildMatches(other));
    other[19] = za::kBuildId[19];
    other[31] = 1;
    assert(!za::BuildMatches(other));
    std::string wrong = hex;
    wrong[39] = '0';
    assert(!za::SupportsBuildHex(wrong.c_str()));
    assert(!za::SupportsBuildHex(hex.substr(0, 16).c_str()));
    assert(!za::SupportsBuildHex("") && !za::SupportsBuildHex(nullptr));

    // The save-only build (update v65536): whole id, trimmed id, and the 8-byte prefix that
    // Peanuts Native's host passes without its launcher's PN_BUILD_ID, bare or zero padded.
    std::string saveonly;
    for (const auto byte : za::kSaveOnlyBuildId) {
        saveonly += digits[byte >> 4];
        saveonly += digits[byte & 15];
    }
    assert(saveonly == za::kSaveOnlyBuildHex);
    assert(saveonly.starts_with("7222E13ECF6ADB3249B5DD5C57FA40B102245FCE"));
    assert(za::SupportsBuildHex(saveonly.c_str()));
    assert(za::SupportsBuildHex(saveonly.substr(0, 40).c_str()));
    assert(za::SupportsBuildHex(saveonly.substr(0, 16).c_str()));
    const std::string padded = saveonly.substr(0, 16) + std::string(48, '0');
    assert(za::SupportsBuildHex(padded.c_str()));
    std::string near = padded;
    near[63] = '1';
    assert(!za::SupportsBuildHex(near.c_str()));
    near = saveonly;
    near[39] = '0';
    assert(!za::SupportsBuildHex(near.c_str()));
    assert(!za::SupportsBuildHex(saveonly.substr(0, 14).c_str()));
    assert(!za::SupportsBuildHex((saveonly.substr(0, 16) + "00").c_str()));

    std::uint8_t ours[32];
    std::memcpy(ours, za::kSaveOnlyBuildId, sizeof(ours));
    assert(za::SaveOnlyBuildMatches(ours) && !za::BuildMatches(ours));
    std::memset(ours + 8, 0, sizeof(ours) - 8);  // Peanuts Native's host: the first 8 bytes
    assert(za::SaveOnlyBuildMatches(ours) && !za::BuildMatches(ours));
    // Peanuts' Linux host without PN_BUILD_ID: the first 16 bytes. Refused before, so the live
    // reader took our build for an unsupported one.
    std::memcpy(ours, za::kSaveOnlyBuildId, 16);
    std::memset(ours + 16, 0, sizeof(ours) - 16);
    assert(za::SaveOnlyBuildMatches(ours) && !za::BuildMatches(ours));
    ours[15] ^= 1;
    assert(!za::SaveOnlyBuildMatches(ours));
    std::memcpy(ours, za::kSaveOnlyBuildId, sizeof(ours));
    ours[20] = 1;
    assert(!za::SaveOnlyBuildMatches(ours));
    std::memcpy(ours, za::kSaveOnlyBuildId, sizeof(ours));
    ours[19] ^= 1;
    assert(!za::SaveOnlyBuildMatches(ours));
    std::memcpy(ours, za::kSaveOnlyBuildId, sizeof(ours));
    ours[7] ^= 1;
    assert(!za::SaveOnlyBuildMatches(ours));
    // 2.0.2 stays strict and is never taken for the save-only build, nor the reverse.
    assert(!za::SaveOnlyBuildMatches(za::kBuildId) && !za::SaveOnlyBuildMatches(nullptr));
    std::puts("za-build: ok");
}
