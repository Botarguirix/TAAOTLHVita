// Funciones integradas de GMS 1.x que usa este juego y que el motor no tenia.
#include "runtime.h"
#include "gfx.h"
#include "audio.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
namespace vs {
extern uint64_t gGeomEpoch; void geomTouchObj(int obj);
int gGuiW = 0, gGuiH = 0;   // display_set_gui_size (0 = ventana)
static const double NOONE = -4;
static inline uint32_t col(const Value& v) { return (uint32_t)v.num() & 0xFFFFFF; }
#define ALIAS(nuevo, viejo) VS_FN(nuevo) { static BuiltinFn f = builtinRegistry()[#viejo]; return f ? f(g, c, a, n) : Value(); }
ALIAS(draw_set_color, draw_set_colour)
ALIAS(make_colour_rgb, make_color_rgb)
ALIAS(draw_rectangle_colour, draw_rectangle_color)

VS_FN(sqrt) { return Value(std::sqrt(std::max(0.0, a[0].num()))); }
VS_FN(median) { std::vector<double> v; for (int i = 0; i < n; i++) v.push_back(a[i].num()); if (v.empty()) return Value(0.0); std::sort(v.begin(), v.end()); return Value(v[(v.size() - 1) / 2 + (v.size() % 2 == 0 ? 0 : 0)]); }
VS_FN(angle_difference) { double d = std::fmod(a[0].num() - a[1].num(), 360.0); if (d > 180) d -= 360; if (d < -180) d += 360; return Value(d); }
VS_FN(string_format) {
    int dec = std::clamp(a[2].ival(), 0, 15), tot = std::clamp(a[1].ival(), 0, 30); char b[400];
    std::snprintf(b, sizeof b, "%*.*f", tot + (dec ? dec + 1 : 0), dec, a[0].num()); return Value::str(b);
}
VS_FN(motion_add) {
    if (!c.self) return Value(); double r = a[0].num() * M_PI / 180;
    c.self->hspeed = Instance::snapI((float)(c.self->hspeed + std::cos(r) * a[1].num())); c.self->vspeed = Instance::snapI((float)(c.self->vspeed - std::sin(r) * a[1].num()));
    c.self->setHV(); return Value();
}
VS_FN(object_exists) { int o = a[0].ival(); return Value(o >= 0 && o < (int)g.d.objects.size() ? 1.0 : 0.0); }
VS_FN(instance_find) { std::vector<Instance*> v; g.collectTargets(a[0].num(), c, v); int k = a[1].ival(); return Value(k >= 0 && k < (int)v.size() ? (double)v[k]->id : NOONE); }
extern bool gByObjBajas; const std::vector<Instance*>& instanciasConBajas(const Game& g, int obj);   // runtime.cpp
VS_FN(instance_deactivate_object) {
    int t = a[0].ival(); if (t == -1 && c.self) t = c.self->id;
    if (t >= 0 && t < (int)g.isA.size()) {
        bool hay = false;
        for (Instance* p : instanciasConBajas(g, t)) if (p->active) { p->active = false; geomTouchObj(p->obj); hay = true; }
        if (hay) { gByObjBajas = true; gGeomEpoch++; }
        return Value();
    }
    for (auto& p : g.insts) if (t == -3 || (t >= 100000 && p->id == t) || (t >= 0 && t < (int)g.isA.size() && p->obj >= 0 && g.isA[p->obj][t])) if (p->active) { p->active = false; geomTouchObj(p->obj); }
    g.byObjDirty = true; gGeomEpoch++; return Value();
}
VS_FN(instance_activate_region) {
    double l = a[0].num(), t = a[1].num(), r = l + a[2].num(), b = t + a[3].num(); bool in = a[4].truthy(), cambio = false;
    for (auto& p : g.insts) if (p->alive && !p->active) {
        double l2 = p->x, t2 = p->y, r2 = p->x, b2 = p->y; if (g.maskOf(p.get()) >= 0) g.bbox(p.get(), l2, t2, r2, b2);
        if ((r2 >= l && l2 <= r && b2 >= t && t2 <= b) == in) { p->active = true; cambio = true; geomTouchObj(p->obj); }
    }
    if (cambio) { g.byObjDirty = true; gGeomEpoch++; }
    return Value();
}
// Copiada del ejecutable de Windows del juego (Collision_Ellipse, 0x4370b0): la elipse se redondea a pixeles enteros; choca si su
// centro cae en la franja horizontal o vertical de la caja, o si una esquina de la caja esta dentro. Con "prec" (el juego no lo
// usa) la mascara se mira en todo el cuadrado que rodea al circulo: aproximado.
static bool cajaEnElipse(double l, double t, double r, double b, float x1, float y1, float x2, float y2) {
    if (x1 >= r + 1 || l > x2 || y1 >= b + 1 || t > y2) return false;
    int L = (int)std::lrint((double)x1), T = (int)std::lrint((double)y1), R = (int)std::lrint((double)x2), B = (int)std::lrint((double)y2);
    if (L == R || T == B) return true;
    double cx = ((double)x1 + x2) * 0.5, cy = ((double)y1 + y2) * 0.5;
    if ((cx >= l && r >= cx) || (cy >= t && b >= cy)) return true;
    double mx = (L + R) / 2, my = (T + B) / 2, rx = (R - L) / 2, ry = (B - T) / 2;   // divisiones enteras, como el original
    auto dentro = [&](double x, double y) { double u = (x - mx) / rx, v = (y - my) / ry; return u * u + v * v <= 1.0; };
    return dentro(l, t) || dentro(l, b) || dentro(r, t) || dentro(r, b);
}
VS_FN(collision_circle) {
    float x = (float)a[0].num(), y = (float)a[1].num(), r = std::fabs((float)a[2].num()); bool prec = a[4].truthy(), notme = a[5].truthy(); int found = -1;
    float x1 = x - r, y1 = y - r, x2 = x + r, y2 = y + r;
    g.eachTarget(a[3].num(), c, [&](Instance* i) {
        if ((notme && i == c.self) || !i->active || g.maskOf(i) < 0) return false;
        double il, it, ir, ib; g.bbox(i, il, it, ir, ib);
        if (!cajaEnElipse(il, it, ir, ib, x1, y1, x2, y2)) return false;
        if (prec && !g.rectInInstance(i, x1, y1, x2, y2, true)) return false;
        found = i->id; return true;
    });
    return Value(found >= 0 ? (double)found : NOONE);
}
// mp_potential_step, copiada del ejecutable de Windows del juego (0x443480, 0x443300, 0x442e00, 0x442d00), en float como alli.
// Ajustes de fabrica (el juego no llama a mp_potential_settings): giro maximo por paso 30, prueba cada 10 grados (primero restando),
// mira 3 pasos por delante y, si no hay salida, gira 30 en el sitio.
static const float kMpGiro = 30, kMpPaso = 10, kMpMira = 3;
static float mpDireccion(float x1, float y1, float x2, float y2) {
    float dx = (float)((double)x2 - x1), dy = (float)((double)y2 - y1);
    if (dx == 0) return dy > 0 ? 270.0f : dy < 0 ? 90.0f : 0.0f;
    float d = (float)((double)(float)std::atan2((double)dy, (double)dx) * 180.0 / 3.1415927410125732);
    return d <= 0 ? -d : (float)(360.0 - d);
}
static float mpDiferencia(float a, float b) {
    while (a <= 0) a += 360.0f;
    while (a >= 360) a -= 360.0f;
    while (b < 0) b += 360.0f;
    while (b >= 360) b -= 360.0f;
    float d = std::fabs(b - a); return d > 180 ? 360.0f - d : d;
}
static Value paso(Game& g, Ctx& c, float gx, float gy, float st, double obj, bool soloSolidos) {
    Instance* s = c.self; if (!s) return Value(0.0);
    static BuiltinFn pm = builtinRegistry()["place_meeting"];
    auto libre = [&](float x, float y) {
        if (!soloSolidos) { Value v[3] = {Value((double)x), Value((double)y), Value(obj)}; return !pm(g, c, v, 3).truthy(); }
        float ox = s->x, oy = s->y; s->x = x; s->y = y; s->bbc.m = -2;
        bool choca = g.eachTarget(-3, c, [&](Instance* i) { return i->solid && i != s && i->active && g.instancesCollide(s, i); });
        s->x = ox; s->y = oy; s->bbc.m = -2; return !choca;
    };
    auto mover = [&](float x, float y) { s->x = x; s->y = y; gGeomEpoch++; geomTouchObj(s->obj); };
    if (s->x == gx && s->y == gy) return Value(1.0);
    double dx = (double)s->x - gx, dy = (double)s->y - gy; float dist = (float)std::sqrt((double)(float)(dy * dy + dx * dx)), meta = mpDireccion(s->x, s->y, gx, gy);
    if (st >= dist) { if (libre(gx, gy)) { s->setDirection(meta); mover(gx, gy); } return Value(1.0); }
    auto probar = [&](float d) {
        if (mpDiferencia(d, s->direction) > kMpGiro) return false;
        float r = (float)((double)d * 3.1415927410125732 / 180.0), cs = (float)std::cos((double)r), sn = (float)std::sin((double)r); double lejos = (double)kMpMira * st;
        if (!libre((float)(cs * lejos + s->x), (float)(s->y - sn * lejos))) return false;
        float nx = (float)((double)cs * st + s->x), ny = (float)(s->y - (double)sn * st);
        if (!libre(nx, ny)) return false;
        s->setDirection(d); mover(nx, ny); return true;
    };
    for (float k = 0; k < 180; k += kMpPaso) if (probar(meta - k) || probar(meta + k)) return Value(0.0);
    s->setDirection(s->direction + kMpGiro);
    return Value(0.0);
}
VS_FN(mp_potential_step) { return paso(g, c, (float)a[0].num(), (float)a[1].num(), (float)a[2].num(), -3, !a[3].truthy()); }
VS_FN(mp_potential_step_object) { return paso(g, c, (float)a[0].num(), (float)a[1].num(), (float)a[2].num(), a[3].num(), false); }
VS_FN(path_reverse) {   // cambia el path para todos, como en GameMaker
    int k = a[0].ival(); if (k < 0 || k >= (int)g.paths.size()) return Value();
    auto& p = g.paths[k]; for (auto* v : {&p.px, &p.py, &p.ps, &p.x, &p.y, &p.s, &p.l}) std::reverse(v->begin(), v->end());
    for (float& l : p.l) l = p.len - l;
    return Value();
}
VS_FN(effect_create_above) { g.warnOnce("effect_create_above sin efecto"); return Value(); }
VS_FN(ini_section_delete) { if (g.ini.erase(a[0].toString())) g.iniDirty = true; return Value(); }

// ---- dibujo
VS_FN(display_set_gui_size) { gGuiW = a[0].ival(); gGuiH = a[1].ival(); return Value(); }
VS_FN(draw_set_alpha_test) { return Value(); }
VS_FN(draw_set_alpha_test_ref_value) { return Value(); }
VS_FN(draw_line_width_colour) { gfx::line((float)a[0].num(), (float)a[1].num(), (float)a[2].num(), (float)a[3].num(), col(a[5]), col(a[6]), (float)g.drawAlpha, (float)a[4].num()); return Value(); }
VS_FN(draw_text_transformed) { uint32_t k = g.drawColour; g.drawText(a[0].num(), a[1].num(), a[2].toString(), a[3].num(), a[4].num(), a[5].num(), k, k, k, k, g.drawAlpha, -1, -1); return Value(); }
VS_FN(draw_text_ext_transformed) { uint32_t k = g.drawColour; g.drawText(a[0].num(), a[1].num(), a[2].toString(), a[5].num(), a[6].num(), a[7].num(), k, k, k, k, g.drawAlpha, a[3].num(), a[4].num()); return Value(); }
static void caja(Game& g, double x1, double y1, double x2, double y2, uint32_t k) {
    float xy[8] = {(float)x1, (float)y1, (float)x2 + 1, (float)y1, (float)x2 + 1, (float)y2 + 1, (float)x1, (float)y2 + 1}, uv[8] = {}; uint32_t cc[4] = {k, k, k, k}; gfx::quad(-1, xy, uv, cc, (float)g.drawAlpha);
}
VS_FN(draw_healthbar) {
    double x1 = a[0].num(), y1 = a[1].num(), x2 = a[2].num(), y2 = a[3].num(), f = std::clamp(a[4].num() / 100, 0.0, 1.0); int dir = a[8].ival();
    if (a[9].truthy()) caja(g, x1, y1, x2, y2, col(a[5]));
    uint32_t m = col(a[6]), M = col(a[7]), k = 0; for (int s = 0; s < 24; s += 8) k |= (uint32_t)std::lround(((m >> s) & 255) * (1 - f) + ((M >> s) & 255) * f) << s;
    double l = x1, t = y1, r = x2, b = y2;
    if (dir == 0) r = x1 + (x2 - x1) * f; else if (dir == 1) l = x2 - (x2 - x1) * f; else if (dir == 2) b = y1 + (y2 - y1) * f; else t = y2 - (y2 - y1) * f;
    if (f > 0) caja(g, l, t, r, b, k);
    return Value();
}

// ---- raton (no hay) y mando
VS_FN(mouse_check_button) { return Value(0.0); }
VS_FN(mouse_check_button_released) { return Value(0.0); }
VS_FN(mouse_clear) { return Value(); }
VS_FN(mouse_wheel_down) { return Value(0.0); }
VS_FN(mouse_wheel_up) { return Value(0.0); }
VS_FN(gamepad_set_axis_deadzone) { g.in.gpThreshold = (float)a[1].num(); return Value(); }

// ---- audio
static const int kInstBase = 400000;   // como fn_audio.cpp
VS_FN(audio_master_gain) { audio::setMasterGain((float)a[0].num()); return Value(); }
VS_FN(audio_pause_sound) { int i = a[0].ival(); audio::pause(i >= kInstBase ? i - kInstBase : -1, i, true); return Value(); }
VS_FN(audio_resume_sound) { int i = a[0].ival(); audio::pause(i >= kInstBase ? i - kInstBase : -1, i, false); return Value(); }
VS_FN(audio_is_paused) { int i = a[0].ival(); return Value(audio::paused(i >= kInstBase ? i - kInstBase : -1, i) ? 1.0 : 0.0); }
VS_FN(audio_emitter_free) { return Value(); }
VS_FN(audio_emitter_exists) { return Value(a[0].num() >= 0 ? 1.0 : 0.0); }

// Minimapa (obj_minimap_controller, Draw GUI): el juego dibuja un "." de texto por cada pared (500-900 por frame; en la Vita 8-14 ms).
// Los puntos solo cambian al cambiar de sala: se calculan una vez, con las mismas cuentas, y se repiten desde un bufer de la GPU.
// El resto del evento (punto del submarino, aviso del escaner) lo hace el codigo del juego, con walls = 0. VS_MINIMAPALENTO: como el juego.
bool minimapaDraw(Game& g, Instance* inst, int code) {
    static const bool off = std::getenv("VS_MINIMAPALENTO") != nullptr;
    static int vW = -2, vI, vX, vY;
    if (vW == -2) { auto v = [&](const char* n) { for (size_t k = 0; k < g.d.varNames.size(); k++) if (g.d.varNames[k] == n) return (int)k; return -1; }; vW = v("walls"); vI = v("i"); vX = v("wx"); vY = v("wy"); }
    if (off || vW < 0 || vI < 0 || vX < 0 || vY < 0) return false;
    Ctx c{inst, inst}; Value walls, i0, ax, ay; const int SELF = -1;
    g.vmRead(c, SELF, vW, false, 0, 0, walls); g.vmRead(c, SELF, vI, false, 0, 0, i0);
    int n = walls.ival(); if (n <= 0) return false;
    g.vmWrite(c, SELF, vW, false, 0, 0, Value(0.0)); g.vmWrite(c, SELF, vI, false, 0, 0, Value(-1.0));
    g.call(code, c, nullptr, 0);
    Value i1; g.vmRead(c, SELF, vI, false, 0, 0, i1); bool visto = i1.num() == 0;   // el bucle pone i = 0 solo si toca dibujar el mapa
    g.vmWrite(c, SELF, vW, false, 0, 0, walls); g.vmWrite(c, SELF, vI, false, 0, 0, visto ? walls : i0);
    if (!visto) return true;
    static std::vector<gfx::QuadRec> rec; static std::vector<double> clave; static std::vector<double> k; static bool bien = false;
    const ViewState& v = g.views[0];
    k.clear(); k.insert(k.end(), {(double)g.room, (double)n, v.xport, v.yport, v.wport, v.hport, (double)g.roomW, (double)g.roomH, g.drawAlpha});
    for (int q = 0; q < n; q++) { g.vmRead(c, SELF, vX, true, 0, q, ax); g.vmRead(c, SELF, vY, true, 0, q, ay); k.push_back(ax.num()); k.push_back(ay.num()); }
    if (!bien || k != clave) {
        clave = k; rec.clear(); int f = g.fontCur; g.fontCur = 7; gfx::quadRecord(&rec, true);
        for (int q = 0; q < n; q++) {
            double x = v.xport + v.wport * 0.8375 + k[9 + q * 2] / g.roomW * (v.xport + v.wport * 0.9875 - (v.xport + v.wport * 0.8375));
            double y = v.yport + v.hport * 0.025 + k[10 + q * 2] / g.roomH * (v.yport + v.hport * 0.175 - (v.yport + v.hport * 0.05));
            g.drawText(x, y, ".", 1, 1, 0, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, g.drawAlpha, -1, -1);
        }
        gfx::quadRecord(nullptr); g.fontCur = f; bien = (int)rec.size() == n;   // si la pagina de la letra aun no estaba, se repite
    }
    gfx::quadReplay(rec); return true;
}

// Prueba: save/guion.txt, mando programado. Lineas "FRAME DURACION b BOTON" (0 X, 1 O, 2 cuadrado, 3 triangulo, 4 L1, 5 R1, 6 L, 7 R, 9 START)
// o "FRAME DURACION e EJE VALOR" (0-1 izquierdo, 2-3 derecho; -1 a 1). "info N" anota el submarino cada N frames.
void guionMando(Game& g, const std::string& dir) {
    struct Ev { int f, d; char t; int k; float v; }; static std::vector<Ev> ev; static int info = 0; static bool leido = false;
    if (!leido) {
        leido = true;
        if (FILE* f = std::fopen((dir + "/guion.txt").c_str(), "r")) {
            char l[128];
            while (std::fgets(l, sizeof l, f)) { Ev e{0, 0, 0, 0, 0}; if (std::sscanf(l, "info %d", &info) == 1) continue; if (std::sscanf(l, "%d %d %c %d %f", &e.f, &e.d, &e.t, &e.k, &e.v) >= 4) ev.push_back(e); }
            std::fclose(f); logf("[guion] %d ordenes de mando\n", (int)ev.size());
        }
    }
    if (ev.empty() && !info) return;
    static bool puesto[32] = {}; static bool eje[4] = {};
    for (int k = 0; k < 32; k++) if (puesto[k]) { puesto[k] = false; g.in.gpBtn[k] = false; }
    for (int k = 0; k < 4; k++) if (eje[k]) { eje[k] = false; g.in.gpAxis[k] = 0; }
    g.in.gpConnected = true;
    for (auto& e : ev) if (g.frame >= e.f && g.frame < e.f + e.d) {
        if (e.t == 'b' && e.k >= 0 && e.k < 32) g.in.gpBtn[e.k] = puesto[e.k] = true;
        else if (e.t == 'e' && e.k >= 0 && e.k < 4) { g.in.gpAxis[e.k] = e.v; eje[e.k] = true; }
    }
    if (info && g.frame % info == 0)
        for (size_t o = 0; o < g.d.objects.size(); o++) if (g.d.objects[o].name == "obj_player")
            for (Instance* in : g.instancesOf((int)o)) logf("[guion] f%d %s submarino %.1f,%.1f\n", g.frame, g.d.rooms[g.room].name.c_str(), (double)in->x, (double)in->y);
}
} // namespace vs
