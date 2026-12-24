// Pictures and drawing times of the CRT looks: runs the real main.c with the scripted player. SHOTS=dir  AT=first frame  WIDE=height (16:9 window, e.g. 1080)
#include <SDL3/SDL.h>
#include <stdlib.h>
static bool shown(SDL_Renderer *r);
static SDL_Window *open_window(const char *t, int w, int h, SDL_WindowFlags f) { return getenv("WIDE") ? SDL_CreateWindow(t, SDL_atoi(getenv("WIDE")) * 16 / 9, SDL_atoi(getenv("WIDE")), f) : SDL_CreateWindow(t, w, h, f); }
// WIDE=height: any window size, also larger than the pretended display
static bool any_size(SDL_DisplayID d, SDL_Rect *r) { return false; }
#define SDL_GetDisplayUsableBounds any_size
#define main game_main
#define SDL_CreateWindow open_window
#define SDL_RenderPresent shown
#include "main.c"
#undef main
#undef SDL_RenderPresent
static void key(SDL_Keycode k) { SDL_Event e; SDL_zero(e); e.type = SDL_EVENT_KEY_DOWN; e.key.key = k; e.key.down = true; SDL_PushEvent(&e); }
static bool shown(SDL_Renderer *r) {
	static long f, at; static int k; static Uint64 last; static double sum; static int cnt; if (!at) { at = atol(getenv("AT")); } f++;
	static const char *const name[] = { "hd-crt", "hd-lines", "hd-off", "arcade-crt", "arcade-lines", "arcade-off", "menu", "after" };
	if (f > at + 4 && (f - at) % 12 == 10) { char b[600]; snprintf(b, sizeof b, "%s/%s.bmp", getenv("SHOTS"), name[k]); SDL_SetRenderLogicalPresentation(r, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED); SDL_Surface *s = SDL_RenderReadPixels(r, NULL); set_shape(0); SDL_SaveBMP(s, b); printf("%-13s %s %dx%d\n", name[k], crt_name(), s->w, s->h); SDL_DestroySurface(s);
		if (++k == 8) exit(0); if (k == 3) key(SDLK_H); if (k == 6) key(SDLK_P); else if (k == 7) key(SDLK_P); else key(SDLK_C); }
	return SDL_RenderPresent(r); }
int main(int c, char **v) { return game_main(c, v); }
