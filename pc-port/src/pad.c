#include "pad.h"
#include <stdio.h>
#include <string.h>
#include "board.h"
#include "crt.h"
#include "extra.h"
#include "ui.h"
// Everything that can be pressed is one bit: the SDL buttons, the two triggers, and the left stick used as arrows in the menu.
enum { TRIG_L = SDL_GAMEPAD_BUTTON_COUNT, TRIG_R, INPUTS, ST_UP = INPUTS, ST_DOWN, ST_LEFT, ST_RIGHT };
enum { FIRE1, FIRE2, FIRE3, START, COIN, PAUSE, SLOTS };
static const char *const slot_key[SLOTS] = { "fire1", "fire2", "fire3", "start", "coin", "pause" };
static const int slot_def[SLOTS] = { SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_WEST, TRIG_R, SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER };
static const unsigned slot_in[SLOTS] = { IN_FIRE, IN_FIRE, IN_FIRE, IN_START, IN_COIN, 0 };
enum { R_RESUME, R_SLOT, R_INVERT = R_SLOT + SLOTS, R_DEAD, R_RESET, R_VOLUME, R_FULL, R_LOOK, R_WIDE, R_FREE, R_QUIT, ROWS };
static const char *const row_name[ROWS] = { "Resume", "Fire", "Fire, 2nd button", "Fire, 3rd button", "Start", "Insert coin", "Pause", "Invert up/down", "Stick dead zone", "Reset pad buttons", "Volume", "Full screen", "Screen look", "Widescreen", "Free play", "Quit game" };
int menu_open; static int row, waiting, invert, dead = 30, free_play = 1, slot[SLOTS]; static SDL_Gamepad *pad; static Uint64 now_in, was_in; static char file[1200];
#define BIT(i) ((Uint64)1 << (i))
#define DPAD (BIT(SDL_GAMEPAD_BUTTON_DPAD_UP) | BIT(SDL_GAMEPAD_BUTTON_DPAD_DOWN) | BIT(SDL_GAMEPAD_BUTTON_DPAD_LEFT) | BIT(SDL_GAMEPAD_BUTTON_DPAD_RIGHT))

static void defaults(void) { memcpy(slot, slot_def, sizeof slot); }
static const char *id_name(int i) { return i == TRIG_L ? "lefttrigger" : i == TRIG_R ? "righttrigger" : SDL_GetGamepadStringForButton((SDL_GamepadButton)i); }
static int usable(int i) { return i >= 0 && i < INPUTS && !(BIT(i) & DPAD); }   // the d-pad always steers
void pad_load(const char *name) {
	defaults(); board_free_play(free_play); snprintf(file, sizeof file, "%s", name); FILE *f = fopen(file, "r"); if (!f) return; char k[32], v[32];
	while (fscanf(f, " %31[^= \n] = %31s", k, v) == 2) { if (!strcmp(k, "invert")) invert = v[0] == '1'; if (!strcmp(k, "freeplay")) board_free_play(free_play = v[0] == '1'); if (!strcmp(k, "deadzone")) { int d; if (sscanf(v, "%d", &d) == 1 && d >= 0 && d <= 50) dead = d; }
		for (int s = 0; s < SLOTS; s++) if (!strcmp(k, slot_key[s])) for (int i = 0; i < INPUTS; i++) { const char *n = id_name(i); if (usable(i) && n && !strcmp(n, v)) slot[s] = i; } }
	fclose(f); for (int a = 0; a < SLOTS; a++) for (int b = 0; b < a; b++) if (slot[a] == slot[b]) { defaults(); return; } }   // two jobs on one button: a damaged file
void pad_save(void) {
	FILE *f = file[0] ? fopen(file, "w") : NULL; if (!f) return;
	for (int s = 0; s < SLOTS; s++) fprintf(f, "%s = %s\n", slot_key[s], id_name(slot[s])); fprintf(f, "invert = %d\ndeadzone = %d\nfreeplay = %d\n", invert, dead, free_play); fclose(f); }

void pad_event(const SDL_Event *e) {
	if (e->type == SDL_EVENT_GAMEPAD_REMOVED && pad && e->gdevice.which == SDL_GetGamepadID(pad)) { SDL_CloseGamepad(pad); pad = NULL; waiting = 0;
		int n = 0; SDL_JoystickID *l = SDL_GetGamepads(&n); for (int i = 0; i < n && !pad; i++) if (l[i] != e->gdevice.which) pad = SDL_OpenGamepad(l[i]); SDL_free(l); }
	if (e->type == SDL_EVENT_GAMEPAD_ADDED && !pad) pad = SDL_OpenGamepad(e->gdevice.which); }
static float axis(SDL_GamepadAxis a) { return pad ? SDL_max(SDL_GetGamepadAxis(pad, a) / 32767.0f, -1.0f) : 0; }
static Uint64 read_pad(void) {
	Uint64 m = 0; if (!pad) return 0; for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; i++) if (SDL_GetGamepadButton(pad, (SDL_GamepadButton)i)) m |= BIT(i);
	if (axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 0.25f) m |= BIT(TRIG_L); if (axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 0.25f) m |= BIT(TRIG_R);
	float x = axis(SDL_GAMEPAD_AXIS_LEFTX), y = axis(SDL_GAMEPAD_AXIS_LEFTY);
	#define ST(v, i) if ((v) > (now_in & BIT(i) ? 0.3f : 0.6f)) m |= BIT(i)          // lets go later than it takes hold, so one push is one step
	ST(-y, ST_UP); ST(y, ST_DOWN); ST(-x, ST_LEFT); ST(x, ST_RIGHT); return m; }
unsigned pad_buttons(void) { unsigned b = 0; for (int s = 0; s < SLOTS; s++) if (now_in & BIT(slot[s])) b |= slot_in[s]; return b; }
// Worn sticks do not rest in the middle (one real pad: 24% off). Nothing happens inside the dead zone (a percentage), then it rises from 0 to full at 95%.
static float live(float v) { float d = dead / 100.0f, a = (SDL_fabsf(v) - d) / (0.95f - d); return a <= 0 ? 0 : SDL_copysignf(SDL_min(a, 1.0f), v); }
void pad_stick(float *x, float *y) { *x = live(axis(SDL_GAMEPAD_AXIS_LEFTX)); *y = live(axis(SDL_GAMEPAD_AXIS_LEFTY)) * (invert ? -1 : 1); }
void pad_dpad(float *x, float *y) {
	#define D(d) (int)(now_in >> SDL_GAMEPAD_BUTTON_DPAD_##d & 1)
	*x = (float)(D(RIGHT) - D(LEFT)); *y = (float)(D(DOWN) - D(UP)) * (invert ? -1 : 1); }

void menu_toggle(void) { menu_open = !menu_open; waiting = 0; row = 0; if (!menu_open) pad_save(); }
int menu_waiting(void) { return waiting; }
static int step(int d) { if (row == R_INVERT) invert = !invert; else if (row == R_WIDE) return MENU_WIDE; else if (row == R_LOOK) crt_mode = (crt_mode + d + CRT_MODES) % CRT_MODES; else if (row == R_FREE) board_free_play(free_play = !free_play); else if (row == R_DEAD) dead = SDL_clamp(dead + 5 * d, 0, 50); else if (row == R_VOLUME) volume = SDL_clamp(volume + d, 0, 10), mute = 0; return MENU_NOTHING; }
static int choose(void) {
	if (row == R_RESUME) menu_toggle(); else if (row < R_INVERT) waiting = pad != NULL; else if (row == R_INVERT || row == R_FREE || row == R_LOOK || row == R_WIDE) return step(1);
	else if (row == R_VOLUME) mute = !mute; else if (row == R_RESET) defaults(), invert = 0, dead = 30; else if (row == R_DEAD) ; else return row == R_FULL ? MENU_FULLSCREEN : MENU_QUIT;
	return MENU_NOTHING; }
static void move(int d) { row = (row + d + ROWS) % ROWS; }
int menu_key(SDL_Keycode k) {
	if (waiting) { waiting = 0; return MENU_NOTHING; }                                     // any key: leave the button as it was
	switch (k) { case SDLK_UP: move(-1); break; case SDLK_DOWN: move(1); break; case SDLK_LEFT: return step(-1); case SDLK_RIGHT: return step(1); case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: return choose(); }
	return MENU_NOTHING; }
int pad_update(void) {
	was_in = now_in; now_in = read_pad(); Uint64 p = now_in & ~was_in; if (!p) return MENU_NOTHING;
	if (!menu_open) { if (p & BIT(slot[PAUSE])) menu_toggle(); return MENU_NOTHING; }
	if (waiting) { if (p & DPAD) { waiting = 0; return MENU_NOTHING; }
		for (int i = 0; i < INPUTS; i++) if (p & BIT(i)) { int s = row - R_SLOT; for (int o = 0; o < SLOTS; o++) if (slot[o] == i) slot[o] = slot[s]; slot[s] = i; waiting = 0; break; }   // already in use: the two swap
		return MENU_NOTHING; }
	#define P(b) (p & BIT(SDL_GAMEPAD_BUTTON_##b))
	if (P(DPAD_UP) || p & BIT(ST_UP)) move(-1); else if (P(DPAD_DOWN) || p & BIT(ST_DOWN)) move(1); else if (P(DPAD_LEFT) || p & BIT(ST_LEFT)) return step(-1); else if (P(DPAD_RIGHT) || p & BIT(ST_RIGHT)) return step(1);
	else if (P(SOUTH)) return choose(); else if (P(EAST) || p & BIT(slot[PAUSE])) menu_toggle();
	return MENU_NOTHING; }

static const char *nice(int i) {
	SDL_GamepadType t = pad ? SDL_GetGamepadType(pad) : SDL_GAMEPAD_TYPE_XBOXONE; int ps = t == SDL_GAMEPAD_TYPE_PS3 || t == SDL_GAMEPAD_TYPE_PS4 || t == SDL_GAMEPAD_TYPE_PS5;
	switch (i < SDL_GAMEPAD_BUTTON_COUNT ? SDL_GetGamepadButtonLabelForType(t, (SDL_GamepadButton)i) : SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN) {
		case SDL_GAMEPAD_BUTTON_LABEL_A: return "A"; case SDL_GAMEPAD_BUTTON_LABEL_B: return "B"; case SDL_GAMEPAD_BUTTON_LABEL_X: return "X"; case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
		case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "Cross"; case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "Circle"; case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "Square"; case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "Triangle"; default: break; }
	switch (i) { case TRIG_L: return ps ? "L2" : "Left trigger"; case TRIG_R: return ps ? "R2" : "Right trigger"; case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return ps ? "L1" : "Left bumper"; case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return ps ? "R1" : "Right bumper";
		case SDL_GAMEPAD_BUTTON_LEFT_STICK: return "Left stick click"; case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return "Right stick click"; case SDL_GAMEPAD_BUTTON_START: return ps ? "Options" : "Start / Menu"; case SDL_GAMEPAD_BUTTON_BACK: return ps ? "Share / Create" : "Back / View"; case SDL_GAMEPAD_BUTTON_GUIDE: return "Home"; }
	const char *n = id_name(i); return n ? n : "?"; }
// ---- the picture of the menu
#define WHITE RGBA(255, 255, 255, 255)
#define SOFT RGBA(168, 172, 205, 255)
#define ORANGE RGBA(255, 122, 26, 255)
#define PINK RGBA(226, 38, 110, 255)
enum { PX = 220, PW = 840, IN = 44, ROWH = 38 };                       // panel, its inner margin, height of a row
static float row_y(int i) { return 162 + i * ROWH + (i >= R_SLOT ? 50 : 0) + (i >= R_VOLUME ? 40 : 0) + (i >= R_QUIT ? 12 : 0); }     // middle of the row
static void head(float y, const char *s) { ui_text(UI_HEAD, PX + IN, y, UI_LEFT, ORANGE, s); float x = PX + IN + ui_width(UI_HEAD, s) + 16; ui_box(x, y - 1, PX + PW - IN - x, 2, 0, RGBA(255, 122, 26, 130), RGBA(226, 38, 110, 0), true); }
// a button as it looks on the pad: round and coloured for the four main ones, a small plate for the others. right = right edge, or the left edge when from_left; returns the width
static float cap(float x, float y, const char *s, bool from_left) {
	SDL_FColor c = RGBA(70, 74, 120, 255); bool letter = !s[1]; if (letter) c = *s == 'A' ? RGBA(52, 168, 83, 255) : *s == 'B' ? RGBA(222, 60, 54, 255) : *s == 'X' ? RGBA(48, 120, 230, 255) : *s == 'Y' ? RGBA(232, 168, 20, 255) : c;
	float w = letter ? 30 : ui_width(UI_SMALL, s) + 26; if (!from_left) x -= w; SDL_FColor d = { c.r * 0.72f, c.g * 0.72f, c.b * 0.72f, 1 }; ui_box(x, y - 15, w, 30, letter ? 15 : 8, c, d, false); ui_text(UI_SMALL, x + w / 2, y, UI_MID, WHITE, s); return w; }
static void toggle(float right, float y, bool on) {
	ui_text(UI_SMALL, right - 72, y, UI_RIGHT, on ? WHITE : SOFT, on ? "On" : "Off"); if (on) ui_box(right - 58, y - 14, 58, 28, 14, ORANGE, PINK, true); else ui_box(right - 58, y - 14, 58, 28, 14, RGBA(60, 62, 96, 255), RGBA(60, 62, 96, 255), true);
	ui_box(on ? right - 26 : right - 55, y - 11, 22, 22, 11, WHITE, RGBA(214, 216, 232, 255), false); }
static void slider(float right, float y, float v, const char *s) {
	float w = 210, x = right - 76 - w; ui_box(x, y - 4, w, 8, 4, RGBA(60, 62, 96, 255), RGBA(60, 62, 96, 255), true); if (v > 0) ui_box(x, y - 4, SDL_max(w * v, 8), 8, 4, ORANGE, PINK, true);
	ui_box(x + w * v - 10, y - 10, 20, 20, 10, WHITE, RGBA(214, 216, 232, 255), false); ui_text(UI_SMALL, right, y, UI_RIGHT, WHITE, s); }
void menu_draw(SDL_Renderer *r, float left) {
	static float bar; static int was; if (!menu_open) { was = 0; return; } char b[80]; if (!ui_begin(r, left)) return; const float right = PX + PW - IN;
	{ SDL_FRect all = { -2, -2, 1284 + 2 * left, 964 }; SDL_SetRenderDrawColor(r, 6, 4, 20, 145); SDL_RenderFillRect(r, &all); SDL_SetRenderDrawColor(r, 0, 0, 0, 255); }                      // the game steps back
	for (int i = 4; i > 0; i--) ui_box(PX - 4 * i, 36 - 2 * i, PW + 8 * i, 888 + 7 * i, 26 + 4 * i, RGBA(0, 0, 0, 26), RGBA(0, 0, 0, 38), false);      // soft shadow
	ui_box(PX - 2, 34, PW + 4, 892, 26, RGBA(255, 122, 26, 230), RGBA(96, 40, 190, 230), false); ui_box(PX, 36, PW, 888, 24, RGBA(34, 20, 62, 255), RGBA(13, 13, 34, 255), false);
	ui_text(UI_TITLE, PX + IN + 2, 88, UI_LEFT, RGBA(0, 0, 0, 120), "PAUSED"); ui_text(UI_TITLE, PX + IN, 85, UI_LEFT, WHITE, "PAUSED");
	const char *n = pad ? SDL_GetGamepadName(pad) : NULL; bool ok = pad != NULL;
	if (pad) snprintf(b, sizeof b, "%.34s", n ? n : "Game pad"); else { int k = 0; SDL_JoystickID *l = SDL_GetJoysticks(&k); const char *j = k ? SDL_GetJoystickNameForID(l[0]) : NULL; if (k) snprintf(b, sizeof b, "Not a known pad: %.20s", j ? j : "unnamed"); else snprintf(b, sizeof b, "No pad connected"); SDL_free(l); }
	ui_text(UI_SMALL, right, 86, UI_RIGHT, SOFT, b); { float x = right - ui_width(UI_SMALL, b) - 20; SDL_FColor c = ok ? RGBA(70, 210, 110, 255) : RGBA(120, 122, 150, 255); ui_box(x, 81, 10, 10, 5, c, c, false); }
	head(row_y(R_SLOT) - 40, "CONTROLS"); head(row_y(R_VOLUME) - 40, "PICTURE & SOUND");
	bar = was ? bar + (row_y(row) - bar) * 0.4f : row_y(row); was = 1; ui_box(PX + 20, bar - 19, PW - 40, 38, 10, RGBA(240, 104, 28, 255), RGBA(124, 22, 100, 255), true);
	for (int i = 0; i < ROWS; i++) { float y = row_y(i); bool on = i == row; ui_text(UI_TEXT, PX + IN, y, UI_LEFT, on ? WHITE : RGBA(226, 228, 244, 255), row_name[i]);
		if (i >= R_SLOT && i < R_INVERT) { if (waiting && on) ui_text(UI_SMALL, right, y, UI_RIGHT, WHITE, "Press a button..."); else cap(right, y, nice(slot[i - R_SLOT]), false); }
		else if (i == R_INVERT) toggle(right, y, invert); else if (i == R_WIDE) toggle(right, y, wide_on); else if (i == R_FREE) toggle(right, y, free_play); else if (i == R_FULL) toggle(right, y, (SDL_GetWindowFlags(SDL_GetRenderWindow(r)) & SDL_WINDOW_FULLSCREEN) != 0);
		else if (i == R_DEAD) snprintf(b, sizeof b, "%d%%", dead), slider(right, y, dead / 50.0f, b); else if (i == R_VOLUME) snprintf(b, sizeof b, mute ? "Off" : "%d", volume), slider(right, y, mute ? 0 : volume / 10.0f, b);
		else if (i == R_LOOK) { SDL_FColor c = on ? WHITE : SOFT; ui_arrow(right - 8, y, 13, c); ui_arrow(right - 202, y, -13, c); snprintf(b, sizeof b, "%s", crt_name()); if (b[0] >= 'a' && b[0] <= 'z') b[0] -= 32; ui_text(UI_SMALL, right - 105, y, UI_MID, WHITE, b); } }
	const float fy = 890; ui_box(PX + IN, fy - 27, PW - 2 * IN, 1.5f, 0, RGBA(168, 172, 205, 70), RGBA(168, 172, 205, 70), true);
	if (waiting) { ui_text(UI_SMALL, PX + PW / 2, fy, UI_MID, SOFT, "D-pad or any key keeps the old button"); return; }
	float x = PX + IN; x += cap(x, fy, nice(SDL_GAMEPAD_BUTTON_SOUTH), true) + 10; ui_text(UI_SMALL, x, fy, UI_LEFT, SOFT, "or Enter: select"); x += ui_width(UI_SMALL, "or Enter: select") + 34;
	x += cap(x, fy, nice(SDL_GAMEPAD_BUTTON_EAST), true) + 10; ui_text(UI_SMALL, x, fy, UI_LEFT, SOFT, "or P: back"); ui_text(UI_SMALL, right, fy, UI_RIGHT, SOFT, "Left / right: change"); }
