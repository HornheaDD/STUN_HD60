// The start without a ROM: nothing found, a wrong file dropped on the window, then the right one. Runs the real main.c in an empty home folder. ZIP, BAD = files  SHOTS=dir
#include <SDL3/SDL.h>
#include <stdlib.h>
static bool shown(SDL_Renderer *r);
#define main game_main
#define SDL_RenderPresent shown
#include "main.c"
#undef main
#undef SDL_RenderPresent
static void drop(const char *f) { SDL_Event e; SDL_zero(e); e.type = SDL_EVENT_DROP_FILE; e.drop.data = getenv(f); SDL_PushEvent(&e); }
static void save(SDL_Renderer *r, const char *n) { char b[600]; snprintf(b, sizeof b, "%s/%s.bmp", getenv("SHOTS"), n); SDL_Surface *s = SDL_RenderReadPixels(r, NULL); SDL_SaveBMP(s, b); SDL_DestroySurface(s); }
static bool shown(SDL_Renderer *r) { static int f; f++; if (f == 5) save(r, "none"), drop("BAD"); if (f == 10) save(r, "bad"), drop("ZIP"); return SDL_RenderPresent(r); }
int main(int c, char **v) { return game_main(c, v); }
