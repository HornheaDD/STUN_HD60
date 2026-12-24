// Game pad (any pad SDL knows), its button layout, and the pause menu where it can be changed.
#pragma once
#include <SDL3/SDL.h>
enum { MENU_NOTHING, MENU_WIDE, MENU_FULLSCREEN, MENU_QUIT };
extern int volume, mute, menu_open;                     // volume and mute belong to main.c
void pad_load(const char *file), pad_save(void);        // the layout, a small text file
void pad_event(const SDL_Event *e);                     // pads coming and going
int pad_update(void);                                   // once per picture, after the events: opens, closes and works the menu
unsigned pad_buttons(void);                             // IN_... bits
void pad_stick(float *x, float *y), pad_dpad(float *x, float *y);   // -1..1, up/down already turned around if the player wants that
void menu_toggle(void);
int menu_waiting(void);                                 // the next button pressed gets a job; any key stops that
int menu_key(SDL_Keycode k);                            // returns MENU_...
void menu_draw(SDL_Renderer *r, float left);            // 1280 x 960, starting at this x
