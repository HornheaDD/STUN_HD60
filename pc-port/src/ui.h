// Smooth text and shapes for the menu, drawn at the real resolution of the screen. All positions are on an area of 1280 x 960.
#pragma once
#include <SDL3/SDL.h>
enum { UI_TITLE, UI_TEXT, UI_SMALL, UI_HEAD, UI_SIZES };
enum { UI_LEFT, UI_MID, UI_RIGHT };
#define RGBA(r, g, b, a) (SDL_FColor){ (r) / 255.0f, (g) / 255.0f, (b) / 255.0f, (a) / 255.0f }
bool ui_begin(SDL_Renderer *r, float left);                                                            // left = where the area starts; false: no text possible
float ui_width(int size, const char *s);
void ui_text(int size, float x, float mid_y, int align, SDL_FColor c, const char *s);                  // mid_y = middle of the capital letters
void ui_box(float x, float y, float w, float h, float round, SDL_FColor a, SDL_FColor b, bool across); // rounded, colour a runs to b: downwards or across
void ui_arrow(float x, float y, float size, SDL_FColor c);                                             // triangle, size < 0 points left
