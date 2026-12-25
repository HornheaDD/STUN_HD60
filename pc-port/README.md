# S.T.U.N. Runner PC port

S.T.U.N. Runner as a native PC program, without MAME. The arcade's programs (game logic, 3D, drawing, sound) are translated to C
and run on a small stand-in for the arcade board, with the HD graphics and 60 fps of STUN HD60 on top.

- HD picture (1536x1200) with smooth edges, 60 fps, widescreen (16:9)
- CRT look, scanlines, or a plain picture
- Pad support with changeable buttons, pause menu, free play
- Sound from translated sound code and the emulated sound chips

## Play
Download one file from the [releases](https://github.com/HornheaDD/STUN_HD60/releases/tag/pc-v1.0) and double-click it:

| System | File |
|---|---|
| Windows 10 / 11 (64 bit) | `STUN-Runner-windows-x64.exe` |
| Linux, AppImage | `STUN-Runner-x86_64.AppImage` |
| Linux, plain program (no AppImage or FUSE needed) | `STUN-Runner-linux-x86_64` |

**You need your own `stunrun.zip`** (MAME set `stunrun`, rev 6). No ROM and nothing made from it is included. The game looks for it next to
itself, in Downloads, Desktop and Documents, and in the usual MAME ROM folders; if it is not there, it asks. It keeps a copy, so this happens once.

On the first start the HD title, map and sky pictures are made on your PC while you play (about a minute with a mid-range graphics card; needs Vulkan).
Without Vulkan the original pictures stay, everything else is the same.

Linux: the file must be allowed to run (file properties, or `chmod +x`). Any 64-bit system from about 2020 on works (glibc 2.30).
Windows: the program is not signed, so Windows may show a warning the first time ("More info", then "Run anyway").
Settings, scores and pictures are in `~/.local/share/stunrunner-pc` or `%APPDATA%\stunrunner-pc`.

Keys: 1 or Enter start, arrows steer, Ctrl or Space fire, P pause menu, F11 full screen, W widescreen, C screen look, H HD on/off,
Y HD 2D graphics, 6 = 60 fps on/off, M sound, - and + volume, 5 coin (free play off), Esc quit.

## Build
On Linux, with gcc 15 or newer, python3, SDL3 and zlib: `./play.sh path/to/stunrun.zip` translates the programs from your ROM, builds the game with gcc (about half a minute) and starts it.
The release files are made by `tools/build_public.sh`. They hold the translator itself (`src/translate.cpp`) and the small compiler TinyCC, and translate your ROM in memory at every start (half a second).

`NOTES.md` has the technical notes. The replay tests need recordings of the arcade program made with MAME (`tools/capture*`), which are not included.

## Licences
Own code: MIT, like the rest of this repository. `src/hd.cpp` comes from this project's MAME patch (BSD-3-Clause). `src/ymfm`: BSD-3-Clause, `src/ymfm/LICENSE`.
`src/stb/stb_truetype.h`: public domain / MIT. Font Chakra Petch: SIL Open Font License, `src/fonts/OFL.txt`.
Parts in the release files: `package/LICENSES.txt`.
S.T.U.N. Runner is a game by Atari Games; this project is not connected to its owners.
