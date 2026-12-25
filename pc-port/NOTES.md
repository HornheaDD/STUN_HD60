# S.T.U.N. Runner PC port: working notes
Goal: standalone PC game. User's decision (2026-12-23): translate the original code to C. Format notes: ~/mame/CLAUDE.md.

## Milestone 1 DONE (2026-12-23): 3D engine in C, bit-exact, no MAME
- tools/dsp2c.py translates the game's ADSP-2100 program (26 routines, 2146 instructions) to src/gen/dsp_gen.c; runtime = src/dsp.h.
  dsp_run_job() = one frame of 3D: input dm[] (camera 0x1FE6.., objects 0xA00.., stride 0x18 words), pm[0x1000+] tables,
  model ROM (sim); output = polygon list out[] (out[0] = words, list from out[1]). Host hook on_more = 68010 refills the object table.
- test.sh: replays recorded jobs; every port write in order + final DM/PM must be equal. Levels 0-23, normal, Advanced, attract, nosteer.
  Registers carry over between jobs (saved leftovers show up in DM 0x932 otherwise). Forced levels 24/25 hang the game (no captures).
- tools/shot.sh + tools/render_check.py: same-run video-memory list, palette and MAME screenshot. 7/7 lists identical; pixels identical
  except what the quick viewer does not draw/know: boost wireframe (mode 3), text on top, palette flashes between snapshots.
- Not executed by the recordings: about 5% of the generated lines (f_0847/0869/087A/0887 and rare branches).
- private/ (ROM data, ~1.6 GB recordings, regenerate with tools/capture.sh) and build/ are git-ignored. src/gen is ROM-derived code.

## Milestone 2 DONE (2026-12-23): game logic (68010) in C, step-exact against the arcade
- tools/m68k2c.py: main.bin + private/code_hints.txt -> src/gen/game00-11.c, game_table.c (622 routines, 39179 instructions).
  Runtime src/m68.h. One C function per routine: f_XXXXXX(R, pc) starts at pc and returns the address to continue at, so restarts,
  odd returns and interrupts work without C stack tricks. Unknown addresses call m68_bad (never silently wrong).
- Test: tools/capture_cpu_all.sh other|levels (records every RAM/hardware access + registers at each interrupt),
  tools/build_game.sh, tools/replay_all.sh. 34 recordings (boot, attract, start, normal, Advanced, levels 0-23; ~9 min of game):
  428,145,054 accesses and 152,067 interrupts identical in order, address, size and value. Wrong-carry sabotage is caught.
- 23057 of 39179 instructions have run in a recording. The rest is translated but unproven (rare paths, test/service code, some may be data).
  Best way to raise it: record a human playing with tools/capture_cpu.lua's recorder.
- m68k interrupt order in recordings: vector fetch first, then the frame (format word, PC, SR).

## Milestone 3 DONE (2026-12-24): drawing program + hardware layer = the game runs by itself, no MAME (no sound yet)
- tools/gsp2c.py: TMS34010 program (private/gsp_ram.bin) -> src/gen/gsp_gen.c (1767 instructions, one switch, entry at any pc). Runtime src/gsp.h/.c.
  Test: tools/capture_gsp_all.sh + tools/replay_gsp.sh: 33 recordings, 327,301,798 accesses + 15,780 interrupts + final video memory all identical.
  FFF40000-402FF (one-time startup) is reused as a text buffer later. Computed jumps: tables FFF470E0 (16) and FFF47390 (4), line routines FFF45C60/45DF0.
- src/board.c: memory map, interrupts, timing. Time unit 1/120 MHz; slices of 4 us; each program has a cycle budget (cyc) and returns its pc when
  it is used up. 68010 cycles from tools/m68k_cycles.txt (255 = not on this CPU). 3D job: 68010 writes DM 1FFF = 0 to start (FFFF = idle); computed at once,
  "done" interrupt after d->cyc cycles; dsp_more() runs the rest of the machine while the game refills the object table.
- tools/build_port.sh builds build/stunrunner (src/main.c, SDL3; play.sh starts it) and build/headless (pictures, LEV/AY/SEED/ATTRACT/SOUND/PCS env).
  Settings/high scores: ~/.local/share/stunrunner-pc/settings.nv.
- Checks: screens pixel-identical to MAME at frames 500-1200 (port runs 1-6 frames ahead); 33 3D jobs per 100 frames = 20/s; ~25x real time.
  tools/stress.sh: 56 runs x 150 s (all levels, Advanced, 30 random players): no untranslated code. Forced level 24 restarts itself (hangs the arcade too).
- Original bug: divide by zero at 0375CC -> 023E30 when an object is at distance 0 (arcade reboots). Port skips the division (m68_exc vec 5).
- Coins/start/stick are read by the 68010 directly, DUART unused, so the sound board is not needed to play. Sound commands arrive in board_sound().

## Milestone 4 DONE (2026-12-24): HD + 60 fps in the port
- src/hd.cpp/.h = HD renderer of STUN_HD60 (harddriv_v.cpp) without MAME: 3x5 (1536x1200), 2x2 AA, HD images (private/hdpack, copy of the mod's 35-image
  pack), xBR text. The first-run pack builder (Real-ESRGAN) is NOT ported; without a pack the original pictures are used. main.c uses hd_picture_async (worker thread, +1 frame).
- src/interp.cpp = C++ version of stunrun-interp60.lua (job matching/lerp, model morph, picture glide), different scheduling: the real machine is never
  touched. At each list the drawing chip starts on, its whole state is copied (it_draw_start); every shown frame (t = 0, 1/3, 2/3) = 3D program on a copy with
  the lerped upload + that drawing chip copy (board_draw_copy). NOMORPH=1 turns the morph off.
- Doubled picture (user's video): interrupts must be taken DURING long blits (gsp.h PAUSE), else the display address is set mid-screen.
- Clocks: drawing chip x4, 3D chip x8 (steady 20 steps/s; stock drops to ~17). Main CPU must stay x1: faster = text written into a list the drawing chip has not
  read yet (header wait value 0x4000) -> lockup -> the game's own reboot.
- Checks: ITCHECK=1 (t=0 copy vs real frame): 29,247 of 29,304 identical, the other 57 are about one per run (seed 0: flip 133, not investigated).
  60.0 different pictures/s in play (IT=0: 20). Window: 60.2 fps, 1 late of 1800. env for headless: HD=1, IT=0, STOCK=1, F0=first picture.
- Keys: H = HD, Y = HD 2D graphics, 6 = 60 fps (saved in video.txt next to settings.nv).

## Milestone 5 DONE (2026-12-24): sound
- tools/snd2c.py: 6502 program (private/snd.bin = 136070-2123.10c) -> src/gen/snd_gen.c (3555 instructions). Runtime src/snd6502.h. Addresses that were not translated are run
  by a generic version made from the same table (never needed so far; the game prints the count). Vectors: NMI 57E3 (command), IRQ 41C1 (250 Hz + YM timers), reset 4000.
- src/chips.h: YM2151 = ymfm (src/ymfm, BSD-3, licence there), OKI6295 (private/oki.bin = 2124-2127), mixer, resampling as in MAME. src/sound.cpp/.h: the board (JSA II) and its link to the 68010.
- The answer interrupt (level 4) and the "command not read yet" bit (A80000 bit 15) are real now; the sound program's NMI waits for its last answer to be read.
- Test: tools/capture_snd_all.sh (26 runs from power-on, 1.6 GB), tools/build_snd_test.sh, tools/replay_snd.sh: 151,273,514 accesses exact, 25,228,106 access times exact to the cycle, 2,709,621 chip
  status reads equal; OKI samples 100% identical, YM 99.98% (rest: a write landing one sample earlier/later). Mix differs from MAME only at volume changes (MAME applies them to a whole 20 ms block).
  tools/compare_sound.py: free-running port vs recording (commands, loudness). headless: WAV=file, SOUND=1.
- Attract mode is silent on the arcade too (recording: zero).
- main.c: ~50 ms of sound waiting, speed corrected by up to 0.5%; M = sound on/off, - / + = volume (second line of video.txt). AUTOPLAY=1 = scripted player in the window.
- Fixed: the HD drawing thread was never stopped, so the program could hang (invisible) when quitting (hd.cpp Stopper).

## Pad options DONE (2026-12-24)
- `src/pad.c`: pad layout + pause menu (P, or left bumper on the pad): remap (a button already in use swaps), invert up/down, dead zone, volume, full screen, quit. Saved in `pad.txt` next to `video.txt`.
- Dead zone default 30%: the user's real Xbox Wireless Controller rests at x +10%, y +24% (15 s without an event). The d-pad eases in like the keys.
- `tools/test_pad.sh`: runs the real main.c with a simulated pad inside the test program (43 checks); ignores real pads. No rumble. Pads need an SDL mapping; `gamecontrollerdb.txt` is read if present.

## Free play DONE (2026-12-24), on by default
- The arcade's own Free Play: operator setting 12 >= E0. m68k2c.py makes the two places that ask for it (0x418D4 coin counting, 0x419D4 coins per play) read E0 when `C.free_play` is set (`board_free_play`). settings.nv is not touched. Menu row "Free play (no coins)", saved in pad.txt.
- Off = identical picture and sound to before; CPU replay 34 recordings failed 0. headless: FREE=1 NOCOIN=1 AGAIN=1.

## Screen looks DONE (2026-12-24)
- `src/crt.c`: own OpenGL shader (not MAME's crt-geom, which is GPL). C key or menu "Screen look": CRT (curved, scanlines, stripes, glow) / scanlines / off; third line of video.txt. HD detail is kept inside each scanline. The glow comes from an 80x60 copy made on the CPU (mipmaps were too slow without a graphics card). Needs SDL's "opengl" renderer (now asked for first); otherwise "not available".
- `tools/test_crt.sh` (SHOTS=dir, WIDE=1080 for 1920x1080). Use SDL_GetRenderOutputSize (real pixels), not the Current... one.
- Free play also hides "Credits: n" (four texts print their empty end, m68k2c.py).
- Tested only with software drawing: on 2026-12-24 the NVIDIA module (580.196.07) and libraries (580.196.11) did not match until a restart. Recheck on the real card.

## Widescreen DONE (2026-12-24), on by default
- W key or menu "Widescreen"; fourth line of video.txt. Screens without a 3D scene (title, map, scores) stay 4:3 with bars.
- The middle 512 columns are the normal picture. Two more 3D passes per picture (`make(..., pass)` in interp.cpp) look WIDE = 85 px further left / right (`x' = x + z*shift/512`) and give
  the side strips: 682 x 240 = 16:9. The shift (`dsp_sh`, dsp.h) sits at PM 075B, 0201, 01B8, i.e. after the facing test; changing the camera matrix instead left black holes in tunnels.
- Side passes: no text (list cut after the setup entries; pictures right behind the 3D block, e.g. the walking pilot, move along); sky pictures move along (period 1024; a picture with x < 0 is drawn one line lower, so its y is corrected). Dashboard = its own last 8-px tile repeated.
- hd.cpp draws three views in three threads; side views only 96 columns wide. Strips overlap the middle by WIDE_LAP = 4 px (polygons get an outline where a view ends).
- Game logic never sees any of it. Off = picture and sound identical to before (4 runs); jobs 15140 wrong 0; CPU replay failed 0. headless: WIDESCREEN=1.
- Black wedge at the bottom left of level 18 is in the arcade picture too.

- The points table in the demo loop has no dashboard and stays 4:3 on purpose (counted as "missed" by headless).

## Late sky pictures FIXED (2026-12-24)
- Scrambled title picture instead of stars (demo loop, start of the space level). The game unpacks pictures (022766) only while it waits for the graphics chips; ours are faster, so it hardly
  waited. That routine now costs 1/8 of its time (`quick` in m68.h, m68k2c.py); 0 with STOCK=1 and in the exactness tests.

## ROM zip DONE (2026-12-24)
- src/rom.c reads stunrun.zip (files found by CRC). main.c start_game: argument, settings folder, next to the program, ../private, MAME's rom folders; otherwise a start screen asks (drop / file window) and copies the zip to the settings folder.
- tools/build_port.sh needs only the zip: boot_dump.c runs the translated game until it has unpacked the drawing program / the 3D program (both packed in the ROM), then those are translated.
  All 17 files of src/gen are identical to those made from MAME dumps. tools/hints/game.txt = addresses known to be code. No saved arcade settings needed (nvram.bin only for the tests).
- tools/test_rom.sh: start without ROM, with a wrong file, with the right one, second start.
- Published as folder pc-port of STUN_HD60 (copy of the files git sees here; src/gen, private and build stay out).

## Single-file copies DONE (2026-12-24): tools/build_all.sh
- Makes build/private-copy: Windows .exe, AppImage, plain Linux program, each one file with the ROM and HD pictures inside (src/inside.c, #embed). PRIVATE: they hold ROM data, never publish.
- Needs build/deps (not in git): win/ and lin/ = static SDL 3.4.22 + zlib 1.4 objects; glibc/ = Debian 11 libc6 + libc6-dev (absolute links made relative); gccgen/ = plain Arch gcc 16.2.1 (its libstdc++.a runs on all x86-64; CachyOS's needs AVX2). src/old_linux.c answers the newer C library names. Result needs glibc 2.30.
- Checked: pictures of Windows (Wine) and Ubuntu 20.04 (bwrap) identical to the native build; all hold 60.20 fps; CRT look on Windows needs OpenGL, without it Direct3D without the look.
- A program linked with the MinGW runtime needs Windows 10 or newer. The user tried the copies: "worked great" (2026-12-24).

## Next
1. HD pack builder; Windows build.

Title line "Recompilation by HornHeaDD 2026" (2026-12-24): text in board_init (at FFF00, where the arcade has no ROM), used at 0x262C8 when the title colour (1F) is set; `credit` in m68.h, 0 in the exactness tests.

Pause menu look (2026-12-24): src/ui.c/.h = smooth text (stb_truetype, painted at the real screen size) and rounded shapes; layout in menu_draw (pad.c). Font Chakra Petch (OFL, src/fonts/OFL.txt must ship
with the game), built in with #embed (needs gcc 15+). Row order matters to test_pad.c.

## Public version (tools/build_public.sh)
- `src/translate.cpp` = the four Python translators in C++ (`tools/test_translate.sh`: all files byte-identical). `src/jit.cpp` replaces `src/gen`: translates at every start and compiles in memory with TinyCC.
  Game and sound at `board_init` (hook `board_translate`), the drawing and 3D programs when the game has unpacked them (hook `board_boot`; the 3D program is checked by a hash before every job).
- The helpers of the chip headers are compiled ahead with gcc -O2 (`tools/split_rt.py` makes `build/jit/`); the translated code only calls them. TinyCC alone: 2.1x real time on the heavy test, with helpers about 4x, gcc build 6.5x.
- `tools/tcc/patch.py`: compiled code goes into a block within 2 GB of the program and calls it directly. `tools/tcc/build.sh` builds libtcc for both systems. On Windows it needs `__chkstk` from TinyCC's own `chkstk.S`.
- In-between views run at the same time: their `Dsp`/`Gsp` copies must not share cache lines (interp.cpp, `Own`), that alone cost a third of the speed.
- `src/old_linux.c`: `_dl_find_object` must really answer; "not found" makes every C++ exception abort (gcc's unwinder has no second way).
- `src/hdbuild.cpp` = the HD picture builder of the MAME patch; Real-ESRGAN and its models are packed into the program (`build/tools-*/tools.bin`), unpacked to the settings folder and removed when all 35 are done. Output is byte-identical to the MAME version's pack.
- Tests: `tools/test_public.sh` (pictures of Linux, Ubuntu 20.04 and Wine builds against the gcc build), `P=build/p-lin tools/test_rom.sh`, `P=build/p-lin tools/test_pad.sh`. Env: `JITLOG=1`, `HDLOG=1`.
