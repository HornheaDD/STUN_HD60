// Test of the pad and the pause menu: runs the real main.c with a simulated pad (inside this program only) and checks what the game gets.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>
static bool shown(SDL_Renderer *r);
#define main game_main
#define SDL_RenderPresent shown
#include "main.c"
#undef main
#undef SDL_RenderPresent
static SDL_Joystick *joy; static SDL_JoystickID jid; static int bad, checks, stage, wait_n; static const char *shots;
static void plug(int type) { SDL_VirtualJoystickDesc d; SDL_INIT_INTERFACE(&d); d.type = SDL_JOYSTICK_TYPE_GAMEPAD; d.naxes = 6; d.nbuttons = 15; d.name = "Test pad"; if (type) d.vendor_id = 0x054c, d.product_id = 0x0ce6; else d.vendor_id = 0x045e, d.product_id = 0x02ea;
	jid = SDL_AttachVirtualJoystick(&d); joy = SDL_OpenJoystick(jid); SDL_SetJoystickVirtualAxis(joy, 4, -32768); SDL_SetJoystickVirtualAxis(joy, 5, -32768); }
static void B(int b, int on) { SDL_SetJoystickVirtualButton(joy, b, on); }
static void AX(int a, int v) { SDL_SetJoystickVirtualAxis(joy, a, v); }
static void key(SDL_Keycode k) { SDL_Event e; SDL_zero(e); e.type = SDL_EVENT_KEY_DOWN; e.key.key = k; e.key.down = true; SDL_PushEvent(&e); }
static void ok(int c, const char *n) { checks++; if (!c) bad++; printf("%s  %s   [buttons %d x %d y %d menu %d frame %ld]\n", c ? "ok  " : "FAIL", n, board_in.buttons, board_in.x, board_in.y, menu_open, board_frames); }
static void shot(SDL_Renderer *r, const char *n) { char b[600]; if (!shots) return; snprintf(b, sizeof b, "%s/%s.bmp", shots, n); SDL_Surface *s = SDL_RenderReadPixels(r, NULL); if (s) SDL_SaveBMP(s, b), SDL_DestroySurface(s); }
enum { A, BB, X, Y, BACK, GUIDE, STARTB, LS, RS, LB, RB, UP, DOWN, LEFT, RIGHT };
// a script: every step runs once per picture; W(n) waits n pictures; TAP presses for 3 pictures and lets go for 3
#define W_(n, id) case id: if (wait_n++ < (n)) { stage = id; return true; } wait_n = 0
#define W__(n, c) W_(n, c + 1)
#define W(n) W__(n, __COUNTER__)
#define TAPB(b) B(b, 1); W(3); B(b, 0); W(4)
static bool shown(SDL_Renderer *r) {
	static long f0; static int x1; 
	switch (stage) { case 0: 
	{ W(20); } plug(0); { W(5); }
	B(A, 1); { W(4); } ok(board_in.buttons == IN_FIRE, "A fires"); B(A, 0); { W(4); } ok(board_in.buttons == 0, "let go");
	B(X, 1); { W(4); } ok(board_in.buttons == IN_FIRE, "X fires"); B(X, 0); AX(5, 32767); { W(4); } ok(board_in.buttons == IN_FIRE, "right trigger fires"); AX(5, -32768); { W(4); } ok(board_in.buttons == 0, "trigger let go");
	B(STARTB, 1); { W(4); } ok(board_in.buttons == IN_START, "Start"); B(STARTB, 0); B(BACK, 1); { W(4); } ok(board_in.buttons == IN_COIN, "Back = coin"); B(BACK, 0);
	AX(0, 32767); AX(1, -32767); { W(4); } ok(board_in.x == 255 && board_in.y == 1, "stick right + up"); AX(0, -32768); AX(1, 32767); { W(4); } ok(board_in.x == 1 && board_in.y == 255, "stick left + down"); AX(0, 3156); AX(1, 7889); { W(4); } ok(board_in.x == 128 && board_in.y == 128, "a worn stick at rest is ignored"); AX(0, 12000); { W(4); } ok(board_in.x > 128 && board_in.x < 150, "steering starts gently past the dead zone"); AX(0, 0); AX(1, 0); { W(4); }
	B(RIGHT, 1); { W(3); } x1 = board_in.x; ok(x1 > 128 && x1 < 200, "d-pad starts gently"); { W(12); } ok(board_in.x == 255, "d-pad reaches full lock"); B(RIGHT, 0); { W(8); } ok(board_in.x == 128, "d-pad comes back"); B(UP, 1); { W(8); } ok(board_in.y == 1, "d-pad up"); B(UP, 0); { W(8); }
	{ TAPB(LB); } ok(menu_open, "left bumper opens the menu"); f0 = board_frames; shot(r, "menu"); { W(20); } ok(board_frames == f0, "game stands still");
	{ TAPB(DOWN); } { TAPB(A); } ok(menu_waiting(), "asks for a button"); shot(r, "waiting"); { TAPB(RB); } ok(!menu_waiting(), "button taken"); { TAPB(BB); } ok(!menu_open, "B closes");
	B(A, 1); { W(4); } ok(board_in.buttons == 0, "A no longer fires"); B(A, 0); B(RB, 1); { W(4); } ok(board_in.buttons == IN_FIRE, "right bumper fires"); B(RB, 0); { W(4); }
	{ TAPB(LB); } { TAPB(DOWN); } { TAPB(A); } { TAPB(LB); } { W(2); } ok(menu_open, "swapping the pause button keeps the menu open"); { TAPB(BB); } { TAPB(RB); } ok(menu_open, "pause moved to the right bumper"); { TAPB(BB); } B(LB, 1); { W(4); } ok(board_in.buttons == IN_FIRE && !menu_open, "left bumper fires"); B(LB, 0); { W(4); }
	{ TAPB(RB); } { TAPB(DOWN); } { TAPB(A); } { TAPB(UP); } ok(!menu_waiting() && menu_open, "d-pad keeps the old button"); { TAPB(A); } ok(menu_waiting(), "asks again"); key(SDLK_ESCAPE); { W(4); } ok(!menu_waiting() && menu_open, "Esc only stops the asking");
	AX(1, 32767); { W(30); } AX(1, 0); { W(4); } { TAPB(A); } ok(menu_waiting(), "one stick push = one row"); { TAPB(LEFT); } for (int i = 0; i < 5; i++) key(SDLK_DOWN); { W(4); } { TAPB(A); } shot(r, "invert"); { TAPB(BB); }
	AX(1, -32767); { W(4); } ok(board_in.y == 255, "inverted stick"); AX(1, 0); B(UP, 1); { W(10); } ok(board_in.y == 255, "inverted d-pad"); B(UP, 0); { W(8); }
	{ FILE *f = fopen(getenv("PADFILE"), "r"); char b[400] = ""; if (f) { b[fread(b, 1, 399, f)] = 0; fclose(f); } ok(strstr(b, "fire1 = leftshoulder") && strstr(b, "pause = rightshoulder") && strstr(b, "invert = 1"), "layout saved"); pad_load(getenv("PADFILE")); }
	B(LB, 1); { W(4); } ok(board_in.buttons == IN_FIRE, "layout read back"); B(LB, 0); { W(4); }
	{ TAPB(RB); } for (int i = 0; i < 8; i++) key(SDLK_DOWN); for (int i = 0; i < 9; i++) key(SDLK_LEFT); { W(3); } AX(0, 3156); key(SDLK_P); { W(5); } ok(board_in.x > 128, "dead zone 0 lets it through"); key(SDLK_P); for (int i = 0; i < 9; i++) key(SDLK_DOWN); { W(3); } B(A, 1); { W(4); } B(A, 0); { W(4); } key(SDLK_UP); key(SDLK_UP); key(SDLK_UP); key(SDLK_UP); key(SDLK_UP); key(SDLK_UP); key(SDLK_UP); key(SDLK_UP); key(SDLK_UP); { W(4); } f0 = board_frames; B(A, 1); { W(6); } ok(!menu_open && board_frames > f0 && board_in.buttons == 0, "Resume with A held does not fire"); B(A, 0); { W(4); } B(A, 1); { W(4); } ok(board_in.buttons == IN_FIRE, "reset gave A back"); B(A, 0); { W(4); } AX(1, -32767); { W(4); } ok(board_in.y == 1 && board_in.x == 128, "reset took invert off, dead zone back"); AX(1, 0); AX(0, 0);
	key(SDLK_P); { W(3); } ok(menu_open, "P opens"); for (int i = 0; i < 10; i++) key(SDLK_DOWN); key(SDLK_LEFT); key(SDLK_LEFT); { W(3); } ok(volume == 8, "volume"); key(SDLK_P); { W(3); } ok(!menu_open, "P closes"); key(SDLK_P); key(SDLK_UP); key(SDLK_UP); key(SDLK_RETURN); key(SDLK_UP); { int m = wide_on; key(SDLK_RIGHT); { W(3); } ok(wide_on == 0, "widescreen switched in the menu"); } key(SDLK_UP); { int m = crt_mode; key(SDLK_RIGHT); { W(3); } ok(crt_mode == CRT_LINES, "look changed in the menu"); } shot(r, "free"); key(SDLK_P); { W(3); } { FILE *f = fopen(getenv("PADFILE"), "r"); char b[400] = ""; if (f) { b[fread(b, 1, 399, f)] = 0; fclose(f); } ok(strstr(b, "freeplay = 0") != 0, "free play switched off and saved"); }
	B(A, 1); { W(4); } SDL_CloseJoystick(joy); SDL_DetachVirtualJoystick(jid); { W(5); } ok(board_in.buttons == 0, "pulled out while firing: stops firing"); key(SDLK_P); { W(3); } shot(r, "nopad"); key(SDLK_DOWN); key(SDLK_RETURN); { W(3); } ok(!menu_waiting(), "no pad: does not ask"); key(SDLK_P); { W(3); }
	plug(1); { W(6); } B(A, 1); { W(4); } ok(board_in.buttons == IN_FIRE, "another pad works"); B(A, 0); { W(4); } { TAPB(LB); } shot(r, "playstation"); { TAPB(UP); } { TAPB(A); } { W(5); } ok(0, "Quit game should have quit"); }
	exit(1); }
int main(int c, char **v) { shots = getenv("SHOTS"); SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0x045e/0x02ea,0x054c/0x0ce6"); SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1"); int e = game_main(c, v); printf("quit from the menu; %d checks, failed %d\n", checks, bad); return e || bad; }
