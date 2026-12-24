# S.T.U.N. Runner PC port (work in progress)

S.T.U.N. Runner as a native PC program, without MAME. The arcade's programs (game logic, 3D, drawing, sound) are translated to C
and run on a small stand-in for the arcade board, with the HD graphics and 60 fps of STUN HD60 on top.

**No ROM and no translated game code is included.** You need your own `stunrun.zip` (MAME set `stunrun`, rev 6). The build
translates the programs from that file on your own computer.

- HD picture (1536x1200) with smooth edges, 60 fps, widescreen (16:9)
- CRT look, scanlines, or a plain picture
- Pad support with changeable buttons, pause menu, free play
- Sound from translated sound code and the emulated sound chips

## Build and play (Linux)
Needs gcc 15 or newer, python3, SDL3 and zlib.

    ./play.sh path/to/stunrun.zip

This builds the game the first time (about half a minute) and starts it. If the game cannot find the ROM, it asks for it.
The HD title, map and sky pictures come from the HD pack of the MAME version (`~/mame/hdpack/pack`, or a folder `hdpack` next to the program);
without it the original pictures are shown. A builder for that pack and a Windows version are planned.

Keys: 1 or Enter start, arrows steer, Ctrl or Space fire, P pause menu, F11 full screen, W widescreen, C screen look, H HD on/off,
Y HD 2D graphics, 6 = 60 fps on/off, M sound, - and + volume, 5 coin (free play off), Esc quit.

`NOTES.md` has the technical notes. The replay tests need recordings of the arcade program made with MAME (`tools/capture*`), which are not included.

## Licences
Own code: MIT, like the rest of this repository. `src/hd.cpp` comes from this project's MAME patch (BSD-3-Clause). `src/ymfm`: BSD-3-Clause, `src/ymfm/LICENSE`.
`src/stb/stb_truetype.h`: public domain / MIT. Font Chakra Petch: SIL Open Font License, `src/fonts/OFL.txt`.
S.T.U.N. Runner is a game by Atari Games; this project is not connected to its owners.
