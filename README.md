# DoDonPachi Blissful Death for PlayStation Vita

<img width="3072" height="2779" alt="IMG_20261226_000746" src="https://github.com/user-attachments/assets/27e5af40-7a87-4264-a6c2-745efde2efbd" />

An unofficial PlayStation Vita port of iOS **DoDonPachi Blissful Death** (DoDonPachi Dai-Ou-Jou, CAVE, version 1.0.8).

The port runs the original iOS game code on the Vita through a custom loader that recreates the parts of iOS the game needs. You can play in landscape (YOKO) with physical buttons and side wallpapers, or in portrait (TATE) with the touch screen, just like on the iPhone, or with buttons. It adds an options menu, separate records for every difficulty, an optional Unlock All, the arcade board's speed, and support for the Xbox 360 **Stereo** and **Arrange** soundtracks from your own disc.

> This project contains **no game files** and **no Xbox 360 music**. You need your own copy of the iOS game.

## Features

<p align="center">
  <img width="255" alt="shot_037" src="https://github.com/user-attachments/assets/3122e5e9-ad4a-4bb1-9db5-b9dbfdf0548e" />
  <img width="255" alt="shot_038" src="https://github.com/user-attachments/assets/c9a1eaeb-499e-41bc-a2ff-87119ef6918d" />
  <img width="255" alt="shot_030" src="https://github.com/user-attachments/assets/ae6fed93-8afb-4e83-98a2-dfd6169a7b64" />
</p>

* **Full game:** the two loops with every stage and boss, up to the True Last Boss and the endings; both ships and the three Element Dolls; the four iOS difficulties (Novice, Normal, Hard and Hell); Practice, Custom, Tutorial, History and Local Score.
* **Second loop:** as in the iOS game, it can only be reached in **Hard** and **Hell**. When you earn it, the game asks if you want to keep playing.
* **60 FPS.** During gameplay the CPU runs at **444 MHz**, an official Vita clock speed (no overclocking plugin needed). Menus run at 333 MHz and go up to 444 MHz while they need it.
* **YOKO (Landscape):**

  * Physical controls that move each ship at the arcade game's own speed, including the slower movement while firing the laser.
  * The playfield fills the screen height during play.
  * **7 side wallpapers** (SELECT + R), plus a menu bezel. Your wallpaper stays during the story scenes and Game Over.
* **TATE (Portrait):** turn the Vita either way (SELECT + L) and play with the touch screen, as on the iPhone, or with buttons: the Vita's stick and d-pad turn with the screen, and a Bluetooth controller works held upright. A portrait bezel is shown above and below the game.
* **Options Menu** (press SELECT):

  * Assign SHOT / LASER, BOMB / HYPER, FULL-AUTO, AUTO SHOT and SHOT CHANGE to any of × ○ □ △ L R.
  * **MUSIC**, **GAME SPEED** and **UNLOCK ALL** (see below).
* **Local Score by difficulty**, showing how far each run got (see below).
* **The game's own slowdown is kept** (the iOS *Wait Control* option), as on the original.
* **Touch screen always works.** The on-screen touch icons hide while you use the buttons or a controller and come back when you touch the screen.
* **Screenshots:** **L + R + SELECT** saves a PNG to `ux0:data/daioujou/shots/`.
* **LiveArea Manual:** 21 pages covering story, controls, HUD, items, ships, Element Dolls, weapons, Hypers and the second loop.

### MUSIC

|Setting|Soundtrack|Needs|
|-|-|-|
|**IPHONE**|The music of the iOS game. Default.|Nothing|
|**STEREO (X360)**|The original soundtrack in 48 kHz stereo, clearer and wider than the iPhone version|Your Xbox 360 music file|
|**ARRANGE (X360)**|The Xbox 360 arranged soundtrack|Your Xbox 360 music file|

The change is immediate, even in the middle of a stage. The game's own BGM volume works with all of them. Only the soundtracks found on your memory card are offered. See [Xbox 360 music](#xbox-360-music-optional) for how to add them.

### GAME SPEED

|Setting|Speed|
|-|-|
|**60 (iPhone)**|60 frames per second, as on the iPhone. Default.|
|**59.17 (PCB)**|The refresh rate of the arcade board, about 1.4% slower. The port repeats one picture about every 77, only during play.|

### Local Score

<p align="center">
  <img width="255" alt="shot_014" src="https://github.com/user-attachments/assets/d7d0e8c5-9e44-40b4-b993-b9debcf9f803" />
  <img width="255" alt="shot_000" src="https://github.com/user-attachments/assets/07126d3d-917a-4a42-a3ef-965f03205c31" />
  <img width="255" alt="shot_007" src="https://github.com/user-attachments/assets/d31840dd-12d6-46b9-82f8-741acc17571f" />
</p>

* Records are kept **separately for every difficulty, ship and Element Doll**: 24 in all (the iOS game keeps only 6 and does not say with which difficulty they were made). They are saved in `ux0:data/daioujou/Documents/records.dat`.
* In LOCAL SCORE, **L / R** change the difficulty. The title shows which one you are looking at.
* Each record shows where the run ended: *STAGE 1-1*, *S1-1 BOSS* … *S1-5 BOSS*, *1 ALL* (first loop cleared), *STAGE 2-1* … *S2-5 BOSS1*, *S2-5 BOSS2* (the True Last Boss) and *2 ALL*.
* **Only the first credit counts.** A record keeps the score of your first credit and where that credit ended, so **1 ALL and 2 ALL always mean a one-credit clear**.
* The port does not read the records of the iOS game's own save: its table starts empty.
* The CUSTOM ranking is the game's own and is not changed.

### Unlock All

* **ON:** Practice opens every stage of both loops, all the Tutorial pages are available and continues are unlimited.
* Your save data is **never changed** by this option: turn it **OFF** and your real progress comes back.
* It does not open the game's shop or its paid items.
* The change takes effect the next time the game starts.

## Controls

<p align="center">
  <img width="255" alt="shot_031" src="https://github.com/user-attachments/assets/444265bc-a007-49e9-84ed-d317af54fe75" />
  <img width="255" alt="shot_035" src="https://github.com/user-attachments/assets/2de8a31f-f22f-4f37-a6e6-3a0acc624745" />
  <img width="255" alt="shot_036" src="https://github.com/user-attachments/assets/7ad8c9f6-f2e4-4874-bf09-933b9fcaa038" />
</p>

Default buttons. All of them except START and SELECT can be changed in the options menu.

|Button|In play|
|-|-|
|Left stick / D-pad|Move|
|×|Shot (hold: laser)|
|○|Bomb (Hyper, if you have one in stock)|
|□|Full-Auto (the arcade C button: hold for automatic shot)|
|△|Auto Shot on / off (the iOS automatic fire)|
|R|Shot Change (the iOS shot / laser switch; with Auto Shot on)|
|START|Pause|
|SELECT|Options Menu (pauses the game first)|
|SELECT + R|Next wallpaper (1–7, OFF), YOKO only|
|SELECT + L|Screen: YOKO → TATE 1 → TATE 2|
|SELECT + △|TATE: turn the Vita's stick and d-pad with the screen, or not (see below)|
|L + R + SELECT|Screenshot|

|Screen|Buttons|
|-|-|
|Menus|Stick or d-pad: move the pointer; × touches where it points.|
|History texts|Right stick: scroll.|
|Local Score|L / R: difficulty.|
|Pause|START or ○: Resume. ×: pointer on Quit.|
|"Quit Game?"|×: Yes. ○: No.|
|"Continue?"|START or ×: Yes. ○: No.|

* **TATE 1:** the Vita is turned right, with the d-pad on top. **TATE 2:** the Vita is turned left. Move the ship by dragging anywhere on the screen, or with buttons:

  * The Vita's own **left stick and d-pad are turned with the screen**: up moves your ship up on the screen. × ○ □ △ are not turned; assign them as you like in the options menu.
  * A **Bluetooth controller** added by a plugin as an extra controller (ds34vita, VitaControl, X1Vita...) is never turned, so it works as expected when held upright.
  * If your plugin merges the controller into the Vita's own buttons and your ship moves sideways when you push up, press **SELECT + △** once to stop turning the stick and d-pad (and again to turn them back). The choice is saved.
* **Auto Shot** turns **ON** when you change to TATE (as on the iPhone) and **OFF** when you go back to YOKO.
* Settings are saved in `ux0:data/daioujou/` (`options.txt`, `orient.txt`, `bezel.txt`).

## Requirements

<img width="4096" height="2748" alt="IMG_20261226_000915" src="https://github.com/user-attachments/assets/ec631c9a-cb63-486e-9098-400f98e7d7e2" />

* A PlayStation Vita with HENkaku / h-encore / Ensō. Tested on PCH-2000 and PCH-1000, both on firmware 3.60 with Ensō.
* **kubridge v0.3.1 Hotfix by bythos14** installed (`ur0:tai/kubridge.skprx` listed under `*KERNEL` in `ur0:tai/config.txt`).
* **libshacccg.suprx** extracted to `ur0:data/` (required by vitaGL).
* Your own copy of **DoDonPachi Blissful Death 1.0.8 for iOS** (`.ipa`), the 32-bit version. Other versions, including the later 64-bit one, do not work. The game executable inside it must be decrypted.

  * Apps downloaded from the App Store are locked to the Apple account that bought them (FairPlay encryption), and that locked code cannot run on the Vita.
  * The port checks this on first launch and tells you if your copy is encrypted or a different version.

## Installation

<img width="4004" height="2701" alt="IMG_20261226_001607" src="https://github.com/user-attachments/assets/413f73dd-cb84-4d87-b430-ad7771c63290" />

No PC tools are needed: the port prepares the game files by itself on the first launch.

1. **Extract the IPA.** It is a ZIP file: rename it to `.zip` if needed and extract it. Inside, open `Payload/daioujou.app/`.
2. **Copy the game data.** Copy the whole contents of `daioujou.app/` to `ux0:data/daioujou/app/` on your Vita (for example with VitaShell over USB or FTP). **Important:** if using FTP with apps like FileZilla go to Transfer → Transfer type → Binary (or Settings → Transfers → File Types → uncheck "Treat files without extension as ASCII file").
3. **Install the VPK.** Install `DoDonPachiBlissfulDeath_1.0.vpk` with VitaShell.
4. **Launch** Dodonpachi Blissful Death from the LiveArea. On the first launch the port converts the game executable into `game.bin`. This takes about 12 seconds and only happens once.

The final layout on your memory card should be:

```
ux0:data/daioujou/
├── app/                  (contents of daioujou.app, copied by you)
├── DOJ_Music_X360.xwb    (optional, see below)
├── game.bin              (created on the first launch)
├── Documents/            (save data and records, created automatically)
├── options.txt           (created automatically)
└── log.txt               (created automatically, new on every launch)
```

If something goes wrong, the error is shown on screen and saved in `ux0:data/daioujou/log.txt`.

## Xbox 360 music (optional)

You need the music file of your own copy of **DoDonPachi Dai-Ou-Jou Black Label Extra** for Xbox 360: `dat\sound\ddo_bgm_WaveBank.xwb` (737 MB). No other file of the disc is needed.

**Smaller file (recommended).** The original also has music this port does not use. `DOJ_Music_X360_Tool.bat`, for Windows, makes a smaller file with only the soundtracks you want, with no loss of quality:

1. Drag `ddo_bgm_WaveBank.xwb` onto `DOJ_Music_X360_Tool.bat`. If Windows shows a warning, choose *More info* → *Run anyway*.
2. Choose what to keep: Stereo and Arrange (about 480 MB), only Arrange (267 MB) or only Stereo (213 MB).
3. The tool creates `DOJ_Music_X360.xwb` next to the original, which is not changed. Copy the new file to `ux0:data/daioujou/`.

**Without the tool.** Copy the original `ddo_bgm_WaveBank.xwb` to `ux0:data/daioujou/`. It works the same and only takes more space.

Then start the game, press SELECT and choose the soundtrack in **MUSIC**. If a soundtrack is not offered, the copy may be incomplete: copy the file again. `log.txt` says which soundtracks were found.

## Custom bezels (optional)

The bezels are included in the VPK. To use your own artwork, place a PNG with the same name in `ux0:data/daioujou/`; it takes priority over the built-in one.

* `bezel1.png` … `bezel16.png`: YOKO gameplay wallpapers (1–7 are included). 960×544; the game covers x 276–683, leaving 276 px of artwork on each side.
* `bezel_menu.png`: YOKO menus. 960×544, with 299 px of artwork on each side.
* `bezel_vertical.png`: TATE. 544×960 (portrait). Only the top and bottom 72 px are shown.

## How the port works

<p align="center">
  <a href="https://www.youtube.com/watch?v=081-nPyGA-o">
    <img width="640" alt="Watch Gameplay Video on YouTube" src="https://github.com/user-attachments/assets/4a43fc55-8c95-4156-8f65-cbb7afeed8ac" />
  </a>
  <br>
  <em>Click the image above to watch 60 FPS gameplay on YouTube</em>
</p>

DoDonPachi Blissful Death for iOS is an ARMv7 program: the arcade game's own 68000 code, translated to native code by CAVE, inside an Objective-C app that uses OpenGL ES 1.1, OpenAL, AudioUnit and UIKit. The Vita has the same CPU architecture (32-bit ARMv7), so the original machine code runs natively. The port rebuilds the environment around it.

* **Loader.** On the first launch the port converts the iOS executable into a simple image (`game.bin`), with its relocations and the list of system functions it imports. The loader maps the image into executable memory through kubridge, applies the relocations and connects every import to a Vita implementation.
* **Objective-C runtime.** A small, thread-safe Objective-C runtime reads the game's own classes, methods and selectors and handles message sending, retain/release and autorelease pools. Every message call in the game's code has its own small cache that remembers which method it reached last time.
* **iOS frameworks.** The parts of Foundation, UIKit, CoreGraphics, QuartzCore, AudioToolbox and StoreKit that the game uses are reimplemented in C.
* **Graphics.** The game's OpenGL ES 1.1 calls go through **vitaGL**. In YOKO, the arcade picture is drawn straight at the height of the Vita screen during play, without the intermediate reduction of the iPhone version. In TATE the game's screen is rotated.
* **Physical controls.** The port feeds the buttons into the arcade program's own A / B / C buttons, and moves the ship with the arcade speed of the current ship and Element Doll.
* **Audio.** The music streams through a reimplemented AudioUnit and the sound effects go through OpenAL; both are mixed at 48 kHz in software on their own CPU core, costing well under 1 ms per frame. The Xbox 360 music is read from the memory card while it plays, with the loop points stored in its own file.
* **Save data.** Saves are written atomically, with a backup copy, to `ux0:data/daioujou/Documents/`.

## Known limitations

* Online features (rankings, news, OpenFeint, Game Center) do not work.
* The game's shop shows that the network is offline, so its paid items cannot be bought or restored. The free Custom options work.
* The slowdowns of the original game are kept, as on iOS (Wait Control option).
* Taking a screenshot pauses the game for a second or two while the PNG is saved.

## Changelog

### 1.0

* First release.

## Credits

* **DoDonPachi Dai-Ou-Jou / DoDonPachi Blissful Death** © CAVE Interactive CO., LTD. All rights reserved. This is an unofficial, non-commercial fan project, not affiliated with or endorsed by CAVE.
* Ship speeds were checked against the Xbox 360 version of the original game (White Label).
* The LiveArea manual is based on the Japanese *DoDonPachi Daioujou Rinne Tensei Strategy Guide* (M2), with additional information from [shmups.wiki](https://shmups.wiki).
* **VitaSDK** and the Vita homebrew community.
* **vitaGL** by Rinnegatamante.
* **kubridge** by bythos14.
* **stb\_image, stb\_truetype and stb\_image\_write** by Sean Barrett (public domain / MIT).
* **Fonts:** Liberation Sans Bold (SIL Open Font License) and IPAGothic (IPA Font License); license files are included in the VPK.
* **touchHLE**, used as a reference to compare the port's behaviour with the original game.
* Port by nahucirujano.
