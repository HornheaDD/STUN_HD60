// The parts that go beyond the arcade: in-between frames (interp.cpp) and the HD picture (hd.cpp).
#pragma once
#include <stddef.h>
#include <stdint.h>
struct Gsp; struct Dsp;
#ifdef __cplusplus
extern "C" {
#endif
// display list recorder: what is in the list a drawing processor has just drawn (hd.cpp)
void hd_attach(struct Gsp *); void hd_on_blit(struct Gsp *); void hd_on_drawn(struct Gsp *); void hd_on_flip(struct Gsp *);
// events of the real machine (interp.cpp)
void it_init(const uint16_t *sim, uint32_t words);
void it_bank(const struct Dsp *); void it_write(uint32_t dm, uint16_t v, uint32_t pc, uint32_t obj); void it_release(uint32_t pc); void it_refill(int on); void it_done(void);
void it_publish(uint32_t mailbox, uint32_t words); void it_draw_start(const struct Gsp *, int line); void it_flip(void); void it_first_line(void); void it_frame(void);
int board_draw_copy(struct Gsp *g, int line, int *flipped, uint16_t *out);
void board_palette(uint32_t *rgb2048); extern uint16_t board_pens[];
// what to show now (after board_run_frame)
// widescreen: side strips of WIDE pixels left and right of the arcade's picture, from two more 3D views (only while a 3D scene is shown)
#define WIDE 85
#define WIDE_W (512 + 2 * WIDE)
#define WIDE_LAP 4            // the strips also replace this many pixels of the middle picture: surfaces get an outline where a view ends
extern int wide_on; extern long it_wide, it_nowide;   // pictures with side strips; pictures where they could not be made
extern int it_on, hd_2d; extern long it_made, it_missed, it_checked, it_wrong;
int hd_init(const char *packdir, int sx, int sy);            // number of HD images loaded
int hd_have(uint32_t key, uint32_t palkey); void hd_give(const uint8_t *file, size_t n);   // for hdbuild.cpp: is this image loaded; a new one (a pack file in memory), from any thread
const uint32_t *hd_picture(int *w, int *h);                   // the current frame redrawn at SX x SY the resolution (XRGB)
const uint32_t *hd_picture_async(int *w, int *h); void hd_flush(void);   // drawn by a worker thread, one frame later
const uint32_t *lo_picture(int *w, int *h);                   // the current frame at the arcade's resolution
void board_stock_speed(void);
#ifdef __cplusplus
}
#endif
