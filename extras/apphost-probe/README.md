# GR IV 1.21 App Host Probe

An experimental SD-only test of an ADJ app session. The probe checks launch, action dispatch, periodic redraw, and cleanup.

## First hardware test

1. Use a spare SD card and a standard GR IV with SD scripts already enabled by the normal GRKit setup. Use the **GRMod bundle only for the supported GRMod image** (`b631db52…`), or the **stock bundle only for official 1.21** (`bf4d6c35…`). The probe is standalone; don't merge its `SCRIPT` folder into a regular GRKit installation or put any firmware update file on the card.
2. With the camera off, extract the bundle to the card so the card root contains `SCRIPT` and `GRKIT`. Power on normally in still shooting mode. **Do not run a firmware update.**
3. Open **ADJ**, then press Right from the last usable native slot to open **GRKit** (the extra slot at the far right uses a native icon in the GRMod build). Select **App Host Probe → Run** and press **OK**. The orange bar should animate. The arrow buttons should move the green square; OK should change the background.
4. Press **MENU**. The probe should disappear and ordinary ADJ controls should work again. Launch and exit several times. Also check whether a shutter half-press or other native ADJ exit stops the animation, then reopen and check that the probe starts at its initial position and color.
5. If anything hangs or the menu is missing, turn the camera off, remove the test card, and boot without it. With the camera off you can also create an empty `GRKIT/SAFE` on the card to skip modules. For debugging, keep `GRKIT/REPORT.TXT`, `GRKIT/BOOT.TXT`, and `SCRIPT/GRKIT/INSTALL.ERR` if present.

On the GRMod build, also verify that Settings 6/7 and Exposure Preview work in their original menus, and that both extra ADJ slots are accessible. The GRMod build deliberately does not add GRKit's Customize-menu section, pinned modules, or photo effects. `INSTALL.ERR` code **49** means the live RTOS did not match the exact digest; keep the log and don't try to bypass the check. See the [GRMod compatibility notes](grmod-121-compat.md).

## Build locally

From the checkout root, choose the command for your firmware image:

```sh
extras/apphost-probe/build-sd.sh /path/to/official/fwdc248b.bin dist/gr4-121-apphost
extras/apphost-probe/build-sd.sh --grmod /path/to/grmod/fwdc248b.bin dist/gr4-121-grmod-apphost
cargo run --locked -p grkit-cli -- module test --dir extras/apphost-probe
cargo test --locked -p grkit-core --test native_contracts native_menu_contract_preserves_events_icons_and_empty_catalog
```

The output directory must not exist. The bundle contains an experimental ABI 2.8 runtime and `APPPROBE.GRM`; a stock GRKit 1.6.4 runtime cannot load the probe by itself. Desktop tests cover probe pixels and behavior, timer rearming, modal input, and cleanup when the canvas becomes unavailable. They cannot verify the camera's LCD, timing, or native event routing.
