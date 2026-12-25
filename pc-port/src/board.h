// The arcade board around the three translated programs: memory map, interrupts, timing, video output.
#pragma once
#include <stddef.h>
#include <stdint.h>
enum { IN_COIN = 1, IN_START = 2, IN_FIRE = 4, IN_FIRE2 = 8, IN_SERVICE = 16 };
typedef struct { unsigned buttons; uint8_t x, y; } Input;             // stick 0-255, centre 128
#define SCREEN_W 512
#define SCREEN_H 240
int board_init(const char *rom, const char *nvfile, char *err, size_t errlen);   // rom: see rom.h; 0 = ok
void board_run_frame(void);                                           // one video frame (1/60 s)
void board_save(void);
void board_free_play(int on);                                         // no coins needed; the saved operator settings stay as they are
const uint8_t *board_main_rom(void);                                  // the main program ROM, 1 MB
extern Input board_in;
extern uint32_t board_fb[SCREEN_W * SCREEN_H]; extern int board_fb_h; // XRGB picture of the last frame
extern void (*board_sound)(int cmd);                                  // sound commands (0-255); -1 = reset
extern long board_frames, board_draws, board_jobs;
void board_fatal(const char *fmt, ...);                               // supplied by the program
