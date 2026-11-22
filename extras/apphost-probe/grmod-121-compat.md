# GR IV 1.21 GRMod compatibility

The supported GRMod image is based on stock 1.21 with seven ADJ slots, Exposure Preview, and GRMod's settings guard. Use the standalone GRMod bundle, not the stock GRKit runtime.

## Firmware evidence

Using [Ricoh-GRMod at `4ecf063`](https://github.com/Maxwooow/Ricoh-GRMod/tree/4ecf06308941e286ac844dbe5d921f4a9c22db02) to apply those options to stock reproduced both the modified update and decoded payload byte for byte.

| Input | Size | SHA-256 |
| --- | ---: | --- |
| Official 1.21 | 38,917,288 bytes | `bf4d6c35f6da1c16ed5f2943af570eab8fef326f7501a2b3ce5413fa55ec5c99` |
| GRMod `fwdc248b.bin` | 39,417,176 bytes | `b631db52b355274163845abe676d9f040239b17374e7d5090a3c17577147942f` |

Both decode as project 636 with the same header and model records. The decoded RTOS changes 455 bytes within the stock-length portion and grows by 221,184 bytes. `ICONBIN` grows by 24,576 bytes; its original bytes match. All other decoded section contents match, including `BOOT`, `LINUX`, and `INITFS`. GRMod grows sections in 24 KiB units; the appended RTOS figure includes padding.

- [ADJ slots](https://github.com/Maxwooow/Ricoh-GRMod/blob/4ecf06308941e286ac844dbe5d921f4a9c22db02/core/src/fw/gr4v120/aspect/adjslots.ts): the native ADJ controller grows from `0x294` to `0x3a0` bytes. The mod uses new frame, icon, and state arrays, changes the strip pitch from 60 to 52 px, and changes navigation, touch dispatch, and Customize submenu handling. The fixed movie layout still exposes five slots.
- [Exposure Preview](https://github.com/Maxwooow/Ricoh-GRMod/blob/4ecf06308941e286ac844dbe5d921f4a9c22db02/core/src/fw/gr4v120/aspect/exposure.ts): adds a still-menu setting and a new ADJ function to a relocated function table. The [live-view patch](https://github.com/Maxwooow/Ricoh-GRMod/blob/4ecf06308941e286ac844dbe5d921f4a9c22db02/core/src/fw/gr4v120/aspect/lvpreview.ts) changes the preview calculation when switched off; it does not change the exposure used for the photo. The image does not have GRMod's Direct Flash feature enabled.

## What breaks in the stock test bundle

The stock builder's whole-file hash rejection is not the only issue. A comparison against the generated stock `hooks.h` found **13 changed words among 205 A32 hook-entry guards checked**: the icon limit, the settings/controller factory, and several submenu lookup, construction, and drawing sites. The direct ADJ event, exit, destroy, refresh, and apply entry words matched, but this does not establish compatibility: stock GRKit also assumes five native slots and stock toolbar geometry. GRMod's new code and data occupy space beyond the original RTOS that must not be mistaken for free space.

GRKit's desktop [`relocation_image.c`](../../tests/runtime/relocation_image.c) harness resolved the stock RTOS with the stock 1.21 relocation tables. The same tables failed to resolve required symbols in the GRMod RTOS (`dropped needed`). This did not test boot or menu behavior on the camera.

## Repeat the offline preflight

```sh
cargo run --locked -p grkit-build --example grmod_preflight -- \
  /path/to/stock/fwdc248b.bin /path/to/grmod/fwdc248b.bin /path/to/stock-build
```

The last argument is the directory produced by `grkit build --target gr4-1.21` with its `objects/` intact. The example verifies the GRMod update checksum, whole decoded payload, and RTOS section; it then compares hook guards and runs the host relocation harness. A successful command means that the report was generated, not that the camera is compatible. It writes no installer or firmware.

The report also catches a second blocker: the stock runtime derives its code placement from the `.data` copy end and would start at `0x5440d000`; this is inside the expanded RTOS section, which ends at `0x54442e00`. The first aligned address after that section is `0x54443000`, but that is not proof that the memory is free on the running camera.

## Local probe profile

`grkit grmod-probe` builds a separate runtime for local ADJ apps. It is excluded from release packages and fast boot. It verifies the exact update and decoded checksums during the build and checks the full occupied live RTOS with SHA-256 before publishing any patches. A live mismatch stops with status 49. It preserves the normal startup, relocation, catalog, and hook-byte checks, requires every symbol to remain pinned, and places the new code after the complete extended section.

The profile leaves GRMod's shared Settings submenu and icon hooks untouched. It installs guarded ADJ and canvas hooks and, for arcade audio, a native playback completion hook. The layout follows seven still slots and five selectable movie slots; GRKit uses a native icon rather than taking over GRMod's catalogue. It accepts `APPPROBE.GRM`, experimental [`DOOM.GRM`](../doom-classic/README.md) and [`GAMEBOY.GRM`](../gameboy/README.md) by name; it does not provide the full GRKit feature set. See [playback-backed apps](playback-host.md) for the separate research on running without shooting live view.

Offline verification resolved the candidate at `0x54443000` with every symbol pinned and checked all planned hook bytes and code spans against the complete GRMod RTOS. The host verifier rejected the stock image and a one-byte alteration of the supported image. See the [playback host notes](playback-host.md#implementation-and-first-hardware-check) for what has been tested on hardware. Use a spare card and follow the [first hardware test](README.md#first-hardware-test).
