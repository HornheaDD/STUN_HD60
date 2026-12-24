#include "ui.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb/stb_truetype.h"
// Chakra Petch, SIL Open Font License (fonts/OFL.txt)
static const unsigned char font_text[] = {
#embed "fonts/ChakraPetch-SemiBold.ttf"
};
static const unsigned char font_title[] = {
#embed "fonts/ChakraPetch-BoldItalic.ttf"
};
enum { FIRST = 32, COUNT = 95 };
static const float px[UI_SIZES] = { 74, 29, 22, 19 }, spacing[UI_SIZES] = { 3, 0.4f, 0.3f, 3.5f };
static SDL_Renderer *R; static float ox, scale, made; static SDL_Texture *atlas; static int side; static stbtt_packedchar glyph[UI_SIZES][COUNT]; static float cap[UI_SIZES];

// All letters are painted once, at exactly the size they get on this screen (again when the window changes its size).
static bool make_atlas(void) {
	if (atlas) SDL_DestroyTexture(atlas); atlas = NULL; made = scale;
	for (side = 512; side <= 4096 && !atlas; side *= 2) {
		unsigned char *a = malloc((size_t)side * side); if (!a) return false; stbtt_pack_context p; bool ok = stbtt_PackBegin(&p, a, side, side, 0, 2, NULL);
		for (int i = 0; ok && i < UI_SIZES; i++) ok = stbtt_PackFontRange(&p, i == UI_TITLE ? font_title : font_text, 0, px[i] * scale, FIRST, COUNT, glyph[i]);
		stbtt_PackEnd(&p);
		if (ok) { Uint32 *c = malloc((size_t)side * side * 4); if (c) { for (int i = 0; i < side * side; i++) c[i] = (Uint32)a[i] << 24 | 0xffffff;
			atlas = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, side, side); if (atlas) { SDL_UpdateTexture(atlas, NULL, c, side * 4); SDL_SetTextureBlendMode(atlas, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(atlas, SDL_SCALEMODE_LINEAR); } free(c); }
			free(a); break; }
		free(a); }
	for (int i = 0; i < UI_SIZES; i++) cap[i] = -glyph[i]['H' - FIRST].yoff / scale;
	return atlas != NULL; }
bool ui_begin(SDL_Renderer *r, float left) {
	SDL_FRect d; R = r; ox = left; scale = SDL_GetRenderLogicalPresentationRect(r, &d) && d.h > 0 ? d.h / 960 : 1; SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	return made == scale ? atlas != NULL : make_atlas(); }
float ui_width(int z, const char *s) { float w = 0; for (; *s; s++) if (*s >= FIRST && *s < FIRST + COUNT) w += glyph[z][*s - FIRST].xadvance / scale + spacing[z]; return w > 0 ? w - spacing[z] : 0; }
static float snap(float v) { return roundf(v * scale) / scale; }       // whole screen pixels keep the letters sharp
void ui_text(int z, float x, float y, int align, SDL_FColor c, const char *s) {
	if (!atlas) return; x += ox - (align == UI_LEFT ? 0 : ui_width(z, s) * (align == UI_MID ? 0.5f : 1)); y = snap(y + cap[z] / 2); SDL_SetTextureColorModFloat(atlas, c.r, c.g, c.b); SDL_SetTextureAlphaModFloat(atlas, c.a);
	for (; *s; s++) if (*s >= FIRST && *s < FIRST + COUNT) { const stbtt_packedchar *g = &glyph[z][*s - FIRST]; float w = g->x1 - g->x0, h = g->y1 - g->y0; SDL_FRect a = { g->x0, g->y0, w, h }, b = { snap(x) + g->xoff / scale, y + g->yoff / scale, w / scale, h / scale };
		if (w > 0) SDL_RenderTexture(R, atlas, &a, &b); x += g->xadvance / scale + spacing[z]; } }

// A filled outline with a one pixel wide soft rim. n points, clockwise.
enum { ARC = 8, MAXP = 4 * (ARC + 1) };
static void fill(const SDL_FPoint *p, const SDL_FPoint *out, const SDL_FColor *c, int n) {
	SDL_Vertex v[1 + 2 * MAXP]; int id[9 * MAXP], k = 0; memset(v, 0, sizeof v); float f = 0.5f / scale;
	for (int i = 0; i < n; i++) { v[0].position.x += p[i].x / n; v[0].position.y += p[i].y / n; v[0].color.r += c[i].r / n; v[0].color.g += c[i].g / n; v[0].color.b += c[i].b / n; v[0].color.a += c[i].a / n;
		SDL_Vertex *a = &v[1 + i], *b = &v[1 + n + i]; a->position = (SDL_FPoint){ p[i].x - out[i].x * f, p[i].y - out[i].y * f }; b->position = (SDL_FPoint){ p[i].x + out[i].x * f, p[i].y + out[i].y * f }; a->color = b->color = c[i]; b->color.a = 0;
		int j = (i + 1) % n, t[9] = { 0, 1 + i, 1 + j, 1 + i, 1 + n + i, 1 + n + j, 1 + i, 1 + n + j, 1 + j }; memcpy(id + k, t, sizeof t); k += 9; }
	SDL_RenderGeometry(R, NULL, v, 1 + 2 * n, id, k); }
void ui_box(float x, float y, float w, float h, float q, SDL_FColor a, SDL_FColor b, bool across) {
	SDL_FPoint p[MAXP], o[MAXP]; SDL_FColor c[MAXP]; int n = 0; if (w <= 0 || h <= 0) return; x += ox;
	if (q <= 0) { SDL_Vertex v[4] = { { { x, y }, a }, { { x + w, y }, across ? b : a }, { { x + w, y + h }, b }, { { x, y + h }, across ? a : b } }; static const int id[6] = { 0, 1, 2, 0, 2, 3 }; SDL_RenderGeometry(R, NULL, v, 4, id, 6); return; }      // square: no soft rim
	q = SDL_min(q, SDL_min(w, h) / 2);
	for (int s = 0; s < 4; s++) for (int i = 0; i <= ARC; i++) { float t = (s + 2 + (float)i / ARC) * SDL_PI_F / 2, cx = s == 1 || s == 2 ? x + w - q : x + q, cy = s >= 2 ? y + h - q : y + q;
		o[n] = (SDL_FPoint){ cosf(t), sinf(t) }; p[n] = (SDL_FPoint){ cx + o[n].x * q, cy + o[n].y * q }; float m = across ? (p[n].x - x) / w : (p[n].y - y) / h;
		c[n] = (SDL_FColor){ a.r + (b.r - a.r) * m, a.g + (b.g - a.g) * m, a.b + (b.b - a.b) * m, a.a + (b.a - a.a) * m }; n++; }
	fill(p, o, c, n); }
void ui_arrow(float x, float y, float s, SDL_FColor c) {
	x += ox; float h = fabsf(s); SDL_FPoint p[3] = { { x - s * 0.5f, y - h * 0.75f }, { x + s * 0.5f, y }, { x - s * 0.5f, y + h * 0.75f } }, o[3] = { { s < 0 ? 0.5f : -0.5f, -1 }, { s < 0 ? -1 : 1, 0 }, { s < 0 ? 0.5f : -0.5f, 1 } }; SDL_FColor k[3] = { c, c, c }; fill(p, o, k, 3); }
