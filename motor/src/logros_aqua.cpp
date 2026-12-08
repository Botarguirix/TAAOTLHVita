// Logros de Aquatic: aviso al conseguir uno y pantalla (fila [Logros] del menu principal y de la pausa, en trucos_aqua.cpp). El juego los da con steam_set_achievement (logros.cpp).
// Iconos y textos son del juego y no van en el repositorio: tools/logros_iconos.py los baja a una carpeta "logros", que va junto a "lang"
// (ID.png, ID_gris.png, nombres_en.txt y, si se quiere, nombres_es.txt). Sin ella se ve el identificador y un cuadro.
#include "runtime.h"
#include "gfx.h"
#include "debugtour.h"
#include <cstdio>
#include <cstdlib>
#include <map>

namespace vs {
extern std::vector<std::string> gLangDirs;
bool logroTiene(const std::string& id); int logroStat(const std::string& k); bool logroAvisoSaca(std::string& id);   // logros.cpp
void overlayRect(float x1, float y1, float x2, float y2, uint32_t bgr, float alpha);

namespace {
struct L { const char* id; bool oculto; };
const L kL[] = {   // jefes en el orden del juego y luego el resto
    {"ACH_WORM", true}, {"ACH_SEAHORSES", true}, {"ACH_OCTOPUS", true}, {"ACH_ZOMBIE", true}, {"ACH_ANGLER", true}, {"ACH_HAMMERHEADS", true}, {"ACH_LOBSTER", true},
    {"ACH_GROSS", true}, {"ACH_BLOODRAY", true}, {"ACH_FLOWER", true}, {"ACH_IRONJELLY", true}, {"ACH_EXTINCTION", true}, {"ACH_FISH_KILLER", false}, {"ACH_AUDIOLOGS", false},
    {"ACH_ALL_UPGRADES", false}, {"ACH_SADIST", false}, {"ACH_WIN", false}, {"ACH_HARDCORE_UNLOCK", false}, {"ACH_HARDCORE_WIN", false}, {"ACH_BOSSRUSH", false}, {"ACH_POSSIMPIBLE", false},
};
const int kN = (int)(sizeof kL / sizeof *kL), kCols = 7;
int gSel = 0; bool gVer = false;
std::string gAvisoId; int gAvisoT = 0;

std::string ruta(const std::string& f) {   // la primera carpeta que lo tenga
    for (auto& d : gLangDirs) { std::string p = d.substr(0, d.size() - 4) + "logros/" + f; if (FILE* h = std::fopen(p.c_str(), "rb")) { std::fclose(h); return p; } }
    return "";
}
typedef std::map<std::string, std::pair<std::string, std::string>> Textos;
Textos lee(const char* f) {
    Textos m; std::string p = ruta(f); FILE* h = p.empty() ? nullptr : std::fopen(p.c_str(), "rb"); if (!h) return m;
    char b[512];
    while (std::fgets(b, sizeof b, h)) {
        std::string l = b; while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
        size_t x = l.find('\t'), y = x == std::string::npos ? x : l.find('\t', x + 1);
        if (y != std::string::npos) m[l.substr(0, x)] = {l.substr(x + 1, y - x - 1), l.substr(y + 1)};
    }
    std::fclose(h); return m;
}
std::pair<std::string, std::string> texto(const std::string& id) {
    static const Textos en = lee("nombres_en.txt"), es = lee("nombres_es.txt");
    if (gMods.lang == 1) { auto i = es.find(id); if (i != es.end()) return i->second; }
    auto i = en.find(id); return i != en.end() ? i->second : std::make_pair(id, std::string());
}
void icono(const std::string& id, bool on, float x, float y, float s, float a) {
    static std::map<std::string, int> c; std::string k = on ? id : id + "_gris"; auto it = c.find(k); int w = 0, h = 0;
    if (it == c.end()) { std::string p = ruta(k + ".png"); it = c.insert({k, p.empty() ? -1 : gfx::loadDynamic(p, w, h)}).first; }
    if (it->second == -1 || !gfx::texSize(it->second, w, h)) { overlayRect(x, y, x + s, y + s, on ? 0x20B8F0 : 0x505050, a); return; }
    const float xy[8] = {x, y, x + s, y, x + s, y + s, x, y + s}, uv[8] = {0, 0, (float)w, 0, (float)w, (float)h, 0, (float)h}; const uint32_t cc[4] = {0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF};
    gfx::quad(it->second, xy, uv, cc, a);
}
} // namespace

static void llama(Game& g, const char* f, std::vector<Value> a) { auto& r = builtinRegistry(); auto it = r.find(f); if (it != r.end()) { Ctx c; it->second(g, c, a.data(), (int)a.size()); } }
static void suena(Game& g, int s) { llama(g, "audio_play_sound", {Value((double)s), Value(1.0), Value(0.0)}); }   // 206 aceptar, 207 mover: los de los menus del juego
static void letras(Game& g, double x, double y, const std::string& s, double k, uint32_t col, double a, int centro = 0) {   // con la fuente de los menus del juego
    int f = g.fontCur, ha = g.drawHalign, va = g.drawValign; llama(g, "draw_set_font", {Value(8.0)}); g.drawHalign = centro; g.drawValign = 1;
    g.drawText(x, y, s, k, k, 0, col, col, col, col, a, -1, -1); g.fontCur = f; g.drawHalign = ha; g.drawValign = va;
}
static const char* tr(Game& g, const char* es, const char* en, const char* de) {
    if (gMods.lang == 1) return es;
    static int v = -2; if (v == -2) { v = -1; for (size_t k = 0; k < g.d.varNames.size(); k++) if (g.d.varNames[k] == "language") v = (int)k; }
    if (v >= 0) { Ctx c{nullptr, nullptr}; Value x; g.vmRead(c, -5, v, false, 0, 0, x); if (x.toString() == "german") return de; }
    return en;
}
std::string logrosFila(Game& g) { return tr(g, "[Logros]", "[Achievements]", "[Erfolge]"); }
void logrosAbre(Game& g) { gSel = 0; gVer = false; suena(g, 206); }
static std::string cuenta() { int n = 0; for (auto& l : kL) n += logroTiene(l.id); return std::to_string(n) + " / " + std::to_string(kN); }
// bits nuevos: cruceta 1 2 4 8, X 16, O 32. false: cerrar
bool logrosMando(Game& g, uint32_t pr) {
    if (pr & 32) { suena(g, 206); return false; }
    const int s0 = gSel; if (pr & 16) suena(g, 206);
    if ((pr & 1) && gSel >= kCols) gSel -= kCols;
    if ((pr & 2) && gSel + kCols < kN) gSel += kCols;
    if ((pr & 4) && gSel > 0) gSel--;
    if ((pr & 8) && gSel + 1 < kN) gSel++;
    if (pr & 16) gVer = !gVer;
    if (gSel != s0) suena(g, 207);
    return true;
}
void logrosDibuja(Game& g) {   // en 960x544
    const uint32_t ama = 0x00FFFF, bla = 0xFFFFFF, gri = 0x808080;
    overlayRect(0, 0, 960, 544, 0, 0.96f);
    letras(g, 480, 36, tr(g, "-LOGROS-", "-ACHIEVEMENTS-", "-ERFOLGE-"), 2, bla, 1, 1); letras(g, 862, 36, cuenta(), 1.5, gri, 1, 2);
    for (int k = 0; k < kN; k++) {
        const bool on = logroTiene(kL[k].id); const float x = 60 + (k % kCols) * 126.f, y = 78 + (k / kCols) * 98.f;
        if (k == gSel) overlayRect(x - 4, y - 4, x + 84, y + 84, ama, 1);
        overlayRect(x, y, x + 80, y + 80, 0x282828, 1);
        if (kL[k].oculto && !on && !gVer) letras(g, x + 40, y + 40, "?", 2, gri, 1, 1); else icono(kL[k].id, on, x, y, 80, 1);
    }
    const L& l = kL[gSel]; const bool on = logroTiene(l.id), tapa = l.oculto && !on && !gVer; auto t = texto(l.id);
    letras(g, 480, 402, tapa ? tr(g, "Logro oculto", "Hidden achievement", "Geheimer Erfolg") : t.first, 2, on ? ama : bla, 1, 1);
    std::string d = tapa ? tr(g, "Se descubre al conseguirlo", "Unlock it to reveal it", "Wird beim Freischalten sichtbar") : t.second.c_str();
    if (!on && !tapa && std::string(l.id) == "ACH_FISH_KILLER") d += "  (" + std::to_string(std::min(100, logroStat("STAT_FISH"))) + " / 100)";
    letras(g, 480, 442, d, 1.5, 0xC8C8C8, 1, 1);
    letras(g, 480, 474, on ? tr(g, "Conseguido", "Unlocked", "Freigeschaltet") : tr(g, "Pendiente", "Locked", "Gesperrt"), 1.5, on ? 0x80E890 : gri, 1, 1);
    letras(g, 480, 516, std::string("\x11 ") + (gVer ? tr(g, "Tapar los ocultos", "Cover hidden", "Geheime verbergen") : tr(g, "Ver los ocultos", "Show hidden", "Geheime zeigen")) + "     \x12 " + tr(g, "Volver", "Back", "Zur\xC3\xBC" "ck"), 1.5, bla, 1, 1);
}
// Aviso arriba, 4 segundos; varios seguidos hacen cola. logrosAvisoHay: si hay que dibujarlo en este frame
bool logrosAvisoHay() {
    static bool prueba = false; if (!prueba) { prueba = true; if (const char* e = std::getenv("VS_LOGROTEST")) { gAvisoId = e; gAvisoT = 240; } }   // pruebas en PC: ensena ese aviso, sin desbloquear nada
    if (gAvisoT > 0) return true;
    if (!logroAvisoSaca(gAvisoId)) return false;
    gAvisoT = 240; return true;
}
void logrosAvisoDibuja(Game& g) {
    const float a = gAvisoT > 220 ? (241 - gAvisoT) / 20.f : gAvisoT < 20 ? gAvisoT / 20.f : 1.f; gAvisoT--;
    overlayRect(230, 8, 730, 88, 0, 0.9f * a);
    icono(gAvisoId, true, 238, 16, 64, a);
    letras(g, 318, 34, tr(g, "Logro conseguido", "Achievement unlocked", "Erfolg freigeschaltet"), 1.25, 0x00FFFF, a); letras(g, 318, 62, texto(gAvisoId).first, 1.5, 0xFFFFFF, a);
}
} // namespace vs
