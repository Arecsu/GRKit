# Game Boy for the GR IV GRMod app host

Experimental original Game Boy (DMG) emulation in the **exact GR IV 1.21 GRMod SD app host**. This module is not for stock firmware, other GR models, or regular GRKit runtimes. It needs the local GRMod runtime with the `GAMEBOY` allowlist entry and the local app input, clock, audio, cartridge storage, and image-pool services. It does not modify or include firmware.

I played Pokémon Red on this setup. If you're starting with an empty card, [build the host and both games together](../../docs/arcade.md#building-the-card). The command below is for changing the cartridge once you have the host.

## Build and run

```sh
extras/gameboy/build-sd.sh --rom /path/to/your/cartridge.gb --out target/gameboy
# Equivalent: extras/gameboy/build-sd.sh /path/to/your/cartridge.gb --out target/gameboy
```

The script needs Python 3, Cargo, and the Clang/LLD ARM toolchain used by `grkit module build`. It produces `GAMEBOY.GRM` in the given directory (the working directory by default); it will not overwrite an existing module. No ROM is fetched or bundled in source. Supply an uncompressed ROM you can use. The build validates the header checksum, cartridge type, DMG compatibility, and ROM/RAM size codes. It supports standard ROM sizes up to 4 MiB and ROM-only, MBC1/2/3 and non-rumble MBC5 cartridges supported by Peanut-GB. DMG-compatible Color and Super Game Boy cartridges run in monochrome DMG mode. CGB-only games, link cable, and cartridge peripherals are not supported.

The build embeds one cartridge in the read-only code segment; change cartridges by rebuilding. Keep the input ROM and ROM-containing GRM out of version control. With the matching experimental SD runtime already on the card, install the file as `GRKIT/MODULES/GAMEBOY.GRM`. In still mode, open **ADJ → GRKit → Game Boy (Experimental) → Run**. The [gallery-backed host](../apphost-probe/playback-host.md) is experimental. **Hold MENU for half a second** to leave and free the image-pool allocation. The 160×144 frame is centered at 3× on the 720×480 canvas. A dark red screen means startup or emulation failed; hold MENU to return.

| Camera | Game Boy |
| --- | --- |
| Direction pad | Direction pad |
| OK | A |
| Fn | B |
| + or DISP | Start |
| − | Select |
| Dial | Game Boy volume (0–3) |
| Hold MENU | Exit; never sent to the emulator |

The app reads the held-button mask, including diagonals where available. Logical tap events cover brief presses missed between samples: four emulated frames for a direction and two for OK or Fn. +, −, and DISP are sampled as held buttons. Buttons already held at launch are ignored until released. The DMG mixer plays both pulse channels, wave, and noise through the same queued stereo path as DOOM. It starts at level 2 and respects the camera’s own sound volume. APU register timing is instruction-granular, not bus-cycle accurate.

## Memory and saves

The ROM and emulator share the 5 MiB read-only code allowance. The resident writable footprint is about 23 KiB of BSS (the last completed frame plus bookkeeping), leaving room alongside DOOM. The session allocates about 47 KiB plus cartridge RAM (up to 128 KiB) from the host image pool and returns it on close or emulation failure. Battery-backed cartridges also allocate one record-sized scratch buffer. Frame pacing uses the wrapping 40 MHz camera counter, capped at three frames of catch-up in one tick.

Use the game’s own **Save** command and exit by **holding MENU**. The emulator flushes changed battery RAM after half a second without a write, and also flushes pending changes on MENU exit. It opens the slot in the camera’s FAT create/write mode and verifies the write by reading into a cleared buffer. A thin red stripe above the game means the write failed. Leave the game open until the stripe clears so it can retry before exiting. Two ROM-keyed files (`GRKIT/<key>.SV0` and `.SV1`) alternate so a partial write can fall back to the previous verified record. Back up both files. MBC3 RTC state is session-only; emulator save states and raw `.sav` import are not supported. The native SD transfer still needs camera verification.

## Tests and attribution

Run `extras/gameboy/test-sd.sh` with the ARM toolchain and `qemu-arm`. It builds generated homebrew only and runs each relocated GRM through the production GRM parser/linker and a mock ADJ host. It covers header rejection, size limits, rendering, input, timing, allocation and opcode failures, LCD-off HALT, stereo sound and backpressure, save/relaunch, retry, and recovery from a corrupt slot. The native APU test (`test-apu.c`) checks cycle partitioning, sample rate, stereo routing, length, DIV edges, and sweep. These tests do not establish camera performance or hardware compatibility.

`vendor/peanut_gb.h` is [Peanut-GB](https://github.com/deltabeard/Peanut-GB) (MIT), pinned to `d0bcca771c83a2638c93a9ae61f3d51f226dc905` as in `gr3x-lain-edition`. The pristine header's SHA-256 is `cf7777068492474d084f7dca0b00724d4dcdeab7f9a6c91a5d3a82e60d1cf728`. This copy uses freestanding shims, bounds invalid MBC3 RTC register selections, makes JOYP inputs active-low with falling-edge interrupts, yields at a frame boundary during HALT without waking early, and exposes elapsed CPU/HALT cycles and sound register access to the [DMG APU](https://gbdev.io/pandocs/Audio_details.html). The original synthetic ROM generator (adapted here) and freestanding shims are from `gr3x-lain-edition` under WTFPL. The menu tiles reuse the existing app-host probe assets.
