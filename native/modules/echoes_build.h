// SPDX-FileCopyrightText: Copyright 2026 igawa6
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The game builds this module reads, and where the second one keeps what the
// readers know by its update 1.1.0 address.
//
// Every reader names main by its 1.1.0 offset (the build it was written and
// device-qualified against). On 1.1.0 Main() is the identity. The first release,
// 1.0.0 (main build A581406B...), was compiled separately: its code, data and
// some structures sit elsewhere. Main() takes a 1.1.0 offset to its 1.0.0 place
// through one table (echoes_build_100.inc, made and checked by
// tools/echoes-of-wisdom/port_build_100.py against the 1.0.0 main), and a guard
// window's 1.0.0 bytes come from the same table. An offset or guard the table
// does not have fails closed: Main() returns an address no read can reach and the
// guard does not match, so the reader that wanted it reads nothing. A reader is
// handed the 1.0.0 build only once its addresses were ported (module: PortedBuild).
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

namespace echoes {
enum class GameBuild : uint8_t { V110 = 0, V100 = 1 };

// Main NSO build IDs (20 bytes; the host pads them to 32 with zeros).
inline constexpr std::string_view BuildId110 =
    "9F221E1AFA65BA5443E955158AB97DA871E5E41F000000000000000000000000";
inline constexpr std::string_view BuildId100 =
    "A581406BC985865113D18CB19F11D5448CEEA783000000000000000000000000";

// The build a host's build ID names: the whole ID, or (Peanuts Native, without
// PN_BUILD_ID) a prefix of it of at least 8 bytes padded to 32 with zeros: its first
// 16 bytes on Linux, 8 elsewhere. Case-insensitive.
inline std::optional<GameBuild> BuildFromId(std::string_view build) {
  const auto same = [&](std::string_view want, size_t digits) {
    for (size_t i = 0; i < build.size(); ++i) {
      char c = build[i];
      if (c >= 'a' && c <= 'f') c = char(c - 'a' + 'A');
      if (i < digits ? c != want[i] : c != '0') return false;
    }
    return true;
  };
  if (build.size() != BuildId110.size()) return std::nullopt;
  for (const auto& [id, game] : {std::pair{BuildId110, GameBuild::V110},
                                 std::pair{BuildId100, GameBuild::V100}})
    for (size_t digits = 16; digits <= 40; digits += 2)
      if (same(id, digits)) return game;
  return std::nullopt;
}

// Game structures whose fields moved between the builds. A reader names a field
// of one by its 1.1.0 offset through Field().
enum class Struct : uint8_t {
  GameData, // *(*(main+0x34bc848)+0x10): the save's game data
};

namespace detail {
inline std::atomic<uint8_t> active_build{uint8_t(GameBuild::V110)};
struct Region { uint64_t v110, v100, size; };
struct Guard { uint64_t v110, v100; uint32_t size, at; };
struct FieldRow { Struct of; uint64_t v110, v100; };
#include "echoes_build_100.inc"
} // namespace detail

// The running game's build. One process runs one game build; the module sets it
// from the host's build ID before any reader runs (tests leave 1.1.0).
inline GameBuild ActiveBuild() noexcept {
  return GameBuild(detail::active_build.load(std::memory_order_relaxed));
}
inline void SetActiveBuild(GameBuild build) noexcept {
  detail::active_build.store(uint8_t(build), std::memory_order_relaxed);
}

// Far above any user address: base + this is never mapped, and no pointer read
// from the game equals it.
inline constexpr uint64_t UnmappedOffset = UINT64_C(0xFFFF000000000000);

// A main offset named by its 1.1.0 value, in the running build.
inline uint64_t Main(uint64_t v110) noexcept {
  if (ActiveBuild() == GameBuild::V110) return v110;
  for (const auto& r : detail::Regions100)
    if (v110 >= r.v110 && v110 - r.v110 < r.size) return r.v100 + (v110 - r.v110);
  return UnmappedOffset;
}

// A field of a moved structure, named by its 1.1.0 offset, in the running build.
// One the table does not list fails closed like Main().
inline uint64_t Field(Struct of, uint64_t v110) noexcept {
  if (ActiveBuild() == GameBuild::V110) return v110;
  for (const auto& f : detail::Fields100)
    if (f.of == of && f.v110 == v110) return f.v100;
  return UnmappedOffset;
}

// The game's native Echo ID table (key, ID) has this many entries; 1.0.0 lacks
// nine that 1.1.0 inserted, so an Echo's native ID differs between the builds.
inline size_t NativeIdCount() noexcept {
  return ActiveBuild() == GameBuild::V110 ? 1225 : 1216;
}

// The module's readers. On 1.1.0 every one reads; on 1.0.0 only one listed in
// Ported100 below, whose main addresses go through Main()/Field()/the ported
// guards and whose structure offsets were checked against the 1.0.0 code.
enum class Feature : uint8_t {
  Collection, Selector, Automatons, Context, Fonts, CostFlags, Inventory, Rupees,
  Menu, Map, Player, Story, Prologue, Swordfighter, Annotations, Checkpoints,
  Landmarks, Entrances, Dungeon, DungeonIcons, WarpUnlocks, WarpMenu, WarpChoice,
  InventoryCatalog,
};
inline constexpr std::array<Feature, 3> Ported100{Feature::Collection, Feature::Context, Feature::Fonts};
inline bool Ported(Feature feature) noexcept {
  if (ActiveBuild() == GameBuild::V110) return true;
  for (const auto f : Ported100)
    if (f == feature) return true;
  return false;
}

// End of main's executable code in the running build (guards inside it compare
// as A64 code, the rest exactly).
inline uint64_t TextSize() noexcept {
  return ActiveBuild() == GameBuild::V110 ? UINT64_C(0x2837000) : UINT64_C(0x27c9000);
}

// The 1.0.0 bytes of a guard window named by its 1.1.0 offset and size, or
// nothing when that window was not ported.
struct PortedGuard { uint64_t offset; const uint8_t* bytes; size_t size; };
inline std::optional<PortedGuard> Guard100(uint64_t v110, size_t size) noexcept {
  for (const auto& g : detail::Guards100)
    if (g.v110 == v110 && g.size == size)
      return PortedGuard{g.v100, detail::GuardBytes100.data() + g.at, g.size};
  return std::nullopt;
}
} // namespace echoes
