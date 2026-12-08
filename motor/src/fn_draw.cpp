// Dibujo: escena (vistas, fondos, tiles, instancias), sprites, texto (font_add_sprite) y primitivas.
#include <dirent.h>
#include <map>
#include "runtime.h"
#include "yyc.h"
#include "gfx.h"
#include "debugtour.h"
#include <unordered_map>
#include <chrono>
#include <algorithm>
#include <cmath>
#include <cstring>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../third_party/stb_truetype.h"
namespace vs {
extern void (*gOverlayHook)(Game&);   // capa del runner (menu de trucos), definida abajo
extern void (*gViewDrawHook)(Game&);  // dibujo del runner en coordenadas de la vista (entrada Boss Rush)
extern void (*gPreDrawHook)(Game&);   // ajustes del runner justo antes de dibujar (iconos de botones)

int gWinW = 1024, gWinH = 576;

static inline uint32_t bgr(const Value& v) { return (uint32_t)v.num() & 0xFFFFFF; }

void Game::drawFramePart(const SFrame& f, double left, double top, double w, double h, double x, double y, double xs, double ys, uint32_t col, double alpha) {
    // region visible del frame (recortado por el atlas) en coords del bounding box
    double fx0 = f.tx, fy0 = f.ty, fx1 = f.tx + f.sw, fy1 = f.ty + f.sh;
    double ix0 = std::max(fx0, left), iy0 = std::max(fy0, top), ix1 = std::min(fx1, left + w), iy1 = std::min(fy1, top + h);
    if (ix1 <= ix0 || iy1 <= iy0) return;
    float u0 = (float)(f.sx + (ix0 - fx0)), v0 = (float)(f.sy + (iy0 - fy0));
    float u1 = (float)(f.sx + (ix1 - fx0)), v1 = (float)(f.sy + (iy1 - fy0));
    float X0 = (float)(x + (ix0 - left) * xs), Y0 = (float)(y + (iy0 - top) * ys);
    float X1 = (float)(x + (ix1 - left) * xs), Y1 = (float)(y + (iy1 - top) * ys);
    float xy[8] = {X0, Y0, X1, Y0, X1, Y1, X0, Y1};
    float uv[8] = {u0, v0, u1, v0, u1, v1, u0, v1};
    uint32_t c[4] = {col, col, col, col};
    gfx::hudAnchor((float)x, (float)y);
    gfx::quad(f.tex, xy, uv, c, (float)alpha);
}

static void frameQuadCS(const SFrame& f, double ox, double oy, double x, double y, double xs, double ys, double ca, double sa, const uint32_t c[4], double alpha);
static void frameQuad(const SFrame& f, double ox, double oy, double x, double y, double xs, double ys, double rot, const uint32_t c[4], double alpha) {
    double ca = 1, sa = 0;   // rotacion 0 (lo normal): cos/sin exactos sin llamar a libm (~1 us cada uno en la Vita)
    if (rot != 0) {   // el ultimo angulo se guarda (los brazos de The Guardian dibujan dos veces con el mismo)
        static double ur = 0, uc = 1, us = 0;
        if (rot != ur) { double a = rot * M_PI / 180.0; ur = rot; uc = std::cos(a); us = std::sin(a); }
        ca = uc; sa = us;
    }
    frameQuadCS(f, ox, oy, x, y, xs, ys, ca, sa, c, alpha);
}
static void frameQuadCS(const SFrame& f, double ox, double oy, double x, double y, double xs, double ys, double ca, double sa, const uint32_t c[4], double alpha) {
    double lx0 = f.tx - ox, ly0 = f.ty - oy, lx1 = lx0 + f.sw, ly1 = ly0 + f.sh;
    auto P = [&](double lx, double ly, float& X, float& Y) {
        double px = lx * xs, py = ly * ys;
        X = (float)(x + px * ca + py * sa); Y = (float)(y - px * sa + py * ca);
    };
    float xy[8];
    P(lx0, ly0, xy[0], xy[1]); P(lx1, ly0, xy[2], xy[3]); P(lx1, ly1, xy[4], xy[5]); P(lx0, ly1, xy[6], xy[7]);
    float uv[8] = {(float)f.sx, (float)f.sy, (float)(f.sx + f.sw), (float)f.sy, (float)(f.sx + f.sw), (float)(f.sy + f.sh), (float)f.sx, (float)(f.sy + f.sh)};
    gfx::hudAnchor((float)x, (float)y);
    gfx::quad(f.tex, xy, uv, c, (float)alpha);
}

int gBarraSpr = -1; bool gBarraLogros = false; void momoBarraLogros(Game& g, double x, double y, bool elegida);   // logros.cpp
// Esquina mas lejana del origen en cualquier frame (sin escala): circulo que contiene el sprite con cualquier giro
double spriteRadio(const Game& g, int spr) {
    struct R { const void* p = nullptr; size_t n = 0; double r = 0; }; static std::vector<R> t;
    const RSprite& s = g.sprites[spr];
    if ((size_t)spr >= t.size()) t.resize(g.sprites.size());
    R& k = t[spr];
    if (k.p != s.frames.data() || k.n != s.frames.size()) {
        k.p = s.frames.data(); k.n = s.frames.size(); k.r = 0;
        for (auto& f : s.frames) { double lx = (double)f.tx - s.ox, ly = (double)f.ty - s.oy;
            k.r = std::max(k.r, std::hypot(std::max(std::fabs(lx), std::fabs(lx + f.sw)), std::max(std::fabs(ly), std::fabs(ly + f.sh)))); }
    }
    return k.r;
}
// Sprite entero fuera de lo que ve la camara: no pinta nada, asi que se ahorra girarlo y mandarlo (VS_SINRECORTE para comparar)
static bool fueraDeCamara(const Game& g, int spr, double x, double y, double xs, double ys, double alpha) {
    static const bool sin = std::getenv("VS_SINRECORTE") != nullptr; double c[4];
    if (sin) return false;
    if (gfx::sinEfecto((float)alpha)) return true;   // invisible (p. ej. los ~150 oMiniFridaScanner de rmCastle29)
    if (gfx::hudGet().on || !gfx::cameraRect(c)) return false;
    double R = spriteRadio(g, spr) * std::max(std::fabs(xs), std::fabs(ys)) + 2.0;
    return x + R < c[0] || x - R > c[2] || y + R < c[1] || y - R > c[3];
}
// Objetos cuyo Draw solo pinta sus propios sprites en su sitio y deja la mezcla normal (292 algas en room_forest_upper):
// fuera de la camara se ahorra el evento entero. VS_SINRECORTE para comparar
static bool adornoFuera(Game& g, const Instance* i) {
    static const bool sin = std::getenv("VS_SINRECORTE") != nullptr; static int alga = -2, roca = -2, s1 = -1, s2 = -1;
    if (alga == -2) {
        auto ob = [&](const char* n) { auto it = g.d.objByName.find(n); return it == g.d.objByName.end() ? -1 : it->second; };
        auto sp = [&](const char* n) { auto it = g.d.spriteByName.find(n); return it == g.d.spriteByName.end() ? -1 : it->second; };
        s1 = sp("spr_destructable_seaweed"); s2 = sp("spr_seaweed_leaf"); roca = ob("obj_destructable_rock"); alga = s1 >= 0 && s2 >= 0 ? ob("obj_destructable_seaweed") : -1;
    }
    if (sin || (i->obj != alga && i->obj != roca) || i->obj < 0) return false;
    double c[4]; if (gfx::hudGet().on || !gfx::cameraRect(c)) return false;
    double R = i->sprite >= 0 ? spriteRadio(g, i->sprite) : 0;
    if (i->obj == alga) R = std::max(R, std::max(spriteRadio(g, s1), spriteRadio(g, s2)));
    R = R * std::max(1.0, std::max(std::fabs((double)i->xscale), std::fabs((double)i->yscale))) + 2.0;
    if (!(i->x + R < c[0] || i->x - R > c[2] || i->y + R < c[1] || i->y - R > c[3])) return false;
    g.blendMode = 0; gfx::setBlend(0);
    return true;
}
void Game::drawSpriteFrame(int spr, double sub, double x, double y, double xs, double ys, double rot, uint32_t col, double alpha) {
    if (spr < 0 || spr >= (int)sprites.size()) return;
    const RSprite& s = sprites[spr];
    if (s.frames.empty()) return;
    int n = (int)s.frames.size();
    int fi = (int)std::floor(sub); fi %= n; if (fi < 0) fi += n;
    if (gBarraSpr == spr) {   // barra de pausa: hueco para la pestana de logros (yyc.cpp)
        if (fi < 5) x = 169 + 20 * (fi == 4 ? 5 : fi); else if (fi == 5 && x > 200) return;   // con la pestana nueva el juego resalta su "icono 5", que es una flecha
        else if (fi == 5) momoBarraLogros(*this, 249, y, gBarraLogros);
    }
    if (fueraDeCamara(*this, spr, x, y, xs, ys, alpha)) return;
    uint32_t c[4] = {col, col, col, col};
    frameQuad(s.frames[fi], s.ox, s.oy, x, y, xs, ys, rot, c, alpha);
}

// drawSpriteFrame con seno y coseno en float (adornos que giran: cientos por frame; en la Vita los de double cuestan ~1 us cada uno)
void drawSpriteFrameRapido(Game& g, int spr, double sub, double x, double y, double xs, double ys, double rot, uint32_t col, double alpha) {
    if (spr < 0 || spr >= (int)g.sprites.size()) return;
    const RSprite& s = g.sprites[spr]; if (s.frames.empty()) return;
    int n = (int)s.frames.size(), fi = (int)std::floor(sub) % n; if (fi < 0) fi += n;
    float a = (float)(rot * M_PI / 180.0); uint32_t c[4] = {col, col, col, col};
    frameQuadCS(s.frames[fi], s.ox, s.oy, x, y, xs, ys, std::cos(a), std::sin(a), c, alpha);
}

// el mismo sprite con varias escalas (xys: n pares): como n llamadas a drawSpriteFrame, con el seno y el coseno una sola vez
void Game::drawSpriteFrameScales(int spr, double sub, double x, double y, const double* xys, int n, double rot, uint32_t col, double alpha) {
    if (spr < 0 || spr >= (int)sprites.size()) return;
    const RSprite& s = sprites[spr];
    if (s.frames.empty()) return;
    int nf = (int)s.frames.size();
    int fi = (int)std::floor(sub); fi %= nf; if (fi < 0) fi += nf;
    uint32_t c[4] = {col, col, col, col};
    double ca = 1, sa = 0;
    if (rot != 0) {   // cache de angulos exactos (las particulas usan pocos): el mismo resultado sin llamar a libm
        static double kr[16], kc[16], ks[16]; static int kn = 0, kp = 0; int h = -1;
        for (int q = 0; q < kn; q++) if (kr[q] == rot) { h = q; break; }
        if (h < 0) { double a = rot * M_PI / 180.0; h = kn < 16 ? kn++ : (kp++ & 15); kr[h] = rot; kc[h] = std::cos(a); ks[h] = std::sin(a); }
        ca = kc[h]; sa = ks[h];
    }
    const SFrame& f = s.frames[fi];
    if (n <= 4) {   // grabacion directa (barreras): las mismas cuentas que frameQuadCS
        float xy[32];
        double lx0 = f.tx - s.ox, ly0 = f.ty - s.oy, lx1 = lx0 + f.sw, ly1 = ly0 + f.sh;
        for (int k = 0; k < n; k++) {
            double xs = xys[2 * k], ys = xys[2 * k + 1]; float* o = xy + k * 8;
            auto P = [&](double lx, double ly, float& X, float& Y) { double px = lx * xs, py = ly * ys; X = (float)(x + px * ca + py * sa); Y = (float)(y - px * sa + py * ca); };
            P(lx0, ly0, o[0], o[1]); P(lx1, ly0, o[2], o[3]); P(lx1, ly1, o[4], o[5]); P(lx0, ly1, o[6], o[7]);
        }
        float uv[8] = {(float)f.sx, (float)f.sy, (float)(f.sx + f.sw), (float)f.sy, (float)(f.sx + f.sw), (float)(f.sy + f.sh), (float)f.sx, (float)(f.sy + f.sh)};
        if (gfx::quadsRecord(f.tex, xy, n, uv, col, (float)alpha)) return;
    }
    for (int k = 0; k < n; k++) frameQuadCS(f, s.ox, s.oy, x, y, xys[2 * k], xys[2 * k + 1], ca, sa, c, alpha);
}

void Game::drawInstanceDefault(Instance* i) {
    if (i->sprite >= 0) drawSpriteFrame(i->sprite, i->image_index, i->x, i->y, i->xscale, i->yscale, i->angle, i->blend, i->alpha);
}

// ------------------------------------------------------------------ fuentes (font_add_sprite)
struct RGlyph { SFrame f; double w = 0, offset = 0; bool valid = false; };
struct RFont { int first = 32; std::vector<RGlyph> glyphs; double lineH = 16, spaceW = 8; int spr = -1; double sep = 0; bool prop = true; };
static std::vector<RFont> gFonts;

static const RGlyph* glyphFor(const RFont& f, uint32_t ch) {
    int k = (int)ch - f.first;
    if (k < 0 || k >= (int)f.glyphs.size()) return nullptr;
    return &f.glyphs[k];
}

static uint32_t baseChar(uint32_t cp, int& mark);
// ---- Fuente alternativa (menu de MODS: Fuente = Sistema). La plataforma rasteriza cada glifo (Vita: fuente del
// sistema con scePvf, sin distribuir ningun archivo de fuente; PC: una TTF de Windows, solo para pruebas) y aqui se
// juntan en un atlas con filtro lineal. Tiene acentos, enie y signos de apertura propios.
bool (*gFontOpen)(float px, float& ascent, float& lineH) = nullptr;
bool (*gFontGlyph)(uint32_t cp, std::vector<uint8_t>& alpha, int& w, int& h, int& xoff, int& yoff, float& adv) = nullptr;
struct AltGlyph { float u0, v0, u1, v1, xoff, yoff, w, h, adv; };
static struct { bool tried = false, ok = false; int tex = -1; float px = 32, ascent = 0, lineH = 0; std::unordered_map<uint32_t, AltGlyph> g; } gAlt;
// Letras propias: cada .ttf de la carpeta "fuentes" (junto a "lang") es un estilo mas, del 5 en adelante y por orden de nombre.
extern std::vector<std::string> gLangDirs;
static const int kLetrasSistema = 5;
static const std::vector<std::string>& letrasTtf() {
    static std::vector<std::string> v; static bool leido = false;
    if (leido) return v;
    leido = true;
    std::map<std::string, std::string> m;   // nombre -> ruta; la primera carpeta manda
    for (auto& d : gLangDirs) {
        std::string dir = d.substr(0, d.size() - 4) + "fuentes";   // ".../lang" -> ".../fuentes"
        if (DIR* h = opendir(dir.c_str())) {
            while (dirent* e = readdir(h)) { std::string n = e->d_name; if (n.size() > 4 && (n.substr(n.size() - 4) == ".ttf" || n.substr(n.size() - 4) == ".TTF")) m.insert({n, dir + "/" + n}); }
            closedir(h);
        }
    }
    for (auto& kv : m) v.push_back(kv.second);
    logf("[fuente] %d letras propias en la carpeta fuentes\n", (int)v.size());
    return v;
}
int letraTotal() { return kLetrasSistema + (int)letrasTtf().size(); }
std::string letraNombre(int i) {
    static const char* k[] = {"Original", "Negrita", "Normal", "Estrecha", "Con remates"};
    if (i < 0 || i >= letraTotal()) i = 0;
    if (i < kLetrasSistema) return k[i];
    std::string s = letrasTtf()[i - kLetrasSistema]; s = s.substr(s.rfind('/') + 1); return s.substr(0, s.size() - 4);
}
static std::vector<unsigned char> gTtfDatos; static stbtt_fontinfo gTtfInfo; static float gTtfEsc = 1;
static bool ttfOpen(const std::string& ruta, float px, float& ascent, float& lineH) {
    FILE* f = std::fopen(ruta.c_str(), "rb"); if (!f) return false;
    std::fseek(f, 0, SEEK_END); long n = std::ftell(f); std::fseek(f, 0, SEEK_SET);
    if (n < 12 || n > 2 * 1024 * 1024) { std::fclose(f); return false; }
    gTtfDatos.resize(n); size_t rd = std::fread(gTtfDatos.data(), 1, n, f); std::fclose(f);
    int of = (long)rd == n ? stbtt_GetFontOffsetForIndex(gTtfDatos.data(), 0) : -1;
    if (of < 0 || !stbtt_InitFont(&gTtfInfo, gTtfDatos.data(), of)) return false;
    gTtfEsc = stbtt_ScaleForPixelHeight(&gTtfInfo, px);
    int x0, y0 = 0, x1, y1 = 0, aw = 0, lsb; stbtt_GetCodepointBox(&gTtfInfo, 'H', &x0, &y0, &x1, &y1); stbtt_GetCodepointHMetrics(&gTtfInfo, 'n', &aw, &lsb);
    // mismo alto de mayusculas que las del sistema, sin que las letras anchas pasen del ancho de la original
    ascent = y1 * gTtfEsc; lineH = std::max(y1 * gTtfEsc / 0.64f, aw * gTtfEsc / 0.57f);
    return lineH > 0;
}
static bool ttfGlyph(uint32_t cp, std::vector<uint8_t>& alpha, int& w, int& h, int& xoff, int& yoff, float& adv) {
    int gi = stbtt_FindGlyphIndex(&gTtfInfo, (int)cp); if (gi == 0 && cp != 32) return false;
    int aw, lsb; stbtt_GetGlyphHMetrics(&gTtfInfo, gi, &aw, &lsb); adv = aw * gTtfEsc;
    int x0, y0, x1, y1; stbtt_GetGlyphBitmapBox(&gTtfInfo, gi, gTtfEsc, gTtfEsc, &x0, &y0, &x1, &y1);
    w = std::max(0, x1 - x0); h = std::max(0, y1 - y0); xoff = x0; yoff = y0;
    alpha.assign((size_t)w * h, 0);
    if (w > 0 && h > 0) stbtt_MakeGlyphBitmap(&gTtfInfo, alpha.data(), w, h, w, gTtfEsc, gTtfEsc, gi);
    return true;
}
static double fontNowMs() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
// Cache del atlas (1.3: rasterizarlo con scePvf cuesta ~640 ms en el primer frame). La plataforma pone la ruta; se
// genera en la propia consola a partir de su fuente del sistema, igual que el resto de vsdata.
std::string gFontCachePath;
// 9.9: estilo de la fuente del sistema (MODS): 1 negrita, 2 normal, 3 estrecha, 4 con remates. La plataforma lo lee al
// abrir la fuente. Cada estilo tiene su atlas y su cache (el 1 conserva el nombre de antes).
int gAltStyle = 1;
static int gAltBuiltStyle = 0;
static std::string altCachePath() {
    if (gAltStyle >= kLetrasSistema) return "";   // las propias no se guardan: la carpeta puede cambiar
    if (gFontCachePath.empty() || gAltStyle == 1) return gFontCachePath;
    std::string p = gFontCachePath; size_t dot = p.rfind('.');
    return (dot == std::string::npos ? p : p.substr(0, dot)) + "_" + std::to_string(gAltStyle) + (dot == std::string::npos ? "" : p.substr(dot));
}
static bool altFromCache(double tA) {
    std::string cp = altCachePath();
    if (cp.empty()) return false;
    FILE* f = std::fopen(cp.c_str(), "rb");
    if (!f) return false;
    char mg[4]; uint32_t ver = 0, W = 0, H = 0, n = 0; float px = 0, asc = 0, lh = 0;
    bool ok = std::fread(mg, 1, 4, f) == 4 && !std::memcmp(mg, "VSFC", 4) && std::fread(&ver, 4, 1, f) == 1 && ver == 1 &&
              std::fread(&px, 4, 1, f) == 1 && std::fread(&asc, 4, 1, f) == 1 && std::fread(&lh, 4, 1, f) == 1 &&
              std::fread(&W, 4, 1, f) == 1 && std::fread(&H, 4, 1, f) == 1 && std::fread(&n, 4, 1, f) == 1 &&
              px == gAlt.px && W > 0 && W <= 4096 && H > 0 && H <= 4096 && n > 20 && n < 2000 && std::isfinite(lh) && lh > 0;
    std::unordered_map<uint32_t, AltGlyph> gl;
    for (uint32_t k = 0; ok && k < n; k++) { uint32_t cp; AltGlyph a; ok = std::fread(&cp, 4, 1, f) == 1 && std::fread(&a, sizeof a, 1, f) == 1; gl[cp] = a; }
    std::vector<uint8_t> alpha((size_t)W * H);
    ok = ok && std::fread(alpha.data(), 1, alpha.size(), f) == alpha.size();
    std::fclose(f);
    if (!ok) return false;
    std::vector<uint8_t> rgba((size_t)W * H * 4);
    for (size_t i = 0; i < alpha.size(); i++) { rgba[i * 4] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = 255; rgba[i * 4 + 3] = alpha[i]; }
    gAlt.tex = gfx::createDynamic(rgba.data(), (int)W, (int)H, true);
    if (gAlt.tex == -1) return false;
    gAlt.ascent = asc; gAlt.lineH = lh; gAlt.g = std::move(gl); gAlt.ok = true;
    logf("[fuente] fuente del sistema desde la cache: %d glifos en %.0f ms\n", (int)gAlt.g.size(), fontNowMs() - tA);
    return true;
}
static void altToCache(int W, int H, const std::vector<uint8_t>& rgba) {
    std::string cp = altCachePath();
    if (cp.empty()) return;
    FILE* f = std::fopen(cp.c_str(), "wb");
    if (!f) return;
    uint32_t ver = 1, w = W, h = H, n = (uint32_t)gAlt.g.size();
    std::fwrite("VSFC", 1, 4, f); std::fwrite(&ver, 4, 1, f); std::fwrite(&gAlt.px, 4, 1, f); std::fwrite(&gAlt.ascent, 4, 1, f);
    std::fwrite(&gAlt.lineH, 4, 1, f); std::fwrite(&w, 4, 1, f); std::fwrite(&h, 4, 1, f); std::fwrite(&n, 4, 1, f);
    for (auto& [cp, a] : gAlt.g) { std::fwrite(&cp, 4, 1, f); std::fwrite(&a, sizeof a, 1, f); }
    std::vector<uint8_t> alpha((size_t)W * H);
    for (size_t i = 0; i < alpha.size(); i++) alpha[i] = rgba[i * 4 + 3];
    std::fwrite(alpha.data(), 1, alpha.size(), f);
    std::fclose(f);
}
static bool altBuild() {
    gAlt.tried = true;
    double tA = fontNowMs();
    if (altFromCache(tA)) return true;
    bool ttf = gAltStyle >= kLetrasSistema;
    auto abre = [&](float px, float& a, float& l) { return ttf ? ttfOpen(letrasTtf()[gAltStyle - kLetrasSistema], px, a, l) : gFontOpen && gFontGlyph && gFontOpen(px, a, l); };
    if (!abre(gAlt.px, gAlt.ascent, gAlt.lineH) || !std::isfinite(gAlt.lineH) || gAlt.lineH <= 0) { logf("[fuente] sin fuente del sistema\n"); return false; }
    std::vector<uint32_t> set;
    for (uint32_t c = 32; c < 127; c++) set.push_back(c);
    for (uint32_t c = 160; c < 256; c++) set.push_back(c);
    for (uint32_t c : {0x2018u, 0x2019u, 0x201Cu, 0x201Du, 0x2013u, 0x2014u, 0x2026u}) set.push_back(c);
    const int W = 1024; int H = 0, x = 2, y = 2, rowH = 0;
    struct Raw { uint32_t cp; std::vector<uint8_t> a; int w, h, xo, yo, ax, ay; float adv; };
    std::vector<Raw> raws;
    for (uint32_t c : set) {
        Raw r; r.cp = c;
        if (!(ttf ? ttfGlyph : gFontGlyph)(c, r.a, r.w, r.h, r.xo, r.yo, r.adv)) continue;
        if (r.w + 4 > W) continue;
        if (x + r.w + 2 > W) { x = 2; y += rowH + 2; rowH = 0; }
        r.ax = x; r.ay = y; x += r.w + 2; rowH = std::max(rowH, r.h);
        raws.push_back(std::move(r));
    }
    H = 1; while (H < y + rowH + 2) H *= 2;
    std::vector<uint8_t> rgba((size_t)W * H * 4, 0);
    for (auto& r : raws) {
        for (int j = 0; j < r.h; j++) for (int i = 0; i < r.w; i++) {
            uint8_t* p = &rgba[(((size_t)(r.ay + j)) * W + r.ax + i) * 4];
            p[0] = p[1] = p[2] = 255; p[3] = r.a[(size_t)j * r.w + i];
        }
        gAlt.g[r.cp] = AltGlyph{(float)r.ax, (float)r.ay, (float)(r.ax + r.w), (float)(r.ay + r.h), (float)r.xo, (float)r.yo, (float)r.w, (float)r.h, r.adv};
    }
    gAlt.tex = gfx::createDynamic(rgba.data(), W, H, true);
    int inked = 0; for (auto& r : raws) for (uint8_t v : r.a) if (v) { inked++; break; }
    gAlt.ok = gAlt.tex != -1 && !gAlt.g.empty() && inked > 20;   // sin tinta (fuente rota): se queda la fuente del juego
    if (gAlt.ok) altToCache(W, H, rgba);
    logf("[fuente] fuente del sistema: %d glifos (%d con tinta) en %.0f ms, atlas %dx%d, %.0f px (ascenso %.1f, linea %.1f)%s\n", (int)gAlt.g.size(), inked, fontNowMs() - tA, W, H,
         (double)gAlt.px, (double)gAlt.ascent, (double)gAlt.lineH, gAlt.ok ? "" : " -> NO se usa (queda la fuente del juego)");
    return gAlt.ok;
}
static bool altOn() {
    if (gMods.font < 1 || gMods.font >= letraTotal()) return false;
    if (gMods.font != gAltBuiltStyle) {   // cambio de estilo en MODS: atlas nuevo
        if (gAlt.tex != -1) gfx::freeDynamic(gAlt.tex);
        gAlt.tex = -1; gAlt.ok = false; gAlt.tried = false; gAlt.g.clear();
        gAltStyle = gMods.font; gAltBuiltStyle = gMods.font;
    }
    if (!gAlt.tried) altBuild();
    return gAlt.ok;
}
static const AltGlyph* altGlyph(uint32_t cp) {
    auto it = gAlt.g.find(cp);
    if (it == gAlt.g.end()) { int mk; uint32_t b = baseChar(cp, mk); it = gAlt.g.find(b); if (it == gAlt.g.end()) return nullptr; }
    return &it->second;
}
// 24-11 (pedido del usuario): las fuentes del sistema que no son negrita se veian pequenas: uno o dos tamanos mas
static double altScale(const RFont& f) {
    double k = gAltBuiltStyle == 2 ? 1.12 : gAltBuiltStyle == 3 ? 1.20 : gAltBuiltStyle == 4 ? 1.15 : 1.0;   // normal, estrecha, remates
    return f.lineH * 1.0 / gAlt.lineH * k;   // Aquatic: las fuentes pixeladas llenan la celda; con 0,82 salia bastante mas pequena
}

// ---- Texto del runner: UTF-8, letras acentuadas compuestas e iconos de botones
// Las cadenas del juego son ASCII; las traducciones vienen en UTF-8. Un byte que no forma UTF-8 valido se toma como
// Latin-1. La fuente del juego no tiene a e i o u n con acento ni signos de apertura: se dibuja la letra base y el
// runner anade la marca encima (tilde, virgulilla, dieresis) o gira el glifo (los signos de apertura).
// Codigos 0x11..0x1A = iconos de botones de la Vita (debugtour.cpp cambia los nombres de boton del juego por ellos).
static void decodeUtf8(const std::string& s, std::vector<uint32_t>& out) {
    out.clear();
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        int n = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
        if (n > 0 && i + n >= s.size()) break;   // letra cortada al final (efecto máquina de escribir por bytes): no se dibuja
        bool ok = n >= 0 && i + n < s.size();
        for (int k = 1; ok && k <= n; k++) ok = ((unsigned char)s[i + k] >> 6) == 2;
        if (!ok || n == 0) { out.push_back(c); i++; continue; }
        uint32_t cp = c & (0x3F >> n);
        for (int k = 1; k <= n; k++) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
        out.push_back(cp); i += n + 1;
    }
}
// La fuente tiene la letra acentuada (las alemanas de Aquatic, 32-255): se usa tal cual, sin componerla
static bool propia(const RFont& f, uint32_t cp) { if (cp < 0xA1 || cp > 0xFF) return false; const RGlyph* g = glyphFor(f, cp); return g && g->valid && g->f.sw > 1; }
enum { MK_NONE, MK_ACUTE, MK_GRAVE, MK_TILDE, MK_DIAER, MK_CIRC, MK_INV };
static uint32_t baseChar(uint32_t cp, int& mark) {
    mark = MK_NONE;
    switch (cp) {
        case 0xE1: mark = MK_ACUTE; return 'a'; case 0xE9: mark = MK_ACUTE; return 'e'; case 0xED: mark = MK_ACUTE; return 'i';
        case 0xF3: mark = MK_ACUTE; return 'o'; case 0xFA: mark = MK_ACUTE; return 'u';
        case 0xC1: mark = MK_ACUTE; return 'A'; case 0xC9: mark = MK_ACUTE; return 'E'; case 0xCD: mark = MK_ACUTE; return 'I';
        case 0xD3: mark = MK_ACUTE; return 'O'; case 0xDA: mark = MK_ACUTE; return 'U';
        case 0xE0: mark = MK_GRAVE; return 'a'; case 0xE8: mark = MK_GRAVE; return 'e'; case 0xF2: mark = MK_GRAVE; return 'o';
        case 0xF1: mark = MK_TILDE; return 'n'; case 0xD1: mark = MK_TILDE; return 'N';
        case 0xFC: mark = MK_DIAER; return 'u'; case 0xDC: mark = MK_DIAER; return 'U';
        case 0xBF: mark = MK_INV; return '?'; case 0xA1: mark = MK_INV; return '!';
        case 0xE7: return 'c'; case 0xC7: return 'C';
        case 0xAB: case 0xBB: case 0x201C: case 0x201D: return '"';
        case 0x2018: case 0x2019: return '\'';
        case 0x2014: case 0x2013: return '-';
        case 0x2026: return '.';
        default: return cp;
    }
}
static bool isIcon(uint32_t c) { return c >= 0x11 && c <= 0x1C; }   // 0x1B y 0x1C: izquierda y derecha de la cruceta
static const char* iconText(uint32_t c) {
    switch (c) { case 0x15: return "L"; case 0x16: return "R"; case 0x17: return "L1"; case 0x18: return "R1";
                 case 0x19: return "START"; case 0x1A: return "SELECT"; default: return ""; }
}
static double asciiWidth(const RFont& f, const char* t) {
    double w = 0; for (; *t; t++) { const RGlyph* g = glyphFor(f, (unsigned char)*t); w += g ? g->w + f.sep : f.spaceW; } return w;
}
static double iconPillTextScale(uint32_t c) { return c >= 0x19 ? 0.5 : 0.72; }
static double iconWidth(const RFont& f, uint32_t c) {
    double L = f.lineH;
    if (c <= 0x14 || c >= 0x1B) return L * 0.92;
    return asciiWidth(f, iconText(c)) * iconPillTextScale(c) + L * 0.5;
}
static double charAdvance(const RFont& f, uint32_t cp) {
    if (isIcon(cp)) return iconWidth(f, cp) + f.sep;
    if (altOn()) { const AltGlyph* a = altGlyph(cp); double k = altScale(f); return a ? a->adv * k : f.spaceW; }
    int mk; uint32_t b = propia(f, cp) ? cp : baseChar(cp, mk);
    const RGlyph* g = glyphFor(f, b);
    return g ? g->w + f.sep : f.spaceW;
}
static double textLineWidth(const RFont& f, const std::string& s, size_t a, size_t b) {
    static std::vector<uint32_t> cps;
    decodeUtf8(s.substr(a, b - a), cps);
    double w = 0;
    for (uint32_t cp : cps) w += charAdvance(f, cp);
    return w;
}

// separa en lineas: '#' es salto (salvo "\#"), wrap por ancho w (si > 0)
static void splitLines(const RFont& f, const std::string& in, double maxW, std::vector<std::string>& out) {
    std::string cur;
    std::vector<std::string> hard;
    for (size_t i = 0; i < in.size(); i++) {
        char ch = in[i];
        if (ch == '\\' && i + 1 < in.size() && in[i + 1] == '#') { cur += '#'; i++; continue; }
        if (ch == '#' || ch == '\n') { hard.push_back(cur); cur.clear(); continue; }
        if (ch == '\r') continue;
        cur += ch;
    }
    hard.push_back(cur);
    for (auto& line : hard) {
        if (maxW <= 0) { out.push_back(line); continue; }
        std::string acc; size_t pos = 0;
        while (pos <= line.size()) {
            size_t sp = line.find(' ', pos);
            std::string word = line.substr(pos, sp == std::string::npos ? std::string::npos : sp - pos);
            std::string test = acc.empty() ? word : acc + " " + word;
            if (!acc.empty() && textLineWidth(f, test, 0, test.size()) > maxW) { out.push_back(acc); acc = word; }
            else acc = test;
            if (sp == std::string::npos) break;
            pos = sp + 1;
        }
        out.push_back(acc);
    }
}

const std::string* langDrawAlias(const std::string& s);   // lang.cpp
const std::string* logroMenuAlias(const std::string& s);  // logros.cpp: "Full Screen" -> logros (en ingles)
std::string gMaxTextSwap;
extern bool gMomoDraw;
void Game::drawText(double x, double y, const std::string& s0, double xs, double ys, double ang, uint32_t c1, uint32_t c2, uint32_t c3, uint32_t c4, double alpha, double sep, double w) {
    if (fontCur < 0 || fontCur >= (int)gFonts.size()) return;
    if (static const char* tl = std::getenv("VS_TEXTLOG"); tl && frame == std::atoi(tl)) logf("[texto] '%s' x=%.3f y=%.3f esc=%.3f,%.3f ang=%.1f h=%d v=%d fuente=%d destino=%d alfa=%.2f color=%06x lineH=%.1f%c", s0.c_str(), x, y, xs, ys, ang, drawHalign, drawValign, fontCur, gfx::surfaceTarget(), alpha, c1, gFonts[fontCur].lineH, 10);   // pruebas (PC)
    // 9.9: tamano del texto (MODS). Letras mas pequenas con el mismo ancho de caja: menos lineas y cabe en el cuadro
    // (el ancho de ajuste w va en unidades sin escalar: se divide para que en pantalla siga midiendo lo mismo)
    if (gMods.tsize < 100) { double k = gMods.tsize / 100.0; xs *= k; ys *= k; if (w > 0) w /= k; }
    const std::string* al = logroMenuAlias(s0);
    if (!al) al = langDrawAlias(s0);
    if (!gMaxTextSwap.empty() && (s0 == "MAX" || s0 == "M\xC3\x81X")) al = &gMaxTextSwap;   // Masterquest con tope 99
    const std::string& s = al ? *al : s0;
    const RFont& f = gFonts[fontCur];
    std::vector<std::string> lines;
    splitLines(f, s, w, lines);
    double lh = sep > 0 ? sep : f.lineH;
    double totalH = lh * lines.size();
    double maxW = 0; for (auto& l : lines) maxW = std::max(maxW, textLineWidth(f, l, 0, l.size()));
    // Momodora (GR_Text_Draw): las mitades son division ENTERA; con 7,5 las letras caian en medio pixel y perdian una fila o columna
    auto mitad = [](double v) { return gMomoDraw ? std::trunc(v / 2) : v / 2; };
    double yoff = drawValign == 1 ? -mitad(totalH) : drawValign == 2 ? -totalH : 0;
    double ca = 1, sa = 0;   // angulo 0 (lo normal): cos/sin exactos sin libm
    if (ang != 0) { double a = ang * M_PI / 180.0; ca = std::cos(a); sa = std::sin(a); }
    // HUD encogido: el texto entero va hacia el ancla que corresponde al CENTRO del bloque (no a su origen): asi un texto
    // centrado sobre un cartel elige la misma esquina que el cartel y no se separan (24-11)
    {
        double cxl = drawHalign == 1 ? 0 : drawHalign == 2 ? -maxW / 2 : maxW / 2, cyl = yoff + totalH / 2;
        gfx::hudAnchor((float)(x + cxl * xs * ca + cyl * ys * sa), (float)(y - cxl * xs * sa + cyl * ys * ca));
    }
    struct HudLock { HudLock() { gfx::hudLock(true); } ~HudLock() { gfx::hudLock(false); } } hudLockGuard;
    auto lerpc = [](uint32_t p, uint32_t q, double t) {
        auto ch = [&](int sh) { return (uint32_t)std::lround(((p >> sh) & 255) * (1 - t) + ((q >> sh) & 255) * t) << sh; };
        return ch(0) | ch(8) | ch(16);
    };
    auto P = [&](double lx, double ly, float& X, float& Y) {
        double px = lx * xs, py = ly * ys;
        X = (float)(x + px * ca + py * sa); Y = (float)(y - px * sa + py * ca);
    };
    // poligono solido de 4 vertices en coordenadas locales del texto (un triangulo repite el ultimo vertice)
    auto solid = [&](double ax, double ay, double bx, double by, double cx_, double cy_, double dx, double dy, uint32_t col, double al) {
        float xy[8]; P(ax, ay, xy[0], xy[1]); P(bx, by, xy[2], xy[3]); P(cx_, cy_, xy[4], xy[5]); P(dx, dy, xy[6], xy[7]);
        float uv[8] = {0, 0, 0, 0, 0, 0, 0, 0}; uint32_t cc[4] = {col, col, col, col};
        gfx::quad(-1, xy, uv, cc, (float)al);
    };
    auto bar = [&](double ax, double ay, double bx, double by, double t, uint32_t col, double al) {   // segmento grueso
        double dx = bx - ax, dy = by - ay, len = std::sqrt(dx * dx + dy * dy); if (len <= 0) return;
        double nx = -dy / len * t * 0.5, ny = dx / len * t * 0.5;
        solid(ax + nx, ay + ny, bx + nx, by + ny, bx - nx, by - ny, ax - nx, ay - ny, col, al);
    };
    auto disc = [&](double cx_, double cy_, double r, uint32_t col, double al) {
        const int N = 16;
        for (int k = 0; k < N; k += 2) {
            double a0 = k * 2 * M_PI / N, a1 = (k + 1) * 2 * M_PI / N, a2 = (k + 2) * 2 * M_PI / N;
            solid(cx_, cy_, cx_ + r * std::cos(a0), cy_ + r * std::sin(a0), cx_ + r * std::cos(a1), cy_ + r * std::sin(a1),
                  cx_ + r * std::cos(a2), cy_ + r * std::sin(a2), col, al);
        }
    };
    auto ring = [&](double cx_, double cy_, double r, double t, uint32_t col, double al) {
        const int N = 20; double r0 = r - t * 0.5, r1 = r + t * 0.5;
        for (int k = 0; k < N; k++) {
            double a0 = k * 2 * M_PI / N, a1 = (k + 1) * 2 * M_PI / N;
            solid(cx_ + r0 * std::cos(a0), cy_ + r0 * std::sin(a0), cx_ + r1 * std::cos(a0), cy_ + r1 * std::sin(a0),
                  cx_ + r1 * std::cos(a1), cy_ + r1 * std::sin(a1), cx_ + r0 * std::cos(a1), cy_ + r0 * std::sin(a1), col, al);
        }
    };
    auto glyphQuad = [&](const RGlyph* g, double cx, double cy, const uint32_t cc[4], bool rot180) {
        const SFrame& fr = g->f;
        double lx0 = cx + (fr.tx - g->offset), ly0 = cy + fr.ty, lx1 = lx0 + fr.sw, ly1 = ly0 + fr.sh;
        float xy[8]; P(lx0, ly0, xy[0], xy[1]); P(lx1, ly0, xy[2], xy[3]); P(lx1, ly1, xy[4], xy[5]); P(lx0, ly1, xy[6], xy[7]);
        float u0 = (float)fr.sx, v0 = (float)fr.sy, u1 = (float)(fr.sx + fr.sw), v1 = (float)(fr.sy + fr.sh);
        float uv[8] = {u0, v0, u1, v0, u1, v1, u0, v1};
        if (rot180) { float r[8] = {u1, v1, u0, v1, u0, v0, u1, v0}; std::memcpy(uv, r, sizeof uv); }
        gfx::quad(fr.tex, xy, uv, cc, (float)alpha);
    };
    std::vector<uint32_t> cps;
    const bool unColor = c1 == c2 && c2 == c3 && c3 == c4;
    for (size_t li = 0; li < lines.size(); li++) {
        const std::string& l = lines[li];
        double lw = textLineWidth(f, l, 0, l.size());
        double cx = drawHalign == 1 ? -mitad(lw) : drawHalign == 2 ? -lw : 0;
        double cy = yoff + li * lh;
        decodeUtf8(l, cps);
        for (uint32_t cp : cps) {
            double adv = charAdvance(f, cp);
            // colores por posicion (degradado en la caja del texto)
            double tx0 = maxW > 0 ? (cx - (drawHalign == 1 ? -maxW / 2 : drawHalign == 2 ? -maxW : 0)) / maxW : 0;
            double tx1 = maxW > 0 ? tx0 + (adv - f.sep) / maxW : 0;
            double ty0 = totalH > 0 ? (cy - yoff) / totalH : 0, ty1 = totalH > 0 ? (cy - yoff + lh) / totalH : 1;
            uint32_t cc[4];
            if (unColor) { cc[0] = cc[1] = cc[2] = cc[3] = c1 & 0xFFFFFF; }   // mezclar un color consigo mismo da ese color (el error de v*(1-t)+v*t es << 0,5)
            else {
                uint32_t top0 = lerpc(c1, c2, tx0), top1 = lerpc(c1, c2, tx1), bot0 = lerpc(c4, c3, tx0), bot1 = lerpc(c4, c3, tx1);
                cc[0] = lerpc(top0, bot0, ty0); cc[1] = lerpc(top1, bot1, ty0); cc[2] = lerpc(top1, bot1, ty1); cc[3] = lerpc(top0, bot0, ty1);
            }
            double L = f.lineH;
            if (isIcon(cp)) {   // iconos de botones de la Vita, dibujados por el runner (sin arte del juego)
                double iw = adv - f.sep, mx = cx + iw / 2, my = cy + L * 0.5, r = L * 0.42;
                if (cp >= 0x1B) {   // cruceta con el brazo que hay que pulsar en blanco
                    double q = r * 0.95, t = r * 0.62, s = cp == 0x1B ? -1 : 1;
                    bar(mx - q, my, mx + q, my, t, 0x4A4A4A, alpha); bar(mx, my - q, mx, my + q, t, 0x4A4A4A, alpha); bar(mx + s * t * 0.5, my, mx + s * q, my, t, 0xFFFFFF, alpha);
                } else if (cp <= 0x14) {
                    disc(mx, my, r, 0x262626, alpha * 0.9);
                    double t = L * 0.085, k = r * 0.5;
                    if (cp == 0x11) { bar(mx - k, my - k, mx + k, my + k, t, 0xE8B27C, alpha); bar(mx - k, my + k, mx + k, my - k, t, 0xE8B27C, alpha); }
                    else if (cp == 0x12) ring(mx, my, r * 0.52, t, 0x6E6EFF, alpha);
                    else if (cp == 0x13) { double q = r * 0.48; bar(mx - q, my - q, mx + q, my - q, t, 0xD07EE6, alpha); bar(mx + q, my - q, mx + q, my + q, t, 0xD07EE6, alpha);
                                           bar(mx + q, my + q, mx - q, my + q, t, 0xD07EE6, alpha); bar(mx - q, my + q, mx - q, my - q, t, 0xD07EE6, alpha); }
                    else { double q = r * 0.58; double ax = mx, ay = my - q, bx = mx + q * 0.87, by = my + q * 0.5, dx = mx - q * 0.87, dy = my + q * 0.5;
                           bar(ax, ay, bx, by, t, 0x9EE04A, alpha); bar(bx, by, dx, dy, t, 0x9EE04A, alpha); bar(dx, dy, ax, ay, t, 0x9EE04A, alpha); }
                } else {   // pastilla con el nombre (L, R, L1, R1, START, SELECT)
                    double h = L * 0.7, y0 = my - h / 2, y1 = my + h / 2, x0 = cx + L * 0.06, x1 = cx + iw - L * 0.06, rr = h / 2;
                    solid(x0 + rr, y0, x1 - rr, y0, x1 - rr, y1, x0 + rr, y1, 0x3A3A3A, alpha * 0.92);
                    disc(x0 + rr, my, rr, 0x3A3A3A, alpha * 0.92); disc(x1 - rr, my, rr, 0x3A3A3A, alpha * 0.92);
                    double ts = iconPillTextScale(cp), tw = asciiWidth(f, iconText(cp)) * ts, tx = mx - tw / 2;
                    if (altOn()) {   // con otra letra, la textura de la original puede no estar cargada
                        double k = altScale(f) * ts, aw = 0; for (const char* t = iconText(cp); *t; t++) if (const AltGlyph* ag = altGlyph((unsigned char)*t)) aw += ag->adv * k;
                        double ax = mx - aw / 2; uint32_t wc[4] = {0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF};
                        for (const char* t = iconText(cp); *t; t++) if (const AltGlyph* ag = altGlyph((unsigned char)*t)) {
                            double lx0 = ax + ag->xoff * k, lx1 = lx0 + ag->w * k, ly0 = my - ag->h * k / 2, ly1 = ly0 + ag->h * k;
                            float xy[8]; P(lx0, ly0, xy[0], xy[1]); P(lx1, ly0, xy[2], xy[3]); P(lx1, ly1, xy[4], xy[5]); P(lx0, ly1, xy[6], xy[7]);
                            float uv[8] = {ag->u0, ag->v0, ag->u1, ag->v0, ag->u1, ag->v1, ag->u0, ag->v1};
                            gfx::quad(gAlt.tex, xy, uv, wc, (float)alpha); ax += ag->adv * k;
                        }
                    } else
                    for (const char* t = iconText(cp); *t; t++) {
                        const RGlyph* g = glyphFor(f, (unsigned char)*t);
                        if (!g || !g->valid) { tx += f.spaceW * ts; continue; }
                        const SFrame& fr = g->f;
                        double gx0 = tx + (fr.tx - g->offset) * ts, gy0 = my - L * ts * 0.5 + fr.ty * ts;
                        float xy[8]; P(gx0, gy0, xy[0], xy[1]); P(gx0 + fr.sw * ts, gy0, xy[2], xy[3]); P(gx0 + fr.sw * ts, gy0 + fr.sh * ts, xy[4], xy[5]); P(gx0, gy0 + fr.sh * ts, xy[6], xy[7]);
                        float uv[8] = {(float)fr.sx, (float)fr.sy, (float)(fr.sx + fr.sw), (float)fr.sy, (float)(fr.sx + fr.sw), (float)(fr.sy + fr.sh), (float)fr.sx, (float)(fr.sy + fr.sh)};
                        uint32_t wc[4] = {0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF};
                        gfx::quad(fr.tex, xy, uv, wc, (float)alpha);
                        tx += (g->w + f.sep) * ts;
                    }
                }
                cx += adv; continue;
            }
            if (altOn()) {   // fuente del sistema: la linea base cae donde la de la fuente del juego (~0,8 de la celda)
                const AltGlyph* ag = altGlyph(cp);
                if (ag && ag->w > 0) {
                    double k = altScale(f), base = cy + L * 0.80;
                    double lx0 = cx + ag->xoff * k, ly0 = base + ag->yoff * k, lx1 = lx0 + ag->w * k, ly1 = ly0 + ag->h * k;
                    float xy[8]; P(lx0, ly0, xy[0], xy[1]); P(lx1, ly0, xy[2], xy[3]); P(lx1, ly1, xy[4], xy[5]); P(lx0, ly1, xy[6], xy[7]);
                    float uv[8] = {ag->u0, ag->v0, ag->u1, ag->v0, ag->u1, ag->v1, ag->u0, ag->v1};
                    gfx::quad(gAlt.tex, xy, uv, cc, (float)alpha);
                }
                cx += adv; continue;
            }
            int mk = MK_NONE; uint32_t b = propia(f, cp) ? cp : baseChar(cp, mk);
            const RGlyph* g = glyphFor(f, b);
            if (!g || !g->valid) { cx += adv; continue; }
            glyphQuad(g, cx, cy, cc, mk == MK_INV);
            if (mk != MK_NONE && mk != MK_INV) {   // marca encima de la letra, del color de la parte de arriba del texto
                // los glifos de la fuente ocupan la celda entera: la altura de la marca va por proporciones de la celda
                // (mayusculas: arriba del todo; minusculas: altura de la x a ~1/4 de la celda)
                const SFrame& fr = g->f; (void)fr;
                bool upper = b >= 'A' && b <= 'Z';
                double gmx = cx + g->w * 0.5, mh = L * 0.15, top = upper ? cy - L * 0.01 : cy + L * 0.25;
                double t = std::max(1.2, L * 0.06), gap = L * 0.03;
                uint32_t col = cc[0];
                if (mk == MK_ACUTE) bar(gmx - L * 0.05, top - gap, gmx + L * 0.07, top - gap - mh, t, col, alpha);
                else if (mk == MK_GRAVE) bar(gmx + L * 0.05, top - gap, gmx - L * 0.07, top - gap - mh, t, col, alpha);
                else if (mk == MK_DIAER) { double d = t * 1.1; solid(gmx - L * 0.1, top - gap - d, gmx - L * 0.1 + d, top - gap - d, gmx - L * 0.1 + d, top - gap, gmx - L * 0.1, top - gap, col, alpha);
                                           solid(gmx + L * 0.1 - d, top - gap - d, gmx + L * 0.1, top - gap - d, gmx + L * 0.1, top - gap, gmx + L * 0.1 - d, top - gap, col, alpha); }
                else if (mk == MK_TILDE) { double w2 = std::max(g->w * 0.3, L * 0.1), yb = top - gap - mh * 0.3, yt = top - gap - mh;
                                           bar(gmx - w2, yb, gmx - w2 * 0.35, yt, t, col, alpha); bar(gmx - w2 * 0.35, yt, gmx + w2 * 0.35, yb, t, col, alpha);
                                           bar(gmx + w2 * 0.35, yb, gmx + w2, yt, t, col, alpha); }
            }
            cx += adv;
        }
    }
}

VS_FN(font_add_sprite) {
    int spr = a[0].ival(); RFont f; f.first = a[1].ival(); f.prop = a[2].truthy(); f.sep = a[3].num(); f.spr = spr;
    if (spr >= 0 && spr < (int)g.sprites.size()) {
        const RSprite& s = g.sprites[spr];
        f.lineH = s.h; f.spaceW = std::max(1.0, s.w / 3.0);
        for (auto& fr : s.frames) {
            RGlyph gl; gl.f = fr; gl.valid = fr.sw > 0 && fr.sh > 0;
            if (f.prop) { gl.w = gl.valid ? fr.sw : f.spaceW; gl.offset = fr.tx; }
            else { gl.w = s.w; gl.offset = 0; }
            f.glyphs.push_back(gl);
        }
    }
    gFonts.push_back(f);
    return Value((double)(1000 + gFonts.size() - 1));
}

// Momodora: fuentes del archivo de datos (FONT). Valdis solo usaba font_add_sprite (indices >= 1000).
static std::vector<int> gDataFont;   // indice de fuente de datos -> indice en gFonts
static void ensureDataFonts(Game& g) {
    if (!gDataFont.empty() || g.d.fonts.empty()) return;
    for (auto& df : g.d.fonts) {
        RFont f; f.prop = true; f.sep = 0;
        int lo = 0x7fffffff, hi = 0, maxh = 1;
        for (auto& gl : df.glyphs) { lo = std::min<int>(lo, gl.ch); hi = std::max<int>(hi, gl.ch); maxh = std::max<int>(maxh, gl.h); }
        if (df.glyphs.empty()) { lo = 32; hi = 32; }
        f.first = lo; f.glyphs.resize(hi - lo + 1); f.lineH = maxh;
        SFrame page = df.tpag >= 0 && df.tpag < (int)g.d.tpages.size() ? SFrame() : SFrame();
        const TPage* tp = df.tpag >= 0 && df.tpag < (int)g.d.tpages.size() ? &g.d.tpages[df.tpag] : nullptr;
        (void)page;
        for (auto& gl : df.glyphs) {
            RGlyph rg; rg.valid = tp && gl.w > 0 && gl.h > 0; rg.w = gl.shift; rg.offset = 0;
            if (tp) {
                rg.f.tex = tp->tex; rg.f.texW = g.d.textures[tp->tex].w; rg.f.texH = g.d.textures[tp->tex].h;
                rg.f.sx = tp->sx + gl.x; rg.f.sy = tp->sy + gl.y; rg.f.sw = gl.w; rg.f.sh = gl.h;
                rg.f.tx = gl.offset; rg.f.ty = 0; rg.f.bw = gl.w; rg.f.bh = gl.h;
            }
            f.glyphs[gl.ch - lo] = rg;
            if (gl.ch == ' ') f.spaceW = gl.shift;
        }
        gDataFont.push_back((int)gFonts.size());
        gFonts.push_back(f);
    }
}
// Momodora: font_add_sprite_ext(sprite, cadena_de_caracteres, proporcional, separacion): el fotograma k es el caracter k
VS_FN(font_add_sprite_ext) {
    int spr = a[0].ival(); std::string map = a[1].toString(); RFont f; f.prop = a[2].truthy(); f.sep = a[3].num(); f.spr = spr;
    std::vector<uint32_t> cps; decodeUtf8(map, cps);
    if (spr >= 0 && spr < (int)g.sprites.size() && !cps.empty()) {
        const RSprite& s = g.sprites[spr];
        uint32_t lo = 0xffffffffu, hi = 0; for (uint32_t c : cps) { lo = std::min(lo, c); hi = std::max(hi, c); }
        if (hi - lo > 4096) hi = lo + 4096;
        f.first = (int)lo; f.glyphs.resize(hi - lo + 1);
        f.lineH = s.h; f.spaceW = std::max(1.0, s.w / 3.0);
        for (size_t k = 0; k < cps.size() && k < s.frames.size(); k++) {
            if (cps[k] < lo || cps[k] > hi) continue;
            const SFrame& fr = s.frames[k];
            RGlyph gl; gl.f = fr; gl.valid = fr.sw > 0 && fr.sh > 0;
            if (f.prop) {
                gl.w = gl.valid ? fr.sw : f.spaceW; gl.offset = fr.tx;
                // el motor usa el ancho RECORTADO del fotograma: el espacio (fotograma vacio) mide 1 y no los 9 del sprite entero
                if (spr < (int)g.d.sprites.size() && k < g.d.sprites[spr].frames.size()) {
                    int tp = g.d.sprites[spr].frames[k];
                    if (tp >= 0 && tp < (int)g.d.tpages.size() && g.d.tpages[tp].tw > 0) gl.w = g.d.tpages[tp].tw;
                }
            } else { gl.w = s.w; gl.offset = 0; }
            f.glyphs[cps[k] - lo] = gl;
            if (cps[k] == ' ') f.spaceW = gl.w;
        }
    }
    gFonts.push_back(f);
    return Value((double)(1000 + gFonts.size() - 1));
}
VS_FN(draw_set_font) {
    int id = a[0].ival();
    if (id >= 1000) g.fontCur = id - 1000;
    else { ensureDataFonts(g); g.fontCur = id >= 0 && id < (int)gDataFont.size() ? gDataFont[id] : -1; }
    return Value();
}
// anchura y altura de un texto con la fuente actual (fn_momo.cpp)
double momoTextWidth(Game& g, const std::string& s) {
    if (g.fontCur < 0 || g.fontCur >= (int)gFonts.size()) return 0;
    const RFont& f = gFonts[g.fontCur]; std::vector<std::string> lines; splitLines(f, s, -1, lines);
    double m = 0; for (auto& l : lines) m = std::max(m, textLineWidth(f, l, 0, l.size())); return m;
}
double momoTextHeight(Game& g, const std::string& s, double sep, double w) {
    if (g.fontCur < 0 || g.fontCur >= (int)gFonts.size()) return 0;
    const RFont& f = gFonts[g.fontCur]; std::vector<std::string> lines; splitLines(f, s, w, lines);
    return (sep > 0 ? sep : f.lineH) * lines.size();
}
VS_FN(draw_set_halign) { g.drawHalign = a[0].ival(); return Value(); }

VS_FN(draw_text_color) {
    g.drawText(a[0].num(), a[1].num(), a[2].toString(), 1, 1, 0, bgr(a[3]), bgr(a[4]), bgr(a[5]), bgr(a[6]), a[7].num(), -1, -1);
    return Value();
}
VS_FN(draw_text_transformed_color) {
    g.drawText(a[0].num(), a[1].num(), a[2].toString(), a[3].num(), a[4].num(), a[5].num(), bgr(a[6]), bgr(a[7]), bgr(a[8]), bgr(a[9]), a[10].num(), -1, -1);
    return Value();
}
VS_FN(draw_text_ext_transformed_color) {
    g.drawText(a[0].num(), a[1].num(), a[2].toString(), a[5].num(), a[6].num(), a[7].num(), bgr(a[8]), bgr(a[9]), bgr(a[10]), bgr(a[11]), a[12].num(), a[3].num(), a[4].num());
    return Value();
}

// ------------------------------------------------------------------ sprites
VS_FN(draw_self) { if (c.self) g.drawInstanceDefault(c.self); return Value(); }
VS_FN(draw_sprite) {
    int spr = a[0].ival(); double sub = a[1].num(); if (sub < 0 && c.self) sub = c.self->image_index;
    g.drawSpriteFrame(spr, sub, a[2].num(), a[3].num(), 1, 1, 0, 0xFFFFFF, g.drawAlpha); return Value();
}
VS_FN(draw_sprite_ext) {
    int spr = a[0].ival(); double sub = a[1].num(); if (sub < 0 && c.self) sub = c.self->image_index;
    g.drawSpriteFrame(spr, sub, a[2].num(), a[3].num(), a[4].num(), a[5].num(), a[6].num(), bgr(a[7]), a[8].num()); return Value();
}
VS_FN(draw_sprite_part_ext) {
    int spr = a[0].ival(); if (spr < 0 || spr >= (int)g.sprites.size() || g.sprites[spr].frames.empty()) return Value();
    double sub = a[1].num(); if (sub < 0 && c.self) sub = c.self->image_index;
    auto& s = g.sprites[spr]; int nf = (int)s.frames.size(); int fi = ((int)std::floor(sub) % nf + nf) % nf;
    g.drawFramePart(s.frames[fi], a[2].num(), a[3].num(), a[4].num(), a[5].num(), a[6].num(), a[7].num(), a[8].num(), a[9].num(), bgr(a[10]), a[11].num());
    return Value();
}
VS_FN(sprite_get_texture) {
    int spr = a[0].ival(); if (spr < 0 || spr >= (int)g.sprites.size() || g.sprites[spr].frames.empty()) return Value(-1.0);
    int nf = (int)g.sprites[spr].frames.size(); int fi = ((a[1].ival() % nf) + nf) % nf;
    return Value((double)(spr * 1024 + fi)); // handle: sprite*1024+frame
}
VS_FN(background_get_texture) { return Value((double)(-(a[0].ival() + 1) * 1024)); } // handle negativo = background

// ------------------------------------------------------------------ backgrounds
static const SFrame* bgFrame(Game& g, int b) { if (b < 0 || b >= (int)g.backgrounds.size() || !g.backgrounds[b].valid) return nullptr; return &g.backgrounds[b].f; }

VS_FN(draw_background) {
    if (auto* f = bgFrame(g, a[0].ival())) { uint32_t cc[4] = {0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF}; frameQuad(*f, 0, 0, a[1].num(), a[2].num(), 1, 1, 0, cc, g.drawAlpha); }
    return Value();
}
VS_FN(draw_background_ext) {
    if (auto* f = bgFrame(g, a[0].ival())) { uint32_t col = bgr(a[6]); uint32_t cc[4] = {col, col, col, col}; frameQuad(*f, 0, 0, a[1].num(), a[2].num(), a[3].num(), a[4].num(), a[5].num(), cc, a[7].num()); }
    return Value();
}
VS_FN(draw_background_part) {
    if (auto* f = bgFrame(g, a[0].ival())) g.drawFramePart(*f, a[1].num(), a[2].num(), a[3].num(), a[4].num(), a[5].num(), a[6].num(), 1, 1, 0xFFFFFF, 1);
    return Value();
}
int gDrawDebug = 0;   // save/drawdebug: anota las primeras llamadas a draw_background_part_ext (diagnostico)
VS_FN(draw_background_part_ext) {
    if (gDrawDebug > 0) {
        gDrawDebug--;
        auto* f = bgFrame(g, a[0].ival());
        logf("[dibujo] sala %s bg %d pagina %d estado %d parte %.0f,%.0f %.0fx%.0f en %.0f,%.0f escala %.2f,%.2f alfa %.2f%s",
             g.d.rooms[g.room].name.c_str(), a[0].ival(), f ? f->tex : -9, f ? gfx::pageState(f->tex) : -9, a[1].num(), a[2].num(), a[3].num(), a[4].num(),
             a[5].num(), a[6].num(), a[7].num(), a[8].num(), a[10].num(), "\n");
    }
    if (auto* f = bgFrame(g, a[0].ival())) g.drawFramePart(*f, a[1].num(), a[2].num(), a[3].num(), a[4].num(), a[5].num(), a[6].num(), a[7].num(), a[8].num(), bgr(a[9]), a[10].num());
    return Value();
}

static void drawTiled(Game& g, const SFrame& f, int w, int h, double x, double y, double xs, double ys, bool ht, bool vt, uint32_t col, double alpha) {
    double tw = w * xs, th = h * ys;
    if (tw <= 0.5 || th <= 0.5) return;
    double vx = 0, vy = 0, vw = g.roomW, vh = g.roomH;
    if (g.viewsEnabled) { auto& v = g.views[g.viewCurrent]; vx = v.xview; vy = v.yview; vw = v.wview; vh = v.hview; }
    double sx = x, sy = y;
    if (ht) { sx = x - std::ceil((x - vx) / tw) * tw; }
    if (vt) { sy = y - std::ceil((y - vy) / th) * th; }
    uint32_t cc[4] = {col, col, col, col};
    for (double yy = sy; yy < vy + vh; yy += th) {
        for (double xx = sx; xx < vx + vw; xx += tw) {
            frameQuad(f, 0, 0, xx, yy, xs, ys, 0, cc, alpha);
            if (!ht) break;
        }
        if (!vt) break;
    }
}

VS_FN(draw_background_tiled_ext) {
    int b = a[0].ival(); auto* f = bgFrame(g, b); if (!f) return Value();
    drawTiled(g, *f, g.backgrounds[b].w, g.backgrounds[b].h, a[1].num(), a[2].num(), a[3].num(), a[4].num(), true, true, bgr(a[5]), a[6].num());
    return Value();
}

// Momodora: draw_background_tiled(fondo, x, y) con el alfa de dibujo actual
VS_FN(draw_background_tiled) {
    int b = a[0].ival(); auto* f = bgFrame(g, b); if (!f) return Value();
    drawTiled(g, *f, g.backgrounds[b].w, g.backgrounds[b].h, a[1].num(), a[2].num(), 1, 1, true, true, 0xFFFFFF, g.drawAlpha);
    return Value();
}

// ------------------------------------------------------------------ primitivas y formas
VS_FN(draw_primitive_begin_texture) { g.primKind = a[0].ival(); g.prim.clear(); g.primTex = a[1].ival(); return Value(); }
VS_FN(draw_vertex_texture_color) {
    g.prim.push_back(Game::PrimVert{(float)a[0].num(), (float)a[1].num(), (float)a[2].num(), (float)a[3].num(), bgr(a[4]), (float)a[5].num()});
    return Value();
}
VS_FN(draw_primitive_end) {
    // resolver textura: sprite*1024+frame o -(bg+1)*1024
    SFrame f; bool ok = false;
    int h = g.primTex;
    if (h >= 0) { int spr = h / 1024, fi = h % 1024; if (spr < (int)g.sprites.size() && fi < (int)g.sprites[spr].frames.size()) { f = g.sprites[spr].frames[fi]; ok = true; } }
    else if (h <= -1024) { int b = -h / 1024 - 1; if (auto* bf = bgFrame(g, b)) { f = *bf; ok = true; } }
    // reutilizados entre llamadas (el agua de sewer_11 hace ~50 primitivas por frame: 4 reservas de memoria cada una)
    static std::vector<float> xy, uv; static std::vector<uint32_t> col; static std::vector<float> al;
    xy.clear(); uv.clear(); col.clear(); al.clear();
    auto emit = [&](const Game::PrimVert& v) {
        xy.push_back(v.x); xy.push_back(v.y);
        // uv 0..1 sobre el bounding box del sprite -> pixeles del atlas
        double bw = ok ? (f.bw ? f.bw : f.sw) : 1, bh = ok ? (f.bh ? f.bh : f.sh) : 1;
        double px = v.u * bw - f.tx, py = v.v * bh - f.ty;
        px = std::max(0.0, std::min((double)f.sw, px)); py = std::max(0.0, std::min((double)f.sh, py));
        uv.push_back((float)(f.sx + px)); uv.push_back((float)(f.sy + py));
        col.push_back(v.col); al.push_back(v.a);
    };
    auto& P = g.prim;
    if (g.primKind == 5) { for (size_t i = 0; i + 2 < P.size(); i++) { if (i & 1) { emit(P[i + 1]); emit(P[i]); emit(P[i + 2]); } else { emit(P[i]); emit(P[i + 1]); emit(P[i + 2]); } } } // pr_trianglestrip
    else if (g.primKind == 6) { for (size_t i = 1; i + 1 < P.size(); i++) { emit(P[0]); emit(P[i]); emit(P[i + 1]); } } // pr_trianglefan
    else if (g.primKind == 4) { for (size_t i = 0; i + 2 < P.size(); i += 3) { emit(P[i]); emit(P[i + 1]); emit(P[i + 2]); } } // pr_trianglelist
    else g.warnOnce("primitiva no soportada " + std::to_string(g.primKind));
    if (!xy.empty()) gfx::hudAnchor(xy[0], xy[1]);
    if (!col.empty()) gfx::tris(ok ? f.tex : -1, (int)col.size(), xy.data(), uv.data(), col.data(), al.data());
    P.clear();
    return Value();
}

VS_FN(draw_rectangle_color) {
    float x1 = (float)a[0].num(), y1 = (float)a[1].num(), x2 = (float)a[2].num(), y2 = (float)a[3].num();
    uint32_t c1 = bgr(a[4]), c2 = bgr(a[5]), c3 = bgr(a[6]), c4 = bgr(a[7]);
    gfx::hudAnchor(x1, y1);
    if (a[8].truthy()) {
        float al = (float)g.drawAlpha;   // GMS: alfa de draw_set_alpha (Valdis no lo cambiaba: 1)
        gfx::line(x1, y1, x2, y1, c1, c2, al, 1); gfx::line(x2, y1, x2, y2, c2, c3, al, 1);
        gfx::line(x2, y2, x1, y2, c3, c4, al, 1); gfx::line(x1, y2, x1, y1, c4, c1, al, 1);
    } else {
        float xy[8] = {x1, y1, x2 + 1, y1, x2 + 1, y2 + 1, x1, y2 + 1};
        float uv[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        uint32_t cc[4] = {c1, c2, c3, c4};
        gfx::quad(-1, xy, uv, cc, (float)g.drawAlpha);
    }
    return Value();
}
VS_FN(draw_line_color) { gfx::hudAnchor((float)a[0].num(), (float)a[1].num()); gfx::line((float)a[0].num(), (float)a[1].num(), (float)a[2].num(), (float)a[3].num(), bgr(a[4]), bgr(a[5]), (float)g.drawAlpha, 1); return Value(); }

VS_FN(draw_set_blend_mode) { g.blendMode = a[0].ival(); gfx::setBlend(g.blendMode); return Value(); }
VS_FN(draw_set_blend_mode_ext) { gfx::setBlendExt(a[0].ival(), a[1].ival()); return Value(); }
VS_FN(draw_texture_flush) { gfx::flush(); return Value(); }
VS_FN(draw_enable_drawevent) { g.drawEventsEnabled = a[0].truthy(); return Value(); }
VS_FN(texture_set_interpolation) { g.texInterp = a[0].truthy(); gfx::setFilter(g.texInterp); return Value(); }
VS_FN(texture_set_repeat) { g.texRepeat = a[0].truthy(); return Value(); }
VS_FN(screen_save) { g.warnOnce("screen_save ignorado"); return Value(); }

// ------------------------------------------------------------------ escena
static const bool gAppSurf = false;   // el juego no lee application_surface: se dibuja directo a la pantalla (en la Vita, 960x544 y no 1920x1080)
bool gMomoDraw = true;   // Momodora: orden de dibujo de GMS 1.4 con application_surface (yyc.cpp lo activa)
int momoSurfHandle(int id); int momoSurfNew(int w, int h);   // fn_momo.cpp
// Perfilador de dibujo por partes (save/profdibujo en la Vita, VS_PROFDIBUJO en PC): informe cada 300 frames dibujados
bool gDrawProf = false;
static double gDP[12]; double gDPframe[12]; static long gDPn = 0, gDPtiles = 0, gDPinst = 0, gDPdef = 0; static uint64_t gDPv0 = 0, gDPd0 = 0;
static const char* kDP[12] = {"pre draw", "begin+fondos", "eventos draw", "dibujo por defecto", "tiles", "particulas", "end+fondos delante",
                              "superficie+post draw", "gui", "fin de frame (envio)", "orden de elementos", "otros"};
bool gpuDbgActive(); void gpuDbgMark(const char* what);   // runtime.cpp (save/gpudebug)
void Game::draw() {
    const bool gdb = gpuDbgActive();
    char gdbB[160];
    if (gdb) gpuDbgMark("inicio del dibujo (trabajo previo)");
    double dpT = gDrawProf ? profNow() : 0;
    if (gDrawProf) for (double& v : gDPframe) v = 0;   // fases de este frame (diagnostico de frames lentos)
    auto DP = [&](int k) { if (gDrawProf) { double t = profNow(); gDP[k] += t - dpT; gDPframe[k] += t - dpT; dpT = t; } };
    if (gPreDrawHook) gPreDrawHook(*this);
    gfx::beginFrame();
    if (gdb) gpuDbgMark("beginFrame");
    gfx::setBlend(0); blendMode = 0;
    auto fireAll = [&](uint32_t sub) {   // evento de dibujo especial en todas las instancias visibles, por profundidad
        static std::vector<Instance*> v; v.clear();
        // que objetos tienen el evento (la tabla de eventos no cambia tras cargar): una consulta por objeto y no por instancia
        // en cada frame. Con ~1000 particulas en pantalla (muerte de Moka) eran 7000 busquedas por frame
        struct Tab { std::vector<uint8_t> tiene; bool alguno = false; };
        static std::unordered_map<uint32_t, Tab> tabs;
        Tab& t = tabs[sub];
        if (t.tiene.size() != evList.size()) {
            t.tiene.assign(evList.size(), 0); t.alguno = false;
            for (size_t o = 0; o < evList.size(); o++) if (findEvent((int)o, EV_DRAW, sub).code >= 0) { t.tiene[o] = 1; t.alguno = true; }
        }
        if (!t.alguno) return;
        const uint8_t* tiene = t.tiene.data(); const size_t no = t.tiene.size();
        for (auto& p : insts) if ((size_t)p->obj < no && tiene[p->obj] && p->alive && p->active && p->visible) v.push_back(p.get());
        std::stable_sort(v.begin(), v.end(), [](Instance* a, Instance* b) { return a->depth > b->depth; });
        for (Instance* i : v) if (i->alive) fireEvent(i, EV_DRAW, sub);
    };
    if (gMomoDraw) {
        gfx::setCamera(0, 0, gWinW, gWinH, 0, 0, gWinW, gWinH, 0);
        fireAll(76);   // Pre Draw (pantalla)
        if (gAppSurf && (appSurface < 0 || !momoSurfHandle(appSurface))) {
            if (appW <= 0) { appW = gWinW; appH = gWinH; }
            appSurface = momoSurfNew(appW, appH);
        }
        if (gAppSurf && appSurface >= 0) gfx::surfaceSetTarget(momoSurfHandle(appSurface));
        if (gdb) gpuDbgMark("superficie de la aplicacion");
    }
    DP(0);
    struct Item { double depth; int kind; void* p; uint64_t order; };
    static std::vector<Item> items;   // reutilizado entre frames (~450 elementos en sewer_11)
    items.clear();
    for (auto& p : insts) if (p->alive && p->active && p->visible) items.push_back({p->depth, 0, p.get(), p->createSerial});
    // tiles agrupados por profundidad. El agrupado se reutiliza entre frames: solo se rehace si cambia la firma
    // (cuantos hay, profundidades y visibilidad). Antes se reconstruia un std::map con ~1500 tiles en cada frame.
    {
        uint64_t sig = tiles.size() * 0x9E3779B97F4A7C15ull ^ (uint64_t)(uintptr_t)tiles.data();
        for (auto& t : tiles) sig = (sig ^ ((uint64_t)(uint32_t)t.depth << 1 | (t.visible ? 1 : 0))) * 0x100000001B3ull;
        if (sig != tileSig) {
            tileSig = sig;
            std::map<int, std::vector<int>, std::greater<int>> byDepth;
            for (size_t k = 0; k < tiles.size(); k++) if (tiles[k].visible) byDepth[tiles[k].depth].push_back((int)k);
            tileGroups.assign(byDepth.begin(), byDepth.end());
        }
    }
    for (auto& g : tileGroups) items.push_back({(double)g.first, 1, &g.second, 0});
    for (size_t k = 0; k < partSystems.size(); k++) { double dep; if (particleAutoDraw(k, dep)) items.push_back({dep, 2, (void*)(uintptr_t)k, 0}); }
    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.depth > b.depth; });
    DP(10);

    auto drawBgs = [&](bool fore) {
        for (auto& b : bgs) {
            if (!b.visible || b.foreground != fore || b.index < 0 || b.index >= (int)backgrounds.size()) continue;
            const RBackground& rb = backgrounds[b.index];
            if (b.stretch) { uint32_t cc[4] = {b.blend, b.blend, b.blend, b.blend}; frameQuad(rb.f, 0, 0, 0, 0, rb.w ? (double)roomW / rb.w : 1, rb.h ? (double)roomH / rb.h : 1, 0, cc, b.alpha); }
            else drawTiled(*this, rb.f, rb.w, rb.h, b.x, b.y, b.xscale, b.yscale, b.htiled, b.vtiled, b.blend, b.alpha);
        }
    };
    bool cull = false; double cl = 0, ct = 0, cr = 0, cb = 0;   // rectangulo visible de la vista actual
    auto drawScene = [&]() {
        // Sin "Draw background colour", GMS 1.4 borra igualmente con el color de ventana (negro) si la sala tiene
        // "Clear Display Buffer" (flag 2). Sin esto, las salas sin fondo (rmForest12B) dejaban estela de los frames anteriores.
        if (drawBgColor) gfx::clear(bgColor); else if (clearWindow) gfx::clear(0);
        if (gMomoDraw) fireAll(72);   // Draw Begin
        if (gdb) gpuDbgMark("clear y Draw Begin");
        drawBgs(false);
        if (gdb) gpuDbgMark("fondos");
        DP(1);
        for (auto& it : items) {
            if (it.kind == 0) {
                Instance* i = (Instance*)it.p;
                if (!i->alive || !i->active || !i->visible) continue;
                if (drawEventsEnabled && adornoFuera(*this, i)) continue;
                if (drawEventsEnabled && findEvent(i->obj, EV_DRAW, 0).code >= 0) { fireEvent(i, EV_DRAW, 0); DP(2); gDPinst++; }
                else { drawInstanceDefault(i); DP(3); gDPdef++;
                    if (gdb) { std::snprintf(gdbB, sizeof gdbB, "defecto %s spr %d img %g x %g y %g", d.objects[i->obj].name.c_str(), i->sprite, (double)i->image_index, (double)i->x, (double)i->y); gpuDbgMark(gdbB); } }
            } else if (it.kind == 1) {
                for (int k : *(std::vector<int>*)it.p) {
                    Tile* t = &tiles[k];
                    if (t->bg < 0 || t->bg >= (int)backgrounds.size()) continue;
                    // fuera de la vista: no se dibuja (no tiene efectos secundarios)
                    if (cull) {
                        double x0 = t->x, x1 = t->x + t->w * t->xscale, y0 = t->y, y1 = t->y + t->h * t->yscale;
                        if (x0 > x1) std::swap(x0, x1);
                        if (y0 > y1) std::swap(y0, y1);
                        if (x1 < cl || x0 > cr || y1 < ct || y0 > cb) continue;
                    }
                    drawFramePart(backgrounds[t->bg].f, t->sx, t->sy, t->w, t->h, t->x, t->y, t->xscale, t->yscale, t->blend, t->alpha);
                    gDPtiles++;
                }
                if (gdb) { std::snprintf(gdbB, sizeof gdbB, "tiles profundidad %g (%d)", it.depth, (int)((std::vector<int>*)it.p)->size()); gpuDbgMark(gdbB); }
                DP(4);
            } else {
                drawParticleSystem((size_t)(uintptr_t)it.p);
                if (gdb) gpuDbgMark("particulas");
                DP(5);
            }
        }
        drawBgs(true);
        if (gMomoDraw) fireAll(73);   // Draw End
        DP(6);
        if (gViewDrawHook && viewCurrent == 0) gViewDrawHook(*this);   // capa del runner dentro de la vista del juego
    };

    if (viewsEnabled) {
        for (int v = 0; v < 8; v++) {
            auto& vw = views[v];
            if (!vw.visible) continue;
            viewCurrent = v;
            gfx::setCamera(vw.xview, vw.yview, vw.wview, vw.hview, vw.xport, vw.yport, vw.wport, vw.hport, vw.angle);
            cull = vw.angle == 0; cl = vw.xview - 2; ct = vw.yview - 2; cr = vw.xview + vw.wview + 2; cb = vw.yview + vw.hview + 2;
            drawScene();
            cull = false;
        }
        viewCurrent = 0;
    } else {
        if (gMomoDraw && gAppSurf) gfx::setCamera(0, 0, roomW, roomH, 0, 0, appW, appH, 0);
        else gfx::setCamera(0, 0, roomW, roomH, 0, 0, gWinW, gWinH, 0);
        drawScene();
    }
    if (gMomoDraw) {
        while (gfx::surfaceTarget()) gfx::surfaceResetTarget();
        gfx::setCamera(0, 0, gWinW, gWinH, 0, 0, gWinW, gWinH, 0);
        if (gAppSurf && appSurfaceDraw && appSurface >= 0) {   // GMS: la superficie de la aplicacion estirada a la ventana
            float xy[8] = {0, 0, (float)gWinW, 0, (float)gWinW, (float)gWinH, 0, (float)gWinH};
            float uv[8] = {0, 0, (float)appW, 0, (float)appW, (float)appH, 0, (float)appH};
            uint32_t cc[4] = {0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF};
            gfx::setBlend(0); gfx::quad(momoSurfHandle(appSurface), xy, uv, cc, 1);
        }
        fireAll(77);   // Post Draw (pantalla)
        DP(7);
        { extern int gGuiW, gGuiH; gfx::setCamera(0, 0, gGuiW > 0 ? gGuiW : gWinW, gGuiH > 0 ? gGuiH : gWinH, 0, 0, gWinW, gWinH, 0); }
        fireAll(74); fireAll(64); fireAll(75);   // Draw GUI Begin / Draw GUI / Draw GUI End
        DP(8);
    }
    if (gOverlayHook) gOverlayHook(*this);
    DP(11);
    gfx::endFrame();
    DP(9);
    if (gDrawProf && ++gDPn % 300 == 0) {
        std::string o; char b[64]; double tot = 0; for (double v : gDP) tot += v;
        for (int k = 0; k < 12; k++) { std::snprintf(b, sizeof b, "%s %.2f | ", kDP[k], gDP[k] / 300 / 1000); o += b; }
        logf("[profdibujo] %s: total %.2f ms/frame | %s tiles %ld, eventos draw %ld, por defecto %ld, lotes %.0f, vertices %.0f por frame\n", d.rooms[room].name.c_str(), tot / 300 / 1000, o.c_str(),
             gDPtiles / 300, gDPinst / 300, gDPdef / 300, (double)(gfx::gDrawsTotal - gDPd0) / 300, (double)(gfx::gVertsTotal - gDPv0) / 300);
        for (double& v : gDP) v = 0; gDPtiles = gDPinst = gDPdef = 0; gDPv0 = gfx::gVertsTotal; gDPd0 = gfx::gDrawsTotal;
    }
    if (gMomoDraw) yycPerfFrame(frame);
}

// ---- capa propia del runner por encima del juego (menu de trucos): coordenadas de ventana, fuente del juego
void (*gOverlayHook)(Game&) = nullptr;
void (*gPreDrawHook)(Game&) = nullptr;
void (*gViewDrawHook)(Game&) = nullptr;
void overlayBegin(Game& g) { (void)g; gfx::setCamera(0, 0, gWinW, gWinH, 0, 0, gWinW, gWinH, 0); gfx::setBlend(0); }
void overlaySize(int& w, int& h) { w = gWinW; h = gWinH; }
void overlayRect(float x1, float y1, float x2, float y2, uint32_t bgr, float alpha) {
    float xy[8] = {x1, y1, x2, y1, x2, y2, x1, y2}; float uv[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    uint32_t cc[4] = {bgr, bgr, bgr, bgr};
    gfx::quad(-1, xy, uv, cc, alpha);
}
int gTextoFuente = -1; double gTextoMult = 1.3;   // pruebas de tamano/fuente del texto del runner
void overlayText(Game& g, double x, double y, const std::string& s, double scale, uint32_t bgr, double alpha) {
    if (gFonts.empty()) return;
    // Momodora: su fuente es de ~12 px de alto (la de Valdis, ~40): los menus del runner (trucos, MODS, rendimiento) se disenaron
    // con la de Valdis y salian de 3-5 px, ilegibles. Se escala para que la altura de letra sea la prevista (45 px a escala 1).
    int fo = (gTextoFuente >= 0 && gTextoFuente < (int)gFonts.size()) ? gTextoFuente : 0;   // save/textofuente_XX: "indice multiplicador"
    if (gMomoDraw && gFonts[fo].lineH > 0 && gFonts[fo].lineH < 30) scale *= 45.0 / gFonts[fo].lineH;
    scale *= gTextoMult;
    int f = g.fontCur, ha = g.drawHalign, va = g.drawValign;
    g.fontCur = fo; g.drawHalign = 0; g.drawValign = 0;
    int letra = gMods.font; if (!letra || letra >= letraTotal()) gMods.font = 1;   // los menus del port, siempre con la fuente del sistema: se lee mejor
    g.drawText(x, y, s, scale, scale, 0, bgr, bgr, bgr, bgr, alpha, -1, -1);
    gMods.font = letra;
    g.fontCur = f; g.drawHalign = ha; g.drawValign = va;
}

} // namespace vs
