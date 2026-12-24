#include "crt.h"
#include <SDL3/SDL_opengl.h>
#include <stdio.h>
int crt_mode = CRT_FULL; static bool ready; static GLuint prog; static GLint u_used, u_texel, u_lines, u_out, u_org, u_look, u_hold, u_glow; static GLuint glow;
#define GL_FUNCS(X) X(PFNGLCREATESHADERPROC, CreateShader) X(PFNGLSHADERSOURCEPROC, ShaderSource) X(PFNGLCOMPILESHADERPROC, CompileShader) X(PFNGLGETSHADERIVPROC, GetShaderiv) X(PFNGLGETSHADERINFOLOGPROC, GetShaderInfoLog) \
	X(PFNGLCREATEPROGRAMPROC, CreateProgram) X(PFNGLATTACHSHADERPROC, AttachShader) X(PFNGLLINKPROGRAMPROC, LinkProgram) X(PFNGLGETPROGRAMIVPROC, GetProgramiv) X(PFNGLUSEPROGRAMPROC, UseProgram) X(PFNGLGETUNIFORMLOCATIONPROC, GetUniformLocation) \
	X(PFNGLUNIFORM1FPROC, Uniform1f) X(PFNGLUNIFORM2FPROC, Uniform2f) X(PFNGLUNIFORM4FPROC, Uniform4f) X(PFNGLACTIVETEXTUREPROC, ActiveTexture) X(PFNGLUNIFORM1IPROC, Uniform1i)
typedef void (APIENTRY *F_iv)(GLenum, GLint *); typedef void (APIENTRY *F_e)(GLenum); typedef void (APIENTRY *F_v)(void); typedef void (APIENTRY *F_bits)(GLbitfield); typedef void (APIENTRY *F_bind)(GLenum, GLuint); typedef void (APIENTRY *F_vp)(GLint, GLint, GLsizei, GLsizei); typedef void (APIENTRY *F_gen)(GLsizei, GLuint *); typedef void (APIENTRY *F_ps)(GLenum, GLint); typedef void (APIENTRY *F_img)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *); typedef void (APIENTRY *F_tp)(GLenum, GLenum, GLint); typedef void (APIENTRY *F_2f)(GLfloat, GLfloat);
#define GL_OLD(X) X(F_iv, GetIntegerv) X(F_e, Disable) X(F_e, Begin) X(F_v, End) X(F_bits, PushAttrib) X(F_v, PopAttrib) X(F_bind, BindTexture) X(F_vp, Viewport) X(F_2f, Vertex2f) X(F_tp, TexParameteri) X(F_gen, GenTextures) X(F_img, TexImage2D) X(F_ps, PixelStorei)
#define DECL(t, n) static t p##n;
GL_FUNCS(DECL) GL_OLD(DECL)

static const char *const vs = "#version 120\nvarying vec2 p; void main() { p = vec2(gl_Vertex.x, 1.0 - gl_Vertex.y); gl_Position = vec4(gl_Vertex.xy * 2.0 - 1.0, 0.0, 1.0); }";
static const char *const fs = "#version 120\n"
"uniform sampler2D pic, glow; varying vec2 p;\n"
"uniform vec2 used, texel, outsize, origin;  // used part of the texture, size of a texel, size and corner of the picture on the screen in pixels\n"
"uniform float lines, hold;                  // hold: how much of a line's own height shows its detail (HD) - 0 = one colour per line\n"
"uniform vec4 look;                          // curve, stripes, glow, scanline depth\n"
"vec3 get(vec2 q) { vec3 c = texture2D(pic, clamp(q * used, texel * 0.5, used - texel * 0.5)).rgb; return c * c; }   // about linear light\n"
"void main() {\n"
"	vec2 c = p * 2.0 - 1.0; c *= 1.0 + look.x * c.yx * c.yx; vec2 q = c * 0.5 + 0.5;\n"
"	float y = q.y * lines, n = floor(y - 0.5) + 0.5, px = lines / outsize.y;   // the two scanlines this point lies between\n"
"	vec3 sum = vec3(0.0);\n"
"	for (int i = 0; i < 2; i++) { float m = n + float(i), d = y - m; vec3 s = get(vec2(q.x, clamp(y, m - hold, m + hold) / lines));\n"
"		vec3 w = mix(vec3(0.20), vec3(0.32), sqrt(s)); w = w * w + px * px / 12.0; sum += s * exp(-d * d / (2.0 * w)) * 1.36; }   // a bright line is a thicker line\n"
"	vec3 col = mix(get(q), sum, look.w);\n"
"	if (look.z > 0.0) { vec3 g = texture2D(glow, q).rgb; col += g * g * look.z; }\n"
"	float k = mod(floor(gl_FragCoord.x - origin.x), 3.0); vec3 stripe = k < 0.5 ? vec3(1.0, 0.0, 0.0) : k < 1.5 ? vec3(0.0, 1.0, 0.0) : vec3(0.0, 0.0, 1.0);\n"
"	col *= 1.0 + look.y * (stripe * 1.5 - 0.5);\n"
"	if (look.x > 0.0) { vec2 e = (1.0 - abs(c)) * outsize * 0.5; float R = outsize.y * 0.03; vec2 a = max(R - e, 0.0); col *= clamp(R - length(a) + 0.5, 0.0, 1.0); }   // round corners, black outside\n"
"	gl_FragColor = vec4(sqrt(clamp(col, 0.0, 1.0)), 1.0); }";

static GLuint compile(GLenum type, const char *src) {
	GLuint s = pCreateShader(type); GLint ok = 0; pShaderSource(s, 1, &src, NULL); pCompileShader(s); pGetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if (!ok) { char b[1000] = ""; pGetShaderInfoLog(s, sizeof b, NULL, b); fprintf(stderr, "CRT shader: %s\n", b); return 0; } return s; }
bool crt_init(SDL_Renderer *r) {
	const char *n = SDL_GetRendererName(r); if (!n || SDL_strcmp(n, "opengl")) return false; SDL_FlushRenderer(r);
	#define LOAD(t, f) if (!(p##f = (t)SDL_GL_GetProcAddress("gl" #f))) return false;
	GL_FUNCS(LOAD) GL_OLD(LOAD)
	GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs); if (!v || !f) return false; GLint ok = 0;
	prog = pCreateProgram(); pAttachShader(prog, v); pAttachShader(prog, f); pLinkProgram(prog); pGetProgramiv(prog, GL_LINK_STATUS, &ok); if (!ok) return false;
	#define U(n) pGetUniformLocation(prog, n)
	u_used = U("used"); u_texel = U("texel"); u_lines = U("lines"); u_out = U("outsize"); u_org = U("origin"); u_look = U("look"); u_hold = U("hold"); u_glow = U("glow"); return ready = true; }
bool crt_ok(void) { return ready; }
const char *crt_name(void) { return !ready ? "not available" : crt_mode == CRT_FULL ? "CRT" : crt_mode == CRT_LINES ? "scanlines" : "off"; }
// A tiny blurred copy of the picture for the glow of bright parts.
enum { GW = 80, GH = 60 };
static void make_glow(const Uint32 *pic, int w, int h) {
	static float a[GH][GW][3], b[GH][GW][3]; static Uint8 out[GH][GW][4];
	for (int y = 0; y < GH; y++) for (int x = 0; x < GW; x++) { unsigned c[3] = { 0, 0, 0 };
		for (int j = 0; j < 6; j++) { const Uint32 *l = pic + (size_t)((y * 6 + j) * 2 + 1) * h / (GH * 12) * w; for (int i = 0; i < 6; i++) { Uint32 v = l[((x * 6 + i) * 2 + 1) * w / (GW * 12)]; unsigned R = v >> 16 & 255, G = v >> 8 & 255, B = v & 255; c[0] += R * R; c[1] += G * G; c[2] += B * B; } }
		for (int k = 0; k < 3; k++) a[y][x][k] = c[k] / 36.0f; }
	for (int y = 0; y < GH; y++) for (int x = 0; x < GW; x++) { int l = x ? x - 1 : 0, m = x < GW - 1 ? x + 1 : x; for (int k = 0; k < 3; k++) b[y][x][k] = (a[y][l][k] + 2 * a[y][x][k] + a[y][m][k]) * 0.25f; }
	for (int y = 0; y < GH; y++) { int u = y ? y - 1 : 0, d = y < GH - 1 ? y + 1 : y; for (int x = 0; x < GW; x++) for (int k = 0; k < 3; k++) out[y][x][k] = (Uint8)(SDL_sqrtf((b[u][x][k] + 2 * b[y][x][k] + b[d][x][k]) * 0.25f) + 0.5f); }
	pActiveTexture(GL_TEXTURE1); if (!glow) pGenTextures(1, &glow); pBindTexture(GL_TEXTURE_2D, glow); GLint al, rl; pGetIntegerv(GL_UNPACK_ALIGNMENT, &al); pGetIntegerv(GL_UNPACK_ROW_LENGTH, &rl); pPixelStorei(GL_UNPACK_ALIGNMENT, 4); pPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
	pTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); pTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); pTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); pTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	pTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, GW, GH, 0, GL_RGBA, GL_UNSIGNED_BYTE, out); pPixelStorei(GL_UNPACK_ALIGNMENT, al); pPixelStorei(GL_UNPACK_ROW_LENGTH, rl); pActiveTexture(GL_TEXTURE0); }
bool crt_draw(SDL_Renderer *r, SDL_Texture *t, const Uint32 *pic, int w, int h, int lines, SDL_FRect d) {
	if (!ready || crt_mode == CRT_OFF) return false; SDL_PropertiesID pr = SDL_GetTextureProperties(t); GLuint id = (GLuint)SDL_GetNumberProperty(pr, SDL_PROP_TEXTURE_OPENGL_TEXTURE_NUMBER, 0); int ww, wh; if (!id || !SDL_GetRenderOutputSize(r, &ww, &wh)) return false;
	float tw, th; SDL_GetTextureSize(t, &tw, &th); SDL_FlushRenderer(r);                    // SDL's own drawing first; afterwards everything is put back the way SDL left it
	GLint op = 0; pGetIntegerv(GL_CURRENT_PROGRAM, &op); pPushAttrib(GL_ALL_ATTRIB_BITS); pActiveTexture(GL_TEXTURE0); pDisable(GL_BLEND); pDisable(GL_SCISSOR_TEST); pDisable(GL_CULL_FACE); pDisable(GL_DEPTH_TEST);
	int x = (int)SDL_roundf(d.x), dw = (int)SDL_roundf(d.w), dh = (int)SDL_roundf(d.h), y = wh - (int)SDL_roundf(d.y) - dh; pViewport(x, y, dw, dh); pBindTexture(GL_TEXTURE_2D, id); pUseProgram(prog);
	int full = crt_mode == CRT_FULL; if (full) make_glow(pic, w, h); pUniform1i(u_glow, 1); pUniform2f(u_used, w / tw, h / th); pUniform2f(u_texel, 1 / tw, 1 / th); pUniform1f(u_lines, (float)lines); pUniform2f(u_out, (float)dw, (float)dh); pUniform2f(u_org, (float)x, (float)y); pUniform1f(u_hold, h > lines ? 0.4f : 0.0f);
	pUniform4f(u_look, full ? 0.03f : 0, full ? 0.22f : 0, full ? 0.14f : 0, full ? 0.85f : 0.8f);
	pBegin(GL_TRIANGLE_STRIP); pVertex2f(0, 0); pVertex2f(1, 0); pVertex2f(0, 1); pVertex2f(1, 1); pEnd(); pUseProgram(op); pPopAttrib(); return true; }
