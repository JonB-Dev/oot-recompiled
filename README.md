<h1 align="center">
  <a href="https://www.ootrecompiled.com/"><img src="https://www.ootrecompiled.com/brand/logo-animated.svg" alt="OoT: Recompiled" width="420"></a>
</h1>

<p align="center">
  <a href="https://www.ootrecompiled.com/"><b>www.ootrecompiled.com</b></a><br>
  <a href="https://www.ootrecompiled.com/#releases">Download</a> ·
  <a href="https://www.ootrecompiled.com/install/">Install guide</a> ·
  <a href="https://www.ootrecompiled.com/features/">Features</a> ·
  <a href="https://www.ootrecompiled.com/gallery/">Gallery</a> ·
  <a href="https://www.ootrecompiled.com/videos/">Videos</a> ·
  <a href="https://www.ootrecompiled.com/faq/">FAQ</a> ·
  <a href="https://www.ootrecompiled.com/roadmap/">Roadmap</a>
</p>

A static recompilation of a Nintendo 64 game's NTSC-U 1.0 release into a native Windows program.
The game's machine code was translated into C ahead of time and compiled for the PC, so nothing
imitates the console while you play. You supply your own ROM; the program checks it and reads it
from wherever you keep it.

<p align="center">
  <img src="https://www.ootrecompiled.com/media/images/pairs/forest-meadow-after.aa3890d8.jpg" alt="A forest clearing with ray traced lighting and a texture pack: a cliff's long shadow across the grass, bark on a great trunk, and fireflies in the air" width="100%">
</p>

Author: `Jonathan Barnes`
License: GPL-3.0 (see `COPYING`)

## Status

**Version 0.7.0, released, and maintained.** New versions keep coming with fixes, quality of life
updates and new features. An installed copy fetches and installs them for you once you allow it; a
portable copy tells you when one is out. What every release changed, and what is being worked on
next, is on the [roadmap](https://www.ootrecompiled.com/roadmap/).

## Contributions

The source is open, but I don't accept edits to the code in this repository from others, and pull
requests are turned off. I maintain it on my own and will keep doing so, to hold it to my own
standards and to keep the website, the releases and the roadmap in step with each other. If you want
a change for yourself, fork the repository and make it in your own copy; the GPL-3.0 license allows
that. Bug reports and feature requests are welcome on the website's
[feedback page](https://www.ootrecompiled.com/feedback/).

## What it does

- [Ray traced lighting](https://www.ootrecompiled.com/features/ray-traced-lighting/): light is
  followed through each scene instead of keeping the shadows the game painted on. The sun casts
  shadows of everything in its way, and the game's own torches and fairies light the rooms around
  them.
- [Picture](https://www.ootrecompiled.com/features/picture/): widescreen that shows more of the
  world rather than stretching it, your own resolution, downsampling, antialiasing, a longer draw
  distance and frame rates up to 240.
- [Texture packs](https://www.ootrecompiled.com/features/texture-packs/): higher resolution
  textures made by other people, chosen by name in the settings. The one in the pictures is
  [OoT Reloaded](#the-texture-pack).
- [Save states](https://www.ootrecompiled.com/features/saved-moments/): F6 saves the whole game as
  it stands, mid conversation, in the pause menu or in a cutscene too, and F9 brings back the newest
  exactly as it was, with autosaves on a timer and picking up where you left off.
- [Camera](https://www.ootrecompiled.com/features/camera/): a free camera on the right stick, a
  camera set further back or held at one distance, and each stick turning the way you want.
- [Controllers](https://www.ootrecompiled.com/features/controllers/): Xbox, PlayStation and Switch
  controllers and most others, with rumble, gyro aiming and bindings of your own.
- [HUD controls](https://www.ootrecompiled.com/features/hud-controls/): a HUD that fades when you do
  not need it, with each part sized and placed as you choose.
- [Photo mode and screenshots](https://www.ootrecompiled.com/features/photo-mode-and-screenshots/):
  freeze the game, move the camera around the moment, and save a PNG up to 4K.
- [Video recording](https://www.ootrecompiled.com/features/video-recording/): record what you play
  to an MP4, with the game's sound and your microphone if you like.

Every setting, and what it does, is on the [settings page](https://www.ootrecompiled.com/settings/).

## Pictures

The same view as the console drew it, at 320 by 240 and four by three, and with ray traced lighting
and a texture pack:

<table>
  <tr>
    <td width="50%"><img src="https://www.ootrecompiled.com/media/images/pairs/kakariko-wall-shadow-before.9a93419d.jpg" alt="A village under a stone wall, as the console drew it, at 320 by 240 and four by three"></td>
    <td width="50%"><img src="https://www.ootrecompiled.com/media/images/pairs/kakariko-wall-shadow-after.a8b430ad.jpg" alt="The same view with ray traced lighting and a texture pack"></td>
  </tr>
  <tr>
    <td align="center">Original</td>
    <td align="center">Ray traced, with the OoT Reloaded texture pack</td>
  </tr>
  <tr>
    <td><img src="https://www.ootrecompiled.com/media/images/pairs/temple-altar-after.11dd3a2b.jpg" alt="The altar in a stone hall, with ray traced lighting and a texture pack"></td>
    <td><img src="https://www.ootrecompiled.com/media/images/pairs/fire-temple-bridge-after.750f337a.jpg" alt="A bridge over lava, with ray traced lighting and a texture pack"></td>
  </tr>
  <tr>
    <td><img src="https://www.ootrecompiled.com/media/images/pairs/field-sunset-ride-after.61e948d3.jpg" alt="Riding across an open field at sunrise, with ray traced lighting and a texture pack"></td>
    <td><img src="https://www.ootrecompiled.com/media/images/pairs/ranch-fence-shadow-after.4ba944db.jpg" alt="Riding along a fence, the horse's shadow on the track"></td>
  </tr>
</table>

More views, each as the console drew it beside the traced version, are in the
[gallery](https://www.ootrecompiled.com/gallery/).

## The texture pack

The pictures above use **OoT Reloaded**, a texture pack by GhostlyDark and the artists named in its
readme. It has a version made for RT64, the renderer this program is built on, so it works here too.
All credit for it is theirs. It isn't included with the program and isn't hosted here or on the
website; download it from its author.

- [OoT Reloaded on GitHub](https://github.com/GhostlyDark/OoT-Reloaded), and its
  [latest release](https://github.com/GhostlyDark/OoT-Reloaded/releases/latest) (take the rt64
  version)
- [GhostlyDark on GitHub](https://github.com/GhostlyDark)
- [Texture packs](https://www.ootrecompiled.com/features/texture-packs/) on the website: where packs
  go, the two rows that control them, and frames from the pack around the game
- [Setting up OoT Reloaded](https://www.ootrecompiled.com/#packs), on the website's home page

To use it:

1. Download the rt64 version from the latest release. It comes in parts; the first part opens with
   7-Zip, and inside is one .rtz file.
2. Put that .rtz file in the `texture-packs` folder as it is, without unpacking it. The single file
   performs best. The Texture packs row on the Your files screen opens the folder.
3. Start the program, open Graphics (on the launcher, or F1 in play), and choose the pack on the
   Texture pack row. The folder is read at start, so a pack added while the program runs appears
   after a restart.
4. Texture detail starts on Quarter, so the pack loads light on any graphics card. Raise it once the
   game runs well.

## Videos

I'm recording a full playthrough in my free time, and each part is added to the
[playthrough playlist](https://www.ootrecompiled.com/videos/playthrough/) as it's finished.
Everything published so far is on the [Videos page](https://www.ootrecompiled.com/videos/).

## Installing it

### What it needs

| | |
|---|---|
| Windows | 10 or 11, 64 bit |
| Graphics | NVIDIA or AMD, on Direct3D 12 with Shader Model 6, or on Vulkan |
| Processor | x86-64 with SSE4.1 |
| Your own ROM | NTSC-U 1.0, as .z64, .n64 or .v64 |
| For ray traced lighting | DirectX Raytracing on Direct3D 12 (optional) |
| Anything else to install | Nothing: its runtime comes with it |

### Two downloads

Both are signed, and neither needs administrator rights. Both are in the
[releases section of the website](https://www.ootrecompiled.com/#releases).

- **Setup** installs into `AppData\Local\OoT Recompiled`, or a folder you choose, with a Start
  menu entry and a desktop shortcut if you want them. It is listed in your installed apps, and once
  you allow it, it fetches new versions and installs them for you.
- **Portable** is a zip holding one folder. Put it anywhere, even on a USB stick. It keeps its
  settings and saves beside itself, installs nothing, and tells you when a new version is out.

### With Setup

1. Run `OoT-Recompiled-<version>-windows.exe`.
2. Choose the folder. It suggests `AppData\Local\OoT Recompiled`; Browse puts an
   `OoT Recompiled` folder inside the one you pick, and a path you type is used exactly as typed.
3. Choose the shortcuts: a Start menu entry and a desktop shortcut, both ticked to begin with.
4. Install, then start it from the last screen, or later from the Start menu.

### With Portable

1. Unzip `OoT-Recompiled-<version>-windows.zip` wherever you like.
2. Run `OoTRecompiled.exe` inside the folder it made. Everything it writes stays in that folder.

### The first launch

1. It asks whether to check for updates. Nothing goes over the network until you say yes, and you
   can change it later in Settings.
2. Point it at your ROM. Put the ROM beside the program and it finds it by what is in the file,
   whatever the file is called. Or drop the file on the window, or press Enter on the ROM row to
   browse for it.
3. It checks the file's checksum before it uses a byte of it, and the ROM row says whether the file
   is valid, with its region and version. Only the path is remembered; the file is read from where
   you keep it every time.
4. Choose Play. An installed copy asks once whether to keep a copy of the ROM beside it; the
   original is never moved.

Where every file goes, how updates work and how to uninstall it are in the full
[install guide](https://www.ootrecompiled.com/install/).

## Supported systems, hardware and ROMs

- **Operating systems.** Windows 10 and 11, 64 bit. Only Windows is built and tested, so a Mac,
  Linux and the Steam Deck are not supported today. Linux comes first, then macOS; each gets a plan
  of its own before any of it is built, and there is no date yet.
- **Graphics cards.** NVIDIA and AMD, officially supported for AMD as of 0.6.3. RT64, the renderer,
  runs some cards through Vulkan rather than Direct3D 12, such as the Radeon RX 9000 series and
  some RX 7000 cards. On those the game draws its own lighting and shadows for now, and screenshots
  and video recording wait for a later release. Ray traced lighting on Vulkan is coming soon.
- **Ray traced lighting.** Optional. It needs a card with DirectX Raytracing, with the game drawing
  through Direct3D 12. Without it the game draws its own lighting and shadows, as the console did.
- **Controllers.** The keyboard, and Xbox, PlayStation and Switch controllers with their buttons
  named the way the controller names them, plus most others SDL knows. Gyro aiming works on a
  controller with a gyroscope, such as a PlayStation 4 or 5 controller or a Switch Pro Controller.
  One player: the first controller connected drives the game, together with the keyboard.
- **ROM versions.** NTSC-U 1.0 only, in any of the three byte orders (.z64, .n64, .v64). Other
  versions are refused with a message naming the version. Support for the later NTSC revisions and
  for PAL is planned, each one a translation of its own, with no date yet.

## More on the website

- [Install guide](https://www.ootrecompiled.com/install/): both downloads, the first launch, where
  every file goes, updating and uninstalling
- [FAQ](https://www.ootrecompiled.com/faq/)
- [Gallery](https://www.ootrecompiled.com/gallery/)
- [Videos](https://www.ootrecompiled.com/videos/), and the
  [playthrough playlist](https://www.ootrecompiled.com/videos/playthrough/)
- [Features](https://www.ootrecompiled.com/features/) and
  [settings](https://www.ootrecompiled.com/settings/)
- [Roadmap](https://www.ootrecompiled.com/roadmap/): what shipped in each release and what comes
  next
- [How it's made](https://www.ootrecompiled.com/how-its-made/)
- [Blog](https://www.ootrecompiled.com/blog/)
- [Feedback](https://www.ootrecompiled.com/feedback/): feature requests and bug reports
- [Credits and license](https://www.ootrecompiled.com/credits/)

## What this is

`N64Recomp` translates the MIPS machine code in a ROM into C. That C is compiled and linked against
`N64ModernRuntime`, which implements the N64 operating system in software, and `RT64`, which renders
the game's display lists through Direct3D 12 or Vulkan. Changes to game behavior are written as
ordinary C, compiled to MIPS, and linked ahead of the recompiler output, so the linker substitutes
them for the original functions.

The approach follows the Zelda 64: Recompiled project, which did the same for Majora's Mask.

## What this is not

**No game code or game assets are included here, and none ever will be.** This repository contains
build configuration, tooling, patches and glue. The ROM is an input that the person running the
build supplies from their own copy; everything the recompiler produces from it is excluded from
version control. The pictures above are shown from the website and are not in this repository.

Builds ARE distributed, as signed Windows releases, and they contain the recompiled translation
of the game's code in the same way the reference project's releases do. The person running one
still supplies their own copy of the game: the program asks for it on first launch and verifies
its checksum before reading anything. Nothing derived from a ROM is in this repository.

## Building it

You need your own copy of the game. The build reads it, verifies its checksum, and translates the
machine code in it; nothing derived from it is written back into this tree.

1. Install the requirements below.
2. `git clone --recurse-submodules` this repository. The submodules are pinned by commit and are
   not optional: the runtime and the renderer are two of them.
3. Build the decompilation inside WSL to produce the symbol tables (`OoTRecompSyms/`).
4. Configure and build with CMake and Ninja, using clang from the Visual Studio LLVM component.

Every path in every command needs quoting if your checkout directory contains spaces.

## Requirements for building

- Windows 11, with a GPU supporting Direct3D 12.0 and Shader Model 6, and a CPU with SSE4.1
- Visual Studio 2022 with Desktop development with C++, the C++ Clang Compiler for Windows, and
  C++ CMake tools for Windows
- CMake 3.20+, Ninja, make, git, Python 3.10+
- WSL2 with Ubuntu, for building the decompilation that supplies the symbol tables
- Your own copy of the game

## Layout

```
config/           recompiler configuration
OoTRecompSyms/    symbol tables exported from the decompilation
patches/          C compiled to MIPS, replacing original functions
src/              our native C++
tools/            Python build tooling
lib/              vendored dependencies, pinned by commit
upstream/         read-only reference clones (not committed)
```

## How this was built

This was built with AI assistance. The design, the decisions and the review are the author's; a
large part of the code was written with an AI assistant working from those decisions, and every
line of it was read, built and tested before it shipped. It is said here rather than left to be
inferred.

## Credits

Built on work by others, all of it doing the hard parts:

- **N64Recomp** and **N64ModernRuntime** by Wiseguy and contributors
- **RT64** by the RT64 contributors
- **Zelda 64: Recompiled**, the reference implementation this project is modeled on
- **`zeldaret/oot`**, the decompilation that supplies the symbol tables

## License

GPL-3.0. This project models its structure on Zelda 64: Recompiled, which is GPL-3.0, so the
obligation is inherited rather than chosen. Dependencies under MIT (N64Recomp, RT64, RmlUi, lunasvg)
are compatible.
