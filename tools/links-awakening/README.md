# Link's Awakening package

`packages/LinksAwakening/dualscreen/` (`manifest.json` and the per-build address tables
`909E904AF78AC1B8.json` for 1.0.1 and `AE16F71E002AF8CB.json` for the base game 1.0.0) is maintained
directly in this repository. Edit those files and rebuild
the archive with `tools/build_release.sh`.

The generator that first wrote them is not published. It is a private layout spec that also holds
research notes, and those cannot be separated from it cleanly. The JSON files are the source of truth.
They contain only our own layout values, memory addresses and flag numbers. Every piece of game
art is a `romfs:` / `msbt:` reference that Eden Duo resolves from the player's own game files at
runtime.

The package needs no native module.

## The 1.0.0 table

`AE16F71E002AF8CB.json` is the 1.0.1 table with the same addresses: the base game's `.bss` holds the
save data, its bookkeeping object and the globals at the same places, and every field the table reads is
accessed by the 1.0.0 code at the same offset and width. `check_v0_addresses.py` shows this from the
1.0.0 `main` image (uncompressed, as loaded):

    tools/links-awakening/check_v0_addresses.py <main image>

It finds the save-data constructor and reads the save blob, PlayerStatus, map pins, flags and dungeon
records from it, then checks each point and both symbols, and exits 1 on any mismatch. It cannot show
what the values mean in play or that flag numbers match; that needs the running game.
