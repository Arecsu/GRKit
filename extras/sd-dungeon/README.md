# SD Dungeon

A small, original DOOM-style first-person maze for GRKit. It is turn-based, uses the camera's ADJ menu for controls, and contains no id Software code, WADs, or assets. It is **not** a DOOM port.

## Try it on a GR IV with firmware 1.21

1. Use a spare SD card with a working GRKit 1.6.4 installation (module ABI 2.7). GRKit lists GR IV 1.21 as supported, but not as tested on a camera. This module has not been tested on physical hardware either.
2. With the camera off, copy `DUNGEON.GRM` to `GRKIT/MODULES/` on the card. Do not replace the `SCRIPT` folder or add any firmware update files.
3. Boot into still shooting mode and wait for GRKit. Open **ADJ → GRK → SD Dungeon**, then highlight a command. Use Up/Down to select a command and OK to execute it. If the camera drops back to the GRKit list after a move, reopen SD Dungeon to continue. Use MENU to back out without an action.
4. The white dot is you; red squares are sentinels. Find the gold key in the south, then unlock the exit in the northeast. Use **Pulse** while facing a sentinel down the corridor. Walking into one costs a shield. **Restart** resets the map; power cycling also resets it.

If the menu entry is missing, check `GRKIT/REPORT.TXT`. GRKit lists at most ten modules total, including its built-ins. To uninstall, power off and remove `GRKIT/MODULES/DUNGEON.GRM`. If GRKit hangs during startup, boot without the card, or put an empty `GRKIT/SAFE` file on the card and remove the module before deleting `SAFE`.

## Build and test

From the repository root:

```sh
cargo run --locked -p grkit-cli -- module test --dir extras/sd-dungeon
cargo run --locked -p grkit-cli -- module build --dir extras/sd-dungeon --out DUNGEON.GRM
```

Copy only `DUNGEON.GRM`, not the generated `DUNGEON.objects` directory. The host test covers the entire route to the exit, action dispatch, drawing bounds, and restart. It does not simulate the camera's native ADJ UI or establish on-camera performance.

## GR IV 1.21 check

The official `fwdc248b.bin` is 38,917,288 bytes and has SHA-256 `bf4d6c35f6da1c16ed5f2943af570eab8fef326f7501a2b3ce5413fa55ec5c99`, matching the GRKit 1.21 metadata. This verifies the update's identity, not runtime behavior.

The [module SDK](../../docs/module-reference.md) provides overlay drawing, setting events, and native dialogs, but no general button stream, WAD file I/O, or allocator. Each module's code, data, and BSS sections are limited to 64 KiB apiece. SD Dungeon uses the existing choice page, a brief toast to keep that page open after a turn, and an overlay for the game graphics. It does not change the loader or firmware.
