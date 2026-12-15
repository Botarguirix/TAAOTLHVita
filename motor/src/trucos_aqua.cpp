// Menu TRUCOS de Aquatic (SELECT + L + R; F2 en PC): modo dios, armas, ir a un jefe o a una sala. Tambien la prueba save/jefes.txt:
// "SEGUNDOS [JEFE ...|salas]" recorre los jefes (o todas las salas) con modo dios, armas y un piloto que apunta y dispara, para medir combates de verdad.
#include "runtime.h"
#include "gfx.h"
#include "debugtour.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace vs {
extern void (*gOverlayHook)(Game&); extern bool (*gChoqueVeto)(Game&, int, int);
extern uint64_t gGeomEpoch; void geomTouchObj(int obj);
void modsGuardar(); void langApply(Game& g, int lang);
int letraTotal(); std::string letraNombre(int i);   // fn_draw.cpp
bool logrosMando(Game& g, uint32_t pr); void logrosAbre(Game& g); std::string logrosFila(Game& g); void logrosDibuja(Game& g); bool logrosAvisoHay(); void logrosAvisoDibuja(Game& g);   // logros_aqua.cpp
void overlayBegin(Game& g); void overlaySize(int& w, int& h);
void overlayRect(float x1, float y1, float x2, float y2, uint32_t bgr, float alpha);
void overlayText(Game& g, double x, double y, const std::string& s, double scale, uint32_t bgr, double alpha);

namespace {
struct Jefe { const char* id; const char* nombre; const char* sala; int x, y; const char* muerto; };   // x, y: donde empieza el combate (0: sin punto fijo)
const Jefe kJefes[] = {   // en el orden del juego
    {"worm", "The Worm", "room_worm", 2366, 1230, "worm_dead"},
    {"seahorses", "The Fathers", "room_seahorses", 1728, 496, "twin_seahorse_dead"},
    {"octopus", "The Tranquil", "room_octopus_garden", 896, 640, "octopus_1_dead"},
    {"zombie", "The Forgotten One", "room_zombie", 1680, 1408, "zombie_dead"},
    {"anglerfish", "The False Light", "room_anglerfish", 1360, 1032, "angler_dead"},
    {"hammerheads", "The Chain Gang", "room_hammerheads", 1434, 1400, "hammerheads_dead"},
    {"lobster", "The Defiler", "room_lobster", 1856, 800, "lobster_dead"},
    {"gross", "The Parasite", "room_gross", 1504, 896, "gross_dead"},
    {"bloodray", "The Experiment", "room_bloodray", 704, 896, "bloodray_dead"},
    {"pauls", "The Heart of the City", "room_pauls", 1564, 398, "flowerboss_dead"},
    {"ironjelly", "The Guardian (1)", "room_ironjelly", 700, 1080, "ironjelly_dead"},
    {"ironjelly2", "The Guardian (2)", "room_ironjelly2", 2048, 992, "ironjelly_2_dead"},
    {"osiris", "Osiris (escena final)", "room_osiris", 2208, 1088, nullptr},
};
const int kNJ = (int)(sizeof kJefes / sizeof *kJefes);
std::string gDir; bool gDios = false, gArmas = false, gAbierto = false, gSuelta = false, gVeLogros = false; int gSel = 0, gJ = 0, gS = 0, gRep = 0; uint32_t gAntes = 0;
std::vector<int> gSalas; int gDestino = -1, gDx = 0, gDy = 0, gLlegada = 0; std::string gAviso; int gAvisoT = 0;
int gTurno = -1, gDura = 0, gDesde = 0; std::vector<int> gCola; size_t gMaxPart = 0;
enum { T_DIOS, T_ARMAS, T_JEFE, T_SALA, T_LETRA, T_CERRAR, T_N };
#ifdef VS_PUBLICO
constexpr bool kTrucos = false;   // version publicada: menu MODS con la letra del juego y nada mas (sin modo dios, armas, saltos ni pruebas por archivo)
#else
constexpr bool kTrucos = true;
#endif
bool activo(int k) { return kTrucos || k == T_LETRA || k == T_CERRAR; }

int var(Game& g, const char* n) { for (size_t k = 0; k < g.d.varNames.size(); k++) if (g.d.varNames[k] == n) return (int)k; return -1; }
int obj(Game& g, const char* n) { auto it = g.d.objByName.find(n); return it == g.d.objByName.end() ? -1 : it->second; }
void pon(Game& g, Instance* i, const char* n, const Value& v, int col = -1) { int k = var(g, n); if (k < 0 || !i) return; Ctx c{i, i}; g.vmWrite(c, -1, k, col >= 0, 0, std::max(0, col), v); }
double lee(Game& g, Instance* i, const char* n) { int k = var(g, n); if (k < 0 || !i) return 0; Ctx c{i, i}; Value v; g.vmRead(c, -1, k, false, 0, 0, v); return v.num(); }
Instance* sub(Game& g) { static int o = -2; if (o == -2) o = obj(g, "obj_player"); return o >= 0 ? g.firstOf(o) : nullptr; }
void di(const std::string& s) { gAviso = s; gAvisoT = 180; logf("[trucos] %s\n", s.c_str()); }
void guarda() { if (FILE* f = std::fopen((gDir + "/trucos.ini").c_str(), "w")) { std::fprintf(f, "dios=%d armas=%d\n", (int)gDios, (int)gArmas); std::fclose(f); } }

void armas(Game& g, Instance* p) {   // lo mismo que el Create del submarino en el Boss Rush del juego
    for (const char* n : {"lamp", "harpoon_lower", "harpoon_upper", "torpedo", "shield", "thruster", "engine", "saw"}) pon(g, p, n, Value(1.0));
    const char* w[] = {"none", "harpoon", "saw", "torpedo"}; const char* t[] = {"0) ", "1) ", "2) ", "3) "};
    for (int k = 0; k < 4; k++) { pon(g, p, "unlocked_weapon", Value::str(w[k]), k); pon(g, p, "unlocked_weapon_number", Value::str(t[k]), k); }
    pon(g, p, "weapon_max", Value(3.0));
}
void ir(Game& g, int sala, int x, int y) { if (Instance* p = sub(g)) pon(g, p, "boss_zoom_target", Value(1.0)); gDestino = sala; gDx = x; gDy = y; gLlegada = 0; g.pendingRoom = sala; }
void irJefe(Game& g, int j) {
    const Jefe& b = kJefes[j]; auto it = g.d.roomByName.find(b.sala); if (it == g.d.roomByName.end()) return;
    int o = obj(g, "obj_progress_controller"); if (b.muerto && o >= 0) if (Instance* p = g.firstOf(o)) pon(g, p, b.muerto, Value(0.0));   // otra vez vivo, solo en memoria
    ir(g, it->second, b.x, b.y); di(std::string("Jefe: ") + b.nombre);
}
bool libre(Game& g, Instance* p, double x, double y) {
    static int bl = -2; if (bl == -2) bl = obj(g, "obj_blocker");
    float ox = p->x, oy = p->y; p->x = (float)x; p->y = (float)y; bool hit = false; Ctx c{p, p};
    if (bl >= 0) g.eachTarget(bl, c, [&](Instance* s) { if (s != p && s->alive && g.instancesCollide(p, s)) { hit = true; return true; } return false; });
    p->x = ox; p->y = oy; return !hit;
}
void coloca(Game& g, Instance* p) {
    double x = gDx, y = gDy; bool ok = x > 0;
    if (!ok) {   // sin punto fijo: junto a algo que siempre esta en el agua
        for (const char* n : {"obj_checkpoint_2", "obj_hidden_checkpoint", "obj_upgrade", "obj_mini_upgrade", "obj_audiolog", "obj_tiny_fish_shoal", "obj_enemy"}) {
            int o = obj(g, n); if (o < 0) continue;
            for (auto& q : g.insts) if (q->alive && q->obj >= 0 && g.isA[q->obj][o]) {
                for (int k = 0; k < 17 && !ok; k++) { double a = k * M_PI / 8, r = k ? 70 : 0; x = q->x + std::cos(a) * r; y = q->y + std::sin(a) * r; ok = libre(g, p, x, y); }
                if (ok) break;
            }
            if (ok) break;
        }
        if (!ok) { x = g.roomW / 2.0; y = g.roomH / 2.0; }
    }
    p->x = p->xprev = (float)x; p->y = p->yprev = (float)y; geomTouchObj(p->obj); gGeomEpoch++;
    logf("[trucos] submarino en %.0f, %.0f de %s\n", x, y, g.d.rooms[g.room].name.c_str());
}
void dibuja(Game& g) {
    if (gAvisoT > 0) gAvisoT--;
    const bool logro = !gAbierto && logrosAvisoHay();
    if (!gAbierto && gAvisoT <= 0 && !logro) return;
    overlayBegin(g); int W, H; overlaySize(W, H);
    gfx::setCamera(0, 0, 960, 544, 0, 0, W, H, 0); W = 960; H = 544;   // la ventana del juego mide 1920x1088: en sus coordenadas el menu salia a la mitad
    if (gAbierto && gVeLogros) { logrosDibuja(g); return; }
    if (logro) logrosAvisoDibuja(g);
    if (gAbierto) {
        float x0 = W * 0.5f - 450, y0 = H * 0.5f - 255, x1 = W * 0.5f + 450, y1 = H * 0.5f + 255;
        overlayRect(0, 0, (float)W, (float)H, 0, 0.45f); overlayRect(x0, y0, x1, y1, 0x201010, 0.94f); overlayRect(x0, y0, x1, y0 + 3, 0x00CCFF, 1);
        overlayText(g, x0 + 28, y0 + 12, kTrucos ? "TRUCOS" : "MODS", 0.95, 0x00CCFF, 1);
        std::string s = gSalas.empty() ? "-" : g.d.rooms[gSalas[gS]].name.substr(5); std::replace(s.begin(), s.end(), '_', ' ');
        std::string t[T_N] = {std::string("Modo dios: ") + (gDios ? "SI" : "NO"), std::string("Todas las armas: ") + (gArmas ? "SI" : "NO"), std::string("Ir al jefe: < ") + kJefes[gJ].nombre + " >",
                              "Ir a sala: < " + s + " >  " + std::to_string(gS + 1) + "/" + std::to_string(gSalas.size()), std::string("Letra del juego: < ") + letraNombre(gMods.font) + " >", "Cerrar"};
        for (int k = 0, fila = 0; k < T_N; k++) { if (!activo(k)) continue; float y = y0 + 82 + fila++ * 60; if (k == gSel) overlayRect(x0 + 12, y - 4, x1 - 12, y + 52, 0x604020, 0.95f); overlayText(g, x0 + 30, y, t[k], 0.82, k == gSel ? 0x00E0FF : 0xFFFFFF, 1); }
        overlayText(g, x0 + 28, y1 - 48, kTrucos ? "\x11 elegir   \x1B \x1C cambiar   \x15 \x16 de 10 en 10   \x12 cerrar" : "\x11 elegir   \x1B \x1C cambiar   \x12 cerrar", 0.62, 0xB0B0B0, 1);
    } else if (gAvisoT > 0) { overlayRect(0, H - 50.f, (float)W, (float)H, 0, 0.7f); overlayText(g, 16, H - 46.0, gAviso, 0.7, 0xFFFFFF, 1); }
}
} // namespace

static bool veto(Game& g, int dueno, int con) {   // lo que mata de un toque al submarino aunque tenga vida
    if (!gDios) return false;
    static std::vector<uint8_t> mata; static int pl = obj(g, "obj_player");
    if (mata.empty()) { mata.assign(g.d.objects.size(), 0); for (const char* n : {"obj_lobster", "obj_anglerfish", "obj_worm_mouth", "obj_lava", "obj_mine", "obj_gw_mine", "obj_falling_rock", "obj_octorock_big", "obj_octorock_medium"}) { int k = obj(g, n); if (k >= 0) mata[k] = 1; } }
    return con == pl && dueno >= 0 && mata[dueno];
}
void trucosInit(Game& g, const std::string& dir) {
    gChoqueVeto = veto;
    gDir = dir; gOverlayHook = dibuja; int a = 0, b = 0;
    if (!kTrucos) gSel = T_LETRA;
    if (kTrucos) if (FILE* f = std::fopen((dir + "/trucos.ini").c_str(), "r")) { if (std::fscanf(f, "dios=%d armas=%d", &a, &b) == 2) { gDios = a; gArmas = b; } std::fclose(f); }
    static const char* no[] = {"room_title", "room_start", "room_pause", "room_gamma", "room_space", "room_boss_gallery", "room_ending_old"};
    for (size_t r = 0; r < g.d.rooms.size(); r++) {
        const std::string& n = g.d.rooms[r].name; if (n.compare(0, 5, "room_") || n.find("bossrush") != std::string::npos || n == "room_boss_rush_hub") continue;
        if (std::none_of(std::begin(no), std::end(no), [&](const char* k) { return n == k; })) gSalas.push_back((int)r);
    }
    if (kTrucos) if (FILE* f = std::fopen((dir + "/jefes.txt").c_str(), "r")) {
        char w[64]; if (std::fscanf(f, "%d", &gDura) == 1 && gDura > 0) {
            while (std::fscanf(f, "%63s", w) == 1) if (!std::strcmp(w, "salas")) { for (int k = 0; k < (int)gSalas.size(); k++) gCola.push_back(1000 + k); } else for (int k = 0; k < kNJ; k++) if (!std::strcmp(w, kJefes[k].id)) gCola.push_back(k);
            if (gCola.empty()) for (int k = 0; k < kNJ; k++) gCola.push_back(k);
            gTurno = 0; gDios = gArmas = true; logf("[jefes] recorrido de %d jefes, %d s cada uno\n", (int)gCola.size(), gDura);
        }
        std::fclose(f);
    }
}
// cruceta 1 2 4 8, X 16, O 32, SELECT 64, L 128, R 256. true: menu abierto, el juego en pausa
bool trucosMando(Game& g, uint32_t b) {
    uint32_t pr = b & ~gAntes; gAntes = b;
    if (!gAbierto) {
        if (gSuelta) { if (b & ~64u) { for (bool& x : g.in.gpBtn) x = false; } else gSuelta = false; }   // hasta soltar, el juego no ve esos botones
        if ((b & 448) == 448 && (pr & 448)) { gAbierto = true; return true; }
        return false;
    }
    if (b & 15) gRep++; else gRep = 0;
    if (gRep > 24 && gRep % 5 == 0) pr |= b & 12;
    if (gVeLogros) { if (!logrosMando(g, pr)) { gVeLogros = gAbierto = false; gSuelta = true; } return true; }
    if (pr & 1) do gSel = (gSel + T_N - 1) % T_N; while (!activo(gSel));
    if (pr & 2) do gSel = (gSel + 1) % T_N; while (!activo(gSel));
    int d = (pr & 8 ? 1 : 0) - (pr & 4 ? 1 : 0) + (gSel == T_SALA ? (pr & 256 ? 10 : 0) - (pr & 128 ? 10 : 0) : 0), ns = (int)gSalas.size();
    if (d && gSel == T_JEFE) gJ = ((gJ + d) % kNJ + kNJ) % kNJ;
    if (d && gSel == T_SALA && ns) gS = ((gS + d) % ns + ns) % ns;
    if (gSel == T_LETRA && (d || (pr & 16))) { int n = letraTotal(); if (gMods.font >= n) gMods.font = 0; gMods.font = (gMods.font + (d < 0 ? n - 1 : 1)) % n; modsGuardar(); }
    bool cierra = pr & 32;
    if ((pr & 16) || (d && gSel <= T_ARMAS)) {
        if (gSel == T_DIOS) { gDios = !gDios; guarda(); if (!gDios) pon(g, sub(g), "godmode", Value(0.0)); }
        else if (gSel == T_ARMAS) { gArmas = !gArmas; guarda(); }
        else if (gSel == T_LETRA) {}
        else if (pr & 16) { if (gSel != T_CERRAR && !sub(g)) di("Primero empieza una partida"); else if (gSel == T_JEFE) irJefe(g, gJ); else if (gSel == T_SALA && ns) { ir(g, gSalas[gS], 0, 0); di("Sala: " + g.d.rooms[gSalas[gS]].name); } cierra = true; }
    }
    if (cierra) { gAbierto = false; gSuelta = true; }
    return true;
}
// Menu de idioma del titulo: ingles, aleman, ESPANOL y volver. El juego solo conoce los puestos 0 (ingles), 1 (aleman) y 2 (volver): al
// pulsar X se le presenta el puesto que le toca. En espanol el juego cree estar en ingles y lang.cpp le cambia los textos.
static void menuIdioma(Game& g) {
    static int ot = obj(g, "obj_title_screen_controller"), vm = var(g, "menu_mode"), va = var(g, "language_alt"), vl = var(g, "language"); static bool repone = false;
    const std::string& sala = g.d.rooms[g.room].name;
    if (gMods.lang == 1 && vl >= 0) {   // galeria: en ingles los textos son imagenes; con otro idioma los dibuja de boss_text_text
        static bool dentro = false; static int og = obj(g, "obj_bossgallery_controller"); Instance* b = og >= 0 ? g.firstOf(og) : nullptr;
        if (b && !dentro) { const int t[] = {2872, 2874, 2875, 2876, 2877, 2878, 2879, 2880, 2881, 2882, 2883}; for (int k = 0; k < 11; k++) if (t[k] < (int)g.d.strings.size()) pon(g, b, "boss_text_text", Value::str(g.d.strings[t[k]]), k); }
        if ((b != nullptr) != dentro) { dentro = b != nullptr; Ctx c{nullptr, nullptr}; g.vmWrite(c, -5, vl, false, 0, 0, Value::str(dentro ? "spanish" : "english")); }
    }
    Instance* t = sala == "room_title" && ot >= 0 ? g.firstOf(ot) : nullptr; if (!t || vm < 0 || va < 0) { repone = false; return; }
    Ctx c{t, t}; Value m; g.vmRead(c, -1, vm, false, 0, 0, m); if (m.toString() != "language") { repone = false; return; }
    if (repone) { pon(g, t, "gp_selection", Value(2.0)); repone = false; }
    Value v; g.vmRead(c, -1, va, true, 0, 2, v);
    if (v.toString() != "[Espa\xC3\xB1ol]") { pon(g, t, "language_alt", v, 3); pon(g, t, "language_alt", Value::str("[Espa\xC3\xB1ol]"), 2); pon(g, t, "language_alt_available", Value(1.0), 3); pon(g, t, "language_alt_selected", Value(0.0), 3); }
    pon(g, t, "language_alts", Value(3.0)); pon(g, t, "gp_selection_max", Value(3.0));
    static bool antes = false; bool x = g.in.gpBtn[0], pulsa = x && !antes; antes = x;
    if (!pulsa || lee(g, t, "gp_can_press") == 0) return;
    int s = (int)lee(g, t, "gp_selection");
    if (s == 3) { pon(g, t, "gp_selection", Value(2.0)); return; }
    if (s < 0 || s > 2) return;
    gMods.lang = s == 2; langApply(g, gMods.lang); modsGuardar();
    if (s == 2) { pon(g, t, "gp_selection", Value(0.0)); repone = true; }
}
// Fila [Logros] en el menu principal (antes de Salir) y en la pausa (tras el mapa). Los menus del juego son listas con puestos fijos: se
// desplazan los textos desde el nuevo puesto y, al pulsar X en uno desplazado, se le presenta al juego el puesto que conoce.
static void menuLogros(Game& g) {   // justo antes de leer el mando
    struct M { const char *sala, *ctl, *modo, *filas, *texto, *marca, *hay; int nuevo, n; int corre; };
    static M ms[] = {{"room_title", "obj_title_screen_controller", "menu_mode", "menu_alts", "menu_alt", "menu_alt_selected", "menu_alt_available", 5, 5, 0},
                     {"room_pause", "obj_room_controller", "pm_mode", "pm_options", "pm_text", "pm_selected", nullptr, 2, 3, 0}};
    static bool antes = false; const bool x = g.in.gpBtn[0], pulsa = x && !antes; antes = x;
    if (g.room < 0) return;
    for (M& m : ms) {
        Instance* t = nullptr; if (g.d.rooms[g.room].name == m.sala) { int o = obj(g, m.ctl); if (o >= 0) t = g.firstOf(o); }
        if (!t) { m.corre = 0; continue; }
        if (m.corre && --m.corre == 0) pon(g, t, "gp_selection", Value(lee(g, t, "gp_selection") + 1));   // lo presentado al juego, de vuelta a su sitio
        const int vm = var(g, m.modo), vt = var(g, m.texto); if (vm < 0 || vt < 0) return;
        Ctx c{t, t}; Value v; g.vmRead(c, -1, vm, false, 0, 0, v); if (v.toString() != "menu") return;
        g.vmRead(c, -1, vt, true, 0, m.nuevo, v); const std::string fila = logrosFila(g), es = v.toString();
        if (es != fila) {
            if (es != "[Logros]" && es != "[Erfolge]" && es != "[Achievements]")
                for (int k = m.n; k >= m.nuevo; k--) { g.vmRead(c, -1, vt, true, 0, k, v); pon(g, t, m.texto, v, k + 1); pon(g, t, m.marca, Value(0.0), k + 1); if (m.hay) pon(g, t, m.hay, Value(1.0), k + 1); }
            pon(g, t, m.texto, Value::str(fila), m.nuevo);
        }
        pon(g, t, m.filas, Value(m.n + 1.0));
        if (x && !pulsa && (int)lee(g, t, "gp_selection") == m.nuevo) g.in.gpBtn[0] = false;   // X aun pulsado al volver: para el juego ese puesto es otro (en el titulo, Salir)
        if (!pulsa) return;
        g.in.gpAxis[1] = 0;   // que el cursor no se mueva en el mismo paso: caeria en otro puesto (Salir)
        const int s = (int)lee(g, t, "gp_selection");
        if (s == m.nuevo) { for (bool& b : g.in.gpBtn) b = false; antes = true; gAbierto = gVeLogros = true; logrosAbre(g); }
        else if (s > m.nuevo) { pon(g, t, "gp_selection", Value(s - 1.0)); m.corre = 1; }
        return;
    }
}
void trucosPaso(Game& g) {   // despues de leer el mando y antes del paso del juego
    menuIdioma(g);
    Instance* p = sub(g); if (!p) return;
    {   // The Tranquil deja la camara al doble y solo la devuelve al morir: si se sale antes (salto de TRUCOS), el jefe siguiente se veria de lejos
        static int antes = -1, zs = -2; if (zs == -2) { auto it = g.d.roomByName.find("room_zombie"); zs = it == g.d.roomByName.end() ? -1 : it->second; }
        if (g.room != antes) { antes = g.room; if (g.room == zs) pon(g, p, "boss_zoom_target", Value(1.0)); }
    }
    if (gDios) { if (lee(g, p, "dead") != 0) { logf("[trucos] muerte evitada en %s\n", g.d.rooms[g.room].name.c_str()); pon(g, p, "dead", Value(0.0)); pon(g, p, "can_move", Value(1.0)); pon(g, p, "draw", Value(1.0)); }
        pon(g, p, "godmode", Value(1.0)); pon(g, p, "hp", Value(lee(g, p, "MAX_HP"))); }
    if (gArmas && (g.frame % 30 == 0)) armas(g, p);
    if (gDestino >= 0 && g.room == gDestino && g.pendingRoom < 0 && ++gLlegada == 20) { coloca(g, p); gDestino = -1; }
    if (gTurno < 0) return;
    const std::string& rn = g.d.rooms[g.room].name; if (rn == "room_start" || rn == "room_title") return;
    if (!gDesde) { if (g.pendingRoom < 0) { gDesde = g.frame; int q = gCola[gTurno]; if (q >= 1000) ir(g, gSalas[q - 1000], 0, 0); else irJefe(g, q); gMaxPart = 0; } return; }
    int t = g.frame - gDesde; size_t np = 0; for (auto& s : g.partSystems) if (s && s->alive) np += s->parts.size();
    gMaxPart = std::max(gMaxPart, np);
    {   // coste medio de cada segundo, para comparar salas entre si
        static auto t0 = std::chrono::steady_clock::now(); static uint64_t v0 = 0, d0 = 0; auto t1 = std::chrono::steady_clock::now();
        if (t % 60 == 0) { if (t > 60) logf("[coste] %s us %.0f vertices %.0f envios %.0f vista %.0f%c", rn.c_str(), std::chrono::duration<double, std::micro>(t1 - t0).count() / 60, (gfx::gVertsTotal - v0) / 60.0, (gfx::gDrawsTotal - d0) / 60.0, (double)g.views[0].wview, 10); t0 = t1; v0 = gfx::gVertsTotal; d0 = gfx::gDrawsTotal; }
    }
    int oe = obj(g, "obj_enemy"), oc = obj(g, "obj_progress_controller"); Instance* e = nullptr; double md = 1e18;
    if (oe >= 0) for (Instance* i : g.instancesOf(oe)) if (i->alive && i->active) { double q = std::hypot((double)i->x - p->x, (double)i->y - p->y); if (q < md) { md = q; e = i; } }
    if (oe >= 0 && t > 900 && t % 60 == 30) for (Instance* i : g.instancesOf(oe)) if (i->alive && i->active) { double h = lee(g, i, "hp"), q = 100.0 * (gDura * 60 - t) / (gDura * 60 - 900) + 4; if (h > q) pon(g, i, "hp", Value(q)); }   // baja la vida poco a poco, para ver todas las fases
    if (t % 60 == 0) { Instance* c = oc >= 0 ? g.firstOf(oc) : nullptr; logf("[jefes] %s t %d particulas %d instancias %d vida del jefe %.0f (mostrada %d) submarino %.0f,%.0f mueve %d\n", rn.c_str(), t / 60, (int)np, (int)g.insts.size(), lee(g, c, "boss_health"), (int)lee(g, c, "boss_show_health"), (double)p->x, (double)p->y, (int)lee(g, p, "can_move")); }
    if (t >= gDura * 60) { logf("[jefes] fin de %s: maximo de particulas %d\n", gCola[gTurno] >= 1000 ? g.d.rooms[gSalas[gCola[gTurno] - 1000]].name.c_str() : kJefes[gCola[gTurno]].id, (int)gMaxPart); gDesde = 0; if (++gTurno >= (int)gCola.size()) { gTurno = -1; logf("[jefes] recorrido terminado\n"); } return; }
}
void trucosPiloto(Game& g) {   // antes de inputBeginFrame: apunta al enemigo mas cercano, carga y suelta, se mueve un poco y acepta textos
    menuLogros(g);
    Instance* p = sub(g); if (!p || gTurno < 0 || !gDesde) return;
    int t = g.frame - gDesde; g.in.gpConnected = true; for (bool& x : g.in.gpBtn) x = false;
    int oe = obj(g, "obj_enemy"); Instance* e = nullptr; double md = 1e18;
    if (oe >= 0) for (Instance* i : g.instancesOf(oe)) if (i->alive && i->active) { double q = std::hypot((double)i->x - p->x, (double)i->y - p->y); if (q < md) { md = q; e = i; } }
    double a = e ? std::atan2((double)e->y - p->y, (double)e->x - p->x) : t * 0.03;
    g.in.gpAxis[2] = (float)std::cos(a); g.in.gpAxis[3] = (float)std::sin(a);
    g.in.gpAxis[0] = 0.5f * (float)std::cos(t * 0.02); g.in.gpAxis[1] = 0.5f * (float)std::sin(t * 0.031);
    g.in.gpBtn[7] = t % 45 < 38; if (t % (g.d.rooms[g.room].name == "room_osiris" ? 20 : 120) < 4) g.in.gpBtn[0] = true; if (t % 600 == 599) g.in.gpBtn[5] = true;
}
} // namespace vs
