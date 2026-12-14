# Classic DOOM for the Ricoh GR IV (experimental)

This is [PureDOOM](https://github.com/Daivuk/PureDOOM), a portable C source port of [id Software's classic DOOM engine](https://github.com/id-Software/DOOM). The SD build starts shareware E1M1 with monsters enabled. It targets only the exact GR IV GRMod 1.21 firmware with SHA-256 beginning `b631db52`. I played it on that camera. The latest music and gain changes still need a listen on the speaker. For the story, the firmware check and the build that includes Game Boy, see [how I built the card](../../docs/arcade.md).

## Test on the camera

1. Start with the camera off and use a spare SD card with SD scripts already enabled. Put this build's `SCRIPT` and `GRKIT` folders at the card root. Do not mix them with another GRKit build, add the old probe module, or put `fwdc248b.bin` on the card.
2. Boot normally in still mode. Allow up to 30 seconds on the first attempt, then press **ADJ** and go right past the last native slot. The added GRKit slot may use a native icon. Choose **DOOM (Experimental) → Run**.
3. **Up/Down** move, **Left/Right** turn, **OK** fires, **Fn** opens doors or activates switches, and **holding MENU for half a second** closes the game. The experimental [gallery host](../apphost-probe/playback-host.md) is the default; hold DISP while selecting Run to use the shooting overlay. Reopening starts a fresh game. DOOM covers the entire LCD, with narrow black side bars to preserve its 4:3 aspect ratio. Hold the D-pad to move or turn continuously. The game clock targets DOOM’s original 35 tics per second using elapsed time. There is no saving. Audio starts at level 2. Use either dial to adjust it in gallery mode, and keep the camera’s own sound volume above zero.
4. If anything hangs or the game doesn't appear, turn the camera off and boot without the card. Keep `SCRIPT/GRKIT/INSTALL.ERR`, `GRKIT/BOOT.TXT`, and `GRKIT/REPORT.TXT` if present. A solid red game panel means the engine failed to start or stopped. The working App Host Probe is a separate bundle.

## Audio

The SD build plays the shareware WAD’s original AdLib/Sound Blaster FM instruments. The host build runs the pinned [Chocolate Doom 3.1.1 OPL sequencer](https://github.com/chocolate-doom/chocolate-doom/tree/410d96855b5df5410ff591a90efeafa889119224) against the WAD’s original `GENMIDI` and MUS lumps. It packs all 13 timestamped register streams into about 306 KiB. On camera, a heap-free YM3812 subset of [emu8950](https://github.com/digital-sound-antiques/emu8950/tree/bf9f0112e5bcbbbbd598212514601f9c992fb673) renders the mono FM output into the stereo effects mix. This is the original DOS FM arrangement, not a wavetable/General MIDI recording. Sound effects retain the original samples with a 1.5× gain increase before soft limiting.

The exact GRMod host queues mixed blocks to the camera’s speaker. Closing or muting stops DOOM’s owned session. `test-engine.sh` checks every packed track and compares the first four seconds at the chip clock against unmodified emu8950; it also checks music and weapon PCM in the relocated ARM engine. The new synth and gain still need speaker and pacing verification on camera.

## Build and test the SD layout

Run `build.sh` once to fetch the pinned PureDOOM source. The SD build also needs host SDL2 headers (`sdl2-config`) and `liblz4` for build-time music capture and compression; neither dependency runs on the camera. Then:

```sh
extras/doom-classic/build-sd.sh /path/to/GRMod/fwdc248b.bin /path/to/doom1.wad.gz dist/gr4-121-doom
extras/doom-classic/test-sd.sh dist/gr4-121-doom
```

The builder accepts the exact shareware IWAD, raw or gzipped, and embeds it in `DOOM.GRM`. No separate WAD or firmware update file is needed on the card. The SD test links the actual GRM with the installer parser and emulates launch, full-screen drawing, input, allocation failure, close, and a fresh launch on Cortex-A9 using QEMU. It does not emulate the camera firmware. The DOOM module uses about 125 KiB of script memory for its RGB565 display snapshot and bookkeeping. The local host reserves another 27 KiB for queued audio. The read-only engine and IWAD are installed in the checked executable tail. When you choose Run, the game requests about 8.9 MiB from the camera's image pool only if the same reserve as GRKit's photo path can be preserved. Holding MENU returns the block. If the pool cannot provide it, the app displays a red screen and the same hold still exits.

## Why PureDOOM?

PureDOOM keeps video, input, timing, allocation, and file I/O behind callbacks and can compile without libc. That makes it a better starting point for GRKit than the original Linux/X11 build. [RP2040 DOOM](https://github.com/kilograham/rp2040-doom) is worth considering when RAM is the main constraint, but its board-specific backend and converted game data are not a shortcut to a GRKit module.

## Play and reproduce the test

On Linux, with Git, a C compiler, Clang with ARM support, `pkg-config`, and the SDL3 development headers:

```sh
extras/doom-classic/build.sh
extras/doom-classic/run.sh -warp 1 1
```

Use WASD to move, mouse to look and fire, E to use doors, and Esc for the menu. The launcher uses a disposable config, so changes to controls and settings are not kept. The build fetches pinned upstream source and does not put any WAD on the SD card. For a different IWAD, set `DOOMWADDIR` to the directory containing the WAD. The default is the shareware `doom1.wad` from the upstream checkout. Engine and game data have separate licenses. See [COPYING](COPYING) for the GPL v2 text; the SPDX headers specify which files allow later versions.

The headless test loads E1M1 with monsters enabled from a read-only memory buffer, verifies movement and firing with press/release events, and saves a frame. It checks that the input matches the pinned shareware IWAD and accepts either a raw WAD or a gzip copy:

```sh
extras/doom-classic/test-memory.sh
CC_FLAGS=-m32 extras/doom-classic/test-memory.sh /path/to/doom1.wad.gz
```

The second command requires a multilib Linux x86 compiler. The 32-bit test used 6,994,880 bytes of an 8 MiB arena, plus 4,196,020 bytes for the WAD; this excludes the engine's linked sections and any camera buffers. It measures E1M1 startup and early gameplay, not peak use across the episode or available RAM on the GR IV.

## Why it didn't fit in an ordinary GRKit module

| Constraint | Measured or documented |
| --- | --- |
| Engine code | Clang 23.1.5 `-Oz` ARMv7-A Thumb, no libc: **109,304 bytes of `.text`** before linking or adding a camera backend. GRKit allows **65,536 bytes of code** per GRM, including read-only data. |
| Writable memory | The same object contains **122,676 bytes of `.data`** and **517,800 bytes of `.bss`**, versus 65,536 bytes per section for a GRM and 256 KiB shared for module data, BSS, and tables. The unmodified 32-bit engine also requests a separate 6 MiB zone heap at startup. |
| Game data | Shareware `doom1.wad` is **4,196,020 bytes**. The [public SDK](../../docs/module-reference.md) has no general SD file service to open, seek, or read it. |
| Controls | On the local GRMod host, the app polls the native switch state and uses logical actions only as a fallback for quick taps. |

Sizes are from `llvm-size -A target/doom-classic/puredoom-thumb.o`; they describe this unlinked build, not a minimum for all DOOM ports. These are the limits of the normal module runtime. The local SD build above uses a separate, exact-firmware profile with expanded segment budgets. The headless tests do not modify camera firmware or the SD card.
