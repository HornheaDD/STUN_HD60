// S.T.U.N. Runner PC port: window, controls and timing. Game data comes from the player's own ROM set.
// usage: stunrunner [stunrun.zip or a folder with it]     arrows = steer/lean, Ctrl or Space = fire, 5 = coin, 1 or Enter = start, H = HD on/off, Y = HD 2D graphics on/off, 6 = 60 fps on/off, W = widescreen on/off, C = CRT look / scanlines / plain, M = sound on/off, - and + = volume, F11 = full screen, P = pause menu, Esc = quit. Pad buttons: see the pause menu
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include "board.h"
#include "extra.h"
#include "crt.h"
#include "inside.h"
#include "pad.h"
#include "sound.h"
#include "ui.h"
#include "hdbuild.h"
static SDL_Window *win; static SDL_Renderer *ren;
void board_fatal(const char *f, ...) { char b[400]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); fprintf(stderr, "%s (frame %ld)\n", b, board_frames); SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "S.T.U.N. Runner", b, win); exit(3); }
static SDL_AudioStream *au; int mute, volume = 10; static double fill = 2400; static long gaps; static int low = 1 << 30, calls;
// The game makes sound at the speed of its own clock, the sound card plays at its own: keep about 50 ms waiting by playing up to 0.5% faster or slower.
static void sound(void) {
	static float b[SND_RATE]; int k = snd_samples(b, SND_RATE); if (!au) return; int q = SDL_GetAudioStreamQueued(au) / 4;
	if (q == 0) { static float quiet[2400]; SDL_PutAudioStreamData(au, quiet, sizeof quiet); gaps++; fill = 2400; }
	if (++calls > 120 && q < low) low = q;
	if (q < SND_RATE / 5) SDL_PutAudioStreamData(au, b, k * 4);
	fill += (q + k / 2 - fill) * 0.02; SDL_SetAudioStreamFrequencyRatio(au, (float)(1 + SDL_clamp((fill - 2400) / 2400 * 0.01, -0.005, 0.005))); SDL_SetAudioStreamGain(au, mute ? 0 : volume * volume / 100.0f); }
static float approach(float v, float to, float step) { return v < to ? SDL_min(v + step, to) : SDL_max(v - step, to); }
static void read_input(void) {
	static float kx, ky; const bool *k = SDL_GetKeyboardState(NULL); unsigned b = 0;
	float dx, dy, px, py; pad_dpad(&dx, &dy); pad_stick(&px, &py);
	float tx = SDL_clamp((float)(k[SDL_SCANCODE_RIGHT] - k[SDL_SCANCODE_LEFT]) + dx, -1.0f, 1.0f), ty = SDL_clamp((float)(k[SDL_SCANCODE_DOWN] - k[SDL_SCANCODE_UP]) + dy, -1.0f, 1.0f);
	kx = approach(kx, tx, tx == 0 || tx * kx < 0 ? 0.2f : 0.1f); ky = approach(ky, ty, 0.2f);   // keys and the d-pad move the stick over about 1/6 s
	float x = kx + px, y = ky + py;
	if (k[SDL_SCANCODE_LCTRL] || k[SDL_SCANCODE_RCTRL] || k[SDL_SCANCODE_SPACE]) b |= IN_FIRE;
	if (k[SDL_SCANCODE_5]) b |= IN_COIN; if (k[SDL_SCANCODE_1] || (k[SDL_SCANCODE_RETURN] && !k[SDL_SCANCODE_LALT])) b |= IN_START; if (k[SDL_SCANCODE_F2]) b |= IN_SERVICE;
	b |= pad_buttons(); static int held; if (menu_open) { held = 1; return; } if (held) { if (b) b = 0; else held = 0; }   // what was pressed in the menu does not reach the game until it is let go
	static long t; static int demo = -1; if (demo < 0) demo = !!SDL_getenv("AUTOPLAY"); t++;            // AUTOPLAY=1: the same scripted player as in the tests
	if (demo) { b = (t >= 600 && t < 620) || (t >= 640 && t < 660) ? IN_COIN : (t >= 700 && t < 720) || (t >= 900 && t < 920) ? IN_START : t >= 1000 && t / 30 % 2 ? IN_FIRE : 0; x = t > 1100 ? SDL_sinf(t / 70.0f) * 0.47f : 0; y = 0; }
	board_in.buttons = b; board_in.x = (uint8_t)(128 + SDL_clamp(x, -1.0f, 1.0f) * 127); board_in.y = (uint8_t)(128 + SDL_clamp(y, -1.0f, 1.0f) * 127); }
static void fullscreen(void) { SDL_SetWindowFullscreen(win, !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN)); }
// The picture area is 960 high and 1280 or (widescreen) 1706 wide; 4:3 pictures and the menu sit in the middle.
static int area_w(void) { return wide_on ? 1706 : 1280; }
static void set_shape(int resize) {
	SDL_SetRenderLogicalPresentation(ren, area_w(), 960, SDL_LOGICAL_PRESENTATION_LETTERBOX);
	if (resize && !(SDL_GetWindowFlags(win) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED))) { int w, h; SDL_GetWindowSize(win, &w, &h); SDL_Rect u; w = h * area_w() / 960; if (SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(win), &u) && w > u.w) h = (w = u.w) * 960 / area_w(); SDL_SetWindowSize(win, w, h); } }
static int command(int c) { if (c == MENU_FULLSCREEN) fullscreen(); if (c == MENU_WIDE) wide_on = !wide_on, set_shape(1); return c == MENU_QUIT; }   // 1 = quit
// ---- finding the player's stunrun.zip
static SDL_Mutex *mx; static char picked[1024]; static int is_picked;
static void SDLCALL on_pick(void *u, const char *const *l, int f) { if (l && l[0]) { SDL_LockMutex(mx); SDL_strlcpy(picked, l[0], sizeof picked); is_picked = 1; SDL_UnlockMutex(mx); } }     // may come from another thread
// Shown while there is no usable ROM: asks for the zip, by dropping it on the window or with a file window. 0 = the player gives up
static int ask_rom(const char *why, char *path, size_t n) {
	static const SDL_DialogFileFilter zips[] = { { "Zip files", "zip" } }; if (!mx) mx = SDL_CreateMutex(); is_picked = 0;
	for (;;) { SDL_Event e; int open = 0;
		while (SDL_PollEvent(&e)) switch (e.type) {
			case SDL_EVENT_QUIT: return 0; case SDL_EVENT_DROP_FILE: SDL_strlcpy(path, e.drop.data, n); return 1; case SDL_EVENT_GAMEPAD_ADDED: case SDL_EVENT_GAMEPAD_REMOVED: pad_event(&e); break;
			case SDL_EVENT_KEY_DOWN: if (e.key.key == SDLK_ESCAPE) return 0; if (!e.key.repeat && (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER || e.key.key == SDLK_SPACE)) open = 1; break;
			case SDL_EVENT_GAMEPAD_BUTTON_DOWN: if (e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH) open = 1; break; case SDL_EVENT_MOUSE_BUTTON_DOWN: open = 1; break; }
		if (open) SDL_ShowOpenFileDialog(on_pick, NULL, win, zips, 1, NULL, false);
		SDL_LockMutex(mx); int got = is_picked; if (got) SDL_strlcpy(path, picked, n); is_picked = 0; SDL_UnlockMutex(mx); if (got) return 1;
		SDL_SetRenderDrawColor(ren, 13, 13, 34, 255); SDL_RenderClear(ren); ui_begin(ren, 0); const SDL_FColor white = RGBA(255, 255, 255, 255), soft = RGBA(168, 172, 205, 255);
		ui_box(170, 250, 940, 440, 24, RGBA(255, 122, 26, 255), RGBA(96, 40, 190, 255), false); ui_box(172, 252, 936, 436, 22, RGBA(34, 20, 62, 255), RGBA(13, 13, 34, 255), false);
		ui_text(UI_TITLE, 640, 330, UI_MID, white, "S.T.U.N. RUNNER"); ui_text(UI_TEXT, 640, 425, UI_MID, RGBA(255, 160, 90, 255), why);
		ui_text(UI_TEXT, 640, 495, UI_MID, white, "Drop your stunrun.zip here, or press Enter to choose it."); ui_text(UI_SMALL, 640, 545, UI_MID, soft, "The game needs the ROM set of the arcade machine (MAME name: stunrun).");
		ui_text(UI_SMALL, 640, 578, UI_MID, soft, "It is copied to the game's own folder, so this happens only once."); ui_text(UI_SMALL, 640, 640, UI_MID, soft, "Esc: quit"); SDL_RenderPresent(ren);
		const char *lim = SDL_getenv("ASKFRAMES"); static int k; if (lim && ++k >= SDL_atoi(lim)) return 0; SDL_Delay(16); } }
static int exists(const char *p) { return SDL_GetPathInfo(p, NULL); }
// ---- where it may be: next to the game, the usual folders for downloads, and where MAME keeps ROMs. The first good one wins and is copied to our own folder.
typedef struct { const char *own, *nv; char why[300]; int ok; } Search;
static void keep_rom(const char *own, const char *f) { char to[1300]; if (!own[0]) return; snprintf(to, sizeof to, "%sstunrun.zip", own); if (SDL_strcmp(to, f)) SDL_CopyFile(f, to); }
static void try_rom(Search *s, const char *f) { char err[300]; SDL_PathInfo i; if (s->ok || !SDL_GetPathInfo(f, &i) || i.type != SDL_PATHTYPE_FILE) return; if (!board_init(f, s->nv, err, sizeof err)) { s->ok = 1; fprintf(stderr, "ROM: %s\n", f); keep_rom(s->own, f); } else if (!s->why[0]) SDL_strlcpy(s->why, err, sizeof s->why); }
static void try_dir(Search *s, const char *a, const char *b) {                     // stunrun.zip, also "stunrun (1).zip" and the like
	if (s->ok || !a || !a[0]) return; char d[1100], f[1500]; snprintf(d, sizeof d, "%s%s", a, b); size_t l = strlen(d); if (l && (d[l - 1] == '/' || d[l - 1] == '\\')) d[l - 1] = 0; if (!exists(d)) return;
	snprintf(f, sizeof f, "%s/stunrun.zip", d); try_rom(s, f); if (s->ok) return; int n = 0; char **g = SDL_GlobDirectory(d, "stunrun*.zip", SDL_GLOB_CASEINSENSITIVE, &n); for (int i = 0; g && i < n; i++) { snprintf(f, sizeof f, "%s/%s", d, g[i]); try_rom(s, f); } SDL_free(g); }
static int start_game(const char *arg, const char *base, const char *pref, const char *nv) {
	char err[300]; Search s = { pref, nv, "", 0 }; const char *home = SDL_GetUserFolder(SDL_FOLDER_HOME); if (inside_rom_n && !arg) return !board_init("", nv, err, sizeof err);
	if (arg) { if (!board_init(arg, nv, err, sizeof err)) return 1; SDL_strlcpy(s.why, err, sizeof s.why); }
	{ char f[1300]; snprintf(f, sizeof f, "%sstunrun.zip", pref); if (pref[0]) try_rom(&s, f); }
	const char *image = SDL_getenv("APPIMAGE"); if (image) { char d[1100]; SDL_strlcpy(d, image, sizeof d); char *e = SDL_strrchr(d, '/'); if (e) { e[1] = 0; try_dir(&s, d, ""); try_dir(&s, d, "roms"); } }
	static const char *const near_us[] = { "", "roms", "data/roms", "../private" }; for (int i = 0; i < 4; i++) try_dir(&s, base, near_us[i]);
	char *here = SDL_GetCurrentDirectory(); try_dir(&s, here, ""); SDL_free(here);
	static const SDL_Folder user[] = { SDL_FOLDER_DOWNLOADS, SDL_FOLDER_DESKTOP, SDL_FOLDER_DOCUMENTS }; for (int i = 0; i < 3; i++) { try_dir(&s, SDL_GetUserFolder(user[i]), ""); try_dir(&s, SDL_GetUserFolder(user[i]), "roms"); try_dir(&s, SDL_GetUserFolder(user[i]), "mame/roms"); }
	static const char *const in_home[] = { "", "Downloads", "Desktop", "roms", "ROMs", "mame/roms", "mame", ".mame/roms", "Games/mame/roms", "Emulation/roms/arcade", "Emulation/roms/mame", ".local/share/stun60-hd/roms", ".local/share/stun60/roms" }; for (size_t i = 0; i < SDL_arraysize(in_home); i++) try_dir(&s, home, in_home[i]);
#ifdef _WIN32
	static const char *const sys[] = { "C:/mame/roms", "C:/mame", "D:/mame/roms", "C:/Games/mame/roms", "C:/Program Files/mame/roms", "C:/roms", "C:/Emulation/roms/arcade" };
#else
	static const char *const sys[] = { "/usr/share/mame/roms", "/usr/share/games/mame/roms", "/usr/local/share/games/mame/roms", "/usr/local/share/mame/roms", "/var/lib/mame/roms" };
#endif
	for (size_t i = 0; i < SDL_arraysize(sys); i++) try_dir(&s, sys[i], ""); if (s.ok) return 1;
	if (!s.why[0]) snprintf(s.why, sizeof s.why, "stunrun.zip was not found.");
	char f[1024]; while (ask_rom(s.why, f, sizeof f)) if (!board_init(f, nv, err, sizeof err)) { SDL_PathInfo i; if (SDL_GetPathInfo(f, &i) && i.type == SDL_PATHTYPE_FILE) keep_rom(pref, f); return 1; } else SDL_strlcpy(s.why, err, sizeof s.why);
	return 0; }
// Shown in a corner while the HD pictures are being made (first start)
static void draw_note(void) { int d, t; if (!hdbuild_status(&d, &t) || menu_open || !ui_begin(ren, 0)) return; char b[100]; snprintf(b, sizeof b, "Making the HD pictures: %d of %d (only once)", d, t); float w = ui_width(UI_SMALL, b) + 36; ui_box(14, 12, w, 34, 12, RGBA(13, 13, 34, 200), RGBA(13, 13, 34, 200), false); ui_text(UI_SMALL, 14 + w / 2, 29, UI_MID, RGBA(200, 204, 230, 255), b); }
int main(int argc, char **argv) {
	SDL_SetAppMetadata("S.T.U.N. Runner", "1.0", "stunrunner-pc"); SDL_SetHint(SDL_HINT_GAMECONTROLLERCONFIG_FILE, "gamecontrollerdb.txt"); if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
	char nv[1200]; const char *base = SDL_GetBasePath(); char *pref = SDL_GetPrefPath("", "stunrunner-pc");
	if (!base) base = ""; if (!pref) pref = "";
	snprintf(nv, sizeof nv, "%ssettings.nv", pref);
	SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER, "opengl", SDL_HINT_DEFAULT);                    // the CRT look needs it; anything else works without that look
	win = SDL_CreateWindow("S.T.U.N. Runner", 1280, 960, SDL_WINDOW_RESIZABLE); if (win && !(ren = SDL_CreateRenderer(win, NULL))) { SDL_ResetHint(SDL_HINT_RENDER_DRIVER); ren = SDL_CreateRenderer(win, NULL); }
	{ static const unsigned char icon[] = {
#embed "icon.png"
	}; SDL_Surface *s = SDL_LoadPNG_IO(SDL_IOFromConstMem(icon, sizeof icon), true); if (s && win) SDL_SetWindowIcon(win, s); SDL_DestroySurface(s); }
	if (!ren) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; } crt_init(ren);
	SDL_SetRenderVSync(ren, 0); SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, WIDE_W * 3, SCREEN_H * 5); SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
	SDL_Texture *lo = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, WIDE_W, SCREEN_H); SDL_SetTextureScaleMode(lo, SDL_SCALEMODE_LINEAR);
	set_shape(0); if (!start_game(argc > 1 ? argv[1] : NULL, base, pref, nv)) { SDL_Quit(); return 0; }
	char pk[1100]; { const char *home = SDL_GetUserFolder(SDL_FOLDER_HOME); snprintf(pk, sizeof pk, "%shdpack", pref); if (inside_pack_n) pk[0] = 0; else { if (!exists(pk)) snprintf(pk, sizeof pk, "%shdpack", base); if (!exists(pk)) snprintf(pk, sizeof pk, "%s../private/hdpack", base); if (!exists(pk)) snprintf(pk, sizeof pk, "%smame/hdpack/pack", home ? home : ""); if (!exists(pk)) snprintf(pk, sizeof pk, "%s.local/share/stun60-hd/hdpack", home ? home : ""); } }   // HD pictures: ours, or those of the MAME version
	int hd = 1, nimg = hd_init(pk, 3, 5); fprintf(stderr, "%d HD images\n", nimg); hdbuild_start(board_main_rom(), pref);
	char opt[1200]; snprintf(opt, sizeof opt, "%svideo.txt", pref); { FILE *f = fopen(opt, "r"); if (f) { if (fscanf(f, "%d %d %d", &hd, &hd_2d, &it_on) != 3) hd = hd_2d = it_on = 1; if (fscanf(f, "%d %d", &mute, &volume) != 2 || volume < 0 || volume > 10) mute = 0, volume = 10; if (fscanf(f, "%d", &crt_mode) != 1 || crt_mode < 0 || crt_mode >= CRT_MODES) crt_mode = CRT_FULL; if (fscanf(f, "%d", &wide_on) != 1) wide_on = 1; fclose(f); } else wide_on = 1; } set_shape(1);
	snprintf(nv, sizeof nv, "%spad.txt", pref); pad_load(nv);
	SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512"); if (SDL_InitSubSystem(SDL_INIT_AUDIO)) { SDL_AudioSpec as = { SDL_AUDIO_F32, 1, SND_RATE }; au = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &as, NULL, NULL); if (au) SDL_ResumeAudioStreamDevice(au); }
	if (!au) fprintf(stderr, "no sound: %s\n", SDL_GetError());
	Uint64 work = 0, worst = 0;
	const char *lim = SDL_getenv("FRAMES"); long limit = lim ? atol(lim) : 0; int run = 1; Uint64 next = SDL_GetTicksNS(), t0 = next; long late = 0, n = 0; const Uint64 F = 1000000000ull * 317 * 262 / 5000000;
	for (long skip = SDL_getenv("SKIPBOOT") ? 480 : 0; skip > 0; skip--) { static float b[SND_RATE]; board_run_frame(); snd_samples(b, SND_RATE); }
	while (run) { SDL_Event e;
		while (SDL_PollEvent(&e)) switch (e.type) {
			case SDL_EVENT_QUIT: run = 0; break;
			case SDL_EVENT_KEY_DOWN: if (e.key.repeat) break; if (menu_waiting()) { menu_key(e.key.key); break; } if (e.key.key == SDLK_ESCAPE) run = 0; if (e.key.key == SDLK_P) { menu_toggle(); break; } if (e.key.key == SDLK_H) hd = !hd; if (e.key.key == SDLK_Y) hd_2d = !hd_2d; if (e.key.key == SDLK_6) it_on = !it_on; if (e.key.key == SDLK_W) command(MENU_WIDE); if (e.key.key == SDLK_C) crt_mode = (crt_mode + 1) % CRT_MODES; if (e.key.key == SDLK_M) mute = !mute;
				if (e.key.key == SDLK_MINUS || e.key.key == SDLK_KP_MINUS) volume = SDL_max(volume - 1, 0); if (e.key.key == SDLK_EQUALS || e.key.key == SDLK_PLUS || e.key.key == SDLK_KP_PLUS) volume = SDL_min(volume + 1, 10), mute = 0;
				if (e.key.key == SDLK_F11 || (e.key.key == SDLK_RETURN && e.key.mod & SDL_KMOD_ALT)) { fullscreen(); break; }
				if (menu_open) { if (command(menu_key(e.key.key))) run = 0; } break;
			case SDL_EVENT_GAMEPAD_ADDED: case SDL_EVENT_GAMEPAD_REMOVED: pad_event(&e); break; }
		if (command(pad_update())) run = 0;
		long bf = board_frames; Uint64 w0 = SDL_GetTicksNS(); read_input(); if (!menu_open) { board_run_frame(); sound(); n++; }
		int pw, ph; const uint32_t *pic = hd ? hd_picture_async(&pw, &ph) : 0; if (!hd) hd_flush(); int lores = !pic; if (lores) pic = lo_picture(&pw, &ph); SDL_Texture *t = lores ? lo : tex; Uint64 w1 = SDL_GetTicksNS() - w0; work += w1; if (n > 60 && w1 > worst) worst = w1;
		SDL_FRect src = { 0, 0, (float)pw, (float)ph }; SDL_Rect up = { 0, 0, pw, ph }; SDL_UpdateTexture(t, &up, pic, pw * 4); SDL_SetRenderDrawColor(ren, 0, 0, 0, 255); SDL_RenderClear(ren); float pic_w = pw * (hd && !lores ? 1 : 3) > 1536 ? area_w() : 1280; SDL_FRect at = { (area_w() - pic_w) / 2, 0, pic_w, 960 }, dst; bool okr = SDL_GetRenderLogicalPresentationRect(ren, &dst); { float k = dst.w / area_w(); dst.x += at.x * k; dst.w = at.w * k; }
		if (!okr || !crt_draw(ren, t, pic, pw, ph, lores ? ph : ph / 5, dst)) SDL_RenderTexture(ren, t, &src, &at); menu_draw(ren, (area_w() - 1280) / 2); draw_note(); SDL_RenderPresent(ren);
		next += F * (board_frames - bf > 1 ? board_frames - bf : 1); Uint64 now = SDL_GetTicksNS(); if (now < next) SDL_DelayPrecise(next - now); else if (now > next + 100000000) { next = now; late++; } else if (now > next + 2000000) late++;
		if (limit && n >= limit) run = 0; }
	double s = (SDL_GetTicksNS() - t0) * 1e-9; if (limit) printf("%ld frames in %.2f s = %.2f fps, %ld late, work per picture %.1f ms (worst %.1f)\n", n, s, n / s, late, work / 1e6 / n, worst / 1e6), printf("sound: %.0f ms waiting on average, never less than %.0f, ran dry %ld times (the first one is the start), %lu commands lost\n", fill / 48, low / 48.0, gaps, snd_lost);
	{ FILE *f = fopen(opt, "w"); if (f) { fprintf(f, "%d %d %d\n%d %d\n%d\n%d\n", hd, hd_2d, it_on, mute, volume, crt_mode, wide_on); fclose(f); } }
	hdbuild_stop(); pad_save(); board_save(); SDL_Quit(); return 0; }
