# DOOM and Pokémon Red on a Ricoh GR IV

I wanted to be able to hand someone my camera, have them press the little ADJ lever on the back, go past ISO, white balance and whatever else I happened to have there at the time, and find DOOM.

I also wanted to keep using it as my camera. Which, oddly enough, is where most of the work went.

If you're here for the commands, [start with the firmware check](#building-the-card). If you're here because you have a GR IV and it says 1.21, please read the next bit first.

## The trouble with counting to seven

I'd already used [Ricoh-GRMod](https://github.com/Maxwooow/Ricoh-GRMod/tree/4ecf06308941e286ac844dbe5d921f4a9c22db02) to change two things. I wanted the **Exposure Preview** switch, so I could see what I was framing when shooting with flash, and **seven shortcuts in ADJ** instead of five. My particular export also has GRMod's settings guard, and no Direct Flash. The camera still says 1.21.

Now picture the little strip of icons. On the original camera you go right from the fifth one and you're back at the first. That's a lovely place for [GRKit](https://github.com/ahonn/GRKit/tree/v1.6.4) to put its own menu. Except that on mine, right from the fifth one ought to take me to the *sixth*.

It wasn't a matter of changing a 5 to a 7. GRMod had moved the lists of icons and frames, squeezed the icons closer together, and left movie mode at five. It had also put code in a stretch of memory the stock GRKit build expected to be available. Both firmwares said 1.21. They disagreed about what was in that space.

So this fork builds a separate, much smaller selection of GRKit features for that exact export. In stills it lets the camera navigate its own seven slots. When the selection would wrap around, it slips GRKit in between the last usable slot and the first. That way it works even if the camera skips a disabled shortcut. The two games live *inside* that one entry. Neither costs me an ADJ shortcut.

GRMod still owns Exposure Preview and the extra settings. The card doesn't add them, and this build doesn't try to put the usual GRKit effects and Customize menu on top of them. If you're curious, here's [the comparison of the two firmwares](../extras/apphost-probe/grmod-121-compat.md) and [the little bit of C that lays out the strip](../runtime/adj_layout.h).

## From a green square to DOOM

The first thing that ran was [a green square](../extras/apphost-probe/README.md). Could I move it with the buttons? Could I give the buttons back? Fairly important, that second one.

The part both games share is called the *host*. It gives the game somewhere to draw, tells it which buttons are down and how much time has passed, and feeds the speaker. On exit it hands the screen and controls back to the camera. That distinction between a button being pressed and a button *still being down* became painfully obvious the first time I tried to walk down a corridor in DOOM.

**DOOM** runs a C port called [PureDOOM](https://github.com/Daivuk/PureDOOM). The maps, graphics, sounds and music live in a separate file called a WAD. The shareware WAD alone is about 4 MiB. An ordinary GRKit module gets 64 KiB for code and read-only data. So we gave these particular apps more room, and DOOM borrows about 9 MiB from the memory the camera normally uses for pictures. It gives it back when you leave. The picture fills the height of the LCD, with a little black on either side.

Getting the music to play and getting it to sound like the DOOM I remembered were two different problems. The version I heard on the camera had perfectly good sound effects and fairly awful music. The latest build has the computer work out which notes the old Sound Blaster would have played, with which instruments, and when. The camera gets [a list of timed instructions](../extras/doom-classic/README.md#audio) for an emulated sound chip. It plays the music as you go.

**Pokémon** is a different arrangement. I didn't port Pokémon. I put a Game Boy in there, courtesy of [Peanut-GB](https://github.com/deltabeard/Peanut-GB). As far as the emulator is concerned, the cartridge is plugged in when you build it. To change games you rebuild that one module. Each little square on the original screen gets a three-by-three square on the Ricoh. No stretching.

For a while both games were covering up the live picture. Switching to [the camera's own playback mode](../extras/apphost-probe/playback-host.md) meant the camera could stop live view and put the lens away in its own time, the way it does when you're looking through yesterday's photos. Neither game has to know how to move a lens. I saw it retract. I haven't measured the difference in battery life.

## Building the card

This is for a **standard Ricoh GR IV already running the matching GRMod firmware**. Not stock 1.21, not another GR model, not a promise that ticking similar boxes in a newer GRMod will produce the same file. The games run from an SD card. This build doesn't install GRMod or flash the camera.

### 1. Check the file you kept

Use the modified `fwdc248b.bin` you actually installed. Keep it and your cartridge dump outside the checkout. From the root of this fork, on Linux, set these paths to your own files:

```sh
fw="$HOME/gr4-inputs/fwdc248b.bin"
rom="$HOME/gr4-inputs/Pokemon Red.gb"
sha256sum "$fw"
```

The first column has to be exactly:

```text
b631db52b355274163845abe676d9f040239b17374e7d5090a3c17577147942f
```

If it differs, stop here. The builder checks the file and the installer checks the running camera separately. A matching filename tells you very little. **The firmware file stays on the computer.**

Use an unzipped `.gb` file you're entitled to use. I played Pokémon Red. **Skip this next block if you're using a real cartridge dump.** Otherwise you can substitute a little scrolling test pattern:

```sh
mkdir -p target
rom="$PWD/target/pattern.gb"
python3 extras/gameboy/make-test-rom.py "$rom"
```

### 2. Build both games together

You'll need Git, Bash, GNU coreutils, Python 3, Rust 1.92 or later with Cargo, a C compiler, Clang with ARM support, `ld.lld`, `pkg-config`, SDL3 and SDL2 development files, `liblz4` and `qemu-arm` (QEMU user mode). Yes, both SDLs. The first script builds a desktop version with SDL3. The tool that prepares the music uses SDL2 headers. Neither goes on the camera.

```sh
extras/doom-classic/build.sh
```

That fetches a specific revision of PureDOOM under `target/`. Its checkout already has the shareware `doom1.wad` the builder expects. You don't have to go looking for one. The next step also fetches pinned audio tools, so leave the network on for the first build.

```sh
wad="$PWD/target/doom-classic/puredoom/doom1.wad"
out="$PWD/dist/arcade"
mkdir -p dist
extras/doom-classic/build-arcade-sd.sh "$fw" "$wad" "$rom" "$out"
```

Pick a **new** output directory each time. The [combined builder](../extras/doom-classic/build-arcade-sd.sh) won't overwrite one. It builds the matching SD runtime, checks that both games fit together, and runs each module under ARM emulation before it moves the result into place. It's testing the games against a stand-in for the camera, not testing your camera. It doesn't write to a card.

You should end up with these two folders:

```text
dist/arcade/
├── SCRIPT/
│   ├── STARTUP.TTL
│   └── GRKIT/             the loader and the matching runtime
└── GRKIT/
    ├── DOOMOPL.TXT
    └── MODULES/
        ├── DOOM.GRM
        └── GAMEBOY.GRM
```

`SCRIPT/GRKIT` and `GRKIT` are two different directories. Keep them that way.

### 3. The first boot is a separate thing

Read the [recovery notes](../resources/RECOVERY.md) first. This is experimental software and the camera can hang at startup. Use a spare card, back up your pictures and saves, and keep firmware updates off the card. Don't mix these folders with another GRKit installation.

If the camera already runs SD scripts, **skip this paragraph**. On mine I enabled them separately, before putting the games on the card. From a GRKit package for the standard GR IV, I used only `00078560.636` and `DEVELOP.MOD` from `SD_ROOT/` at the root of an otherwise empty card. With the camera off, insert the card, hold MENU and turn it on. Wait for **Mode Set Command → Complete** and automatic power-off. Remove those two files from the card. If you don't see that confirmation, stop. The [SD script setting](../crates/grkit-core/src/runtime/files.rs) stays enabled even when you remove the card. The arcade builder doesn't include these files or change that setting.

With the camera off, put the two folders **inside** `dist/arcade/` at the root of the spare card. Eject it properly. Insert it, start normally in stills mode, and give it up to 30 seconds the first time. No MENU this time.

Press **ADJ**, go right past the last usable native shortcut, and look for **GRKit**. Mine uses a regular camera icon. Pick **DOOM** or **Game Boy**, select **Run**, and press **OK**. Give the lens a little while.

## Once you're in

| On the Ricoh | DOOM | Game Boy |
| --- | --- | --- |
| Direction pad | Walk and turn | Direction pad |
| OK | Fire | A |
| Fn | Open a door or use a switch | B |
| + or DISP | — | Start |
| − | — | Select |
| Dial | Volume | Volume |
| Hold MENU for half a second | Return to shooting | Return to shooting |

A tap on MENU won't kick you out. If it's quiet, check the camera's own sound volume too. DOOM starts over each time. Holding DISP **while selecting Run** deliberately uses the old live-view overlay instead of the gallery.

### Before you get too attached to your Pokémon

Save in the game, wait a moment, then hold MENU to leave. Reopen it after a power cycle and check that you can **Continue**. Do that early.

I learned that the game telling me it had saved and the camera having written a file were two entirely different things. The first version could overwrite a file, which is of little help if you've never saved before. The current one creates the file and reads it back to check it. A thin red line above the picture means the write failed. Leave the game open so it can retry. I haven't confirmed that last fix on the camera yet.

It alternates between `GRKIT/<key>.SV0` and `GRKIT/<key>.SV1`. Back up both if present. The key comes from the contents of the ROM, not its filename. Changing even a few bytes can give you a different save. Don't replace the entire `GRKIT` folder on an old card without looking inside it first.

### If nothing shows up

Turn the camera off and try starting it without the card. Keep `SCRIPT/GRKIT/INSTALL.ERR`, `GRKIT/BOOT.TXT` and `GRKIT/REPORT.TXT` if they exist. Error **49** means the running firmware didn't match. Don't bypass it. Removing the card removes the games from the next boot, not GRMod or the SD script setting.

## What stays on my computer

The source tree is one thing. The contents of the card are quite another. `GAMEBOY.GRM` contains the entire cartridge. `DOOM.GRM` contains the WAD and music prepared from it. The generated runtime can contain [firmware identification bytes](../resources/LICENSES.md). Keep the firmware, ROMs, WADs, saves, `target/`, `dist/` and card images out of anything you publish.

GRKit is [MIT](../LICENSE). The [Game Boy notes](../extras/gameboy/README.md#tests-and-attribution) cover Peanut-GB, SameBoy and the test utilities. The DOOM sources marked `GPL-2.0-only` or `GPL-2.0-or-later` use the [GNU GPL v2](../extras/doom-classic/COPYING), with the later-version option where indicated. None of those licenses gives you the rights to someone else's game data.
