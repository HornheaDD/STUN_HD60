// The look of an arcade monitor, drawn by the graphics card (own OpenGL shader).
#pragma once
#include <SDL3/SDL.h>
enum { CRT_OFF, CRT_FULL, CRT_LINES, CRT_MODES };       // full = curved glass, scanlines, colour stripes, glow; lines = flat with scanlines only
extern int crt_mode;
bool crt_init(SDL_Renderer *r);                         // false: this renderer cannot do it
bool crt_ok(void);
const char *crt_name(void);
// draws the top left w x h of the texture (pic: the same pixels) over the area dst (window pixels); lines = scanlines in the picture. false: nothing drawn
bool crt_draw(SDL_Renderer *r, SDL_Texture *t, const Uint32 *pic, int w, int h, int lines, SDL_FRect dst);
