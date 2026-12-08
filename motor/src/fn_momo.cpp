// Momodora (ruta mixta): funciones integradas de GMS 1.4 que usa Momodora y que el runner de Valdis no tenia.
// Lo que necesita graficos nuevos (superficies, shaders) es de momento un sustituto que no dibuja: ver docs/RUTA_MIXTA.md.
#include "bgio.h"
#include "runtime.h"
#include "gfx.h"
namespace gfx { extern int gSurfDiv; }
#include "audio.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <ctime>
#include <deque>
#include <fstream>
#include <sstream>
#include <chrono>

namespace vs {

double momoTextWidth(Game& g, const std::string& s);                          // fn_draw.cpp
double momoTextHeight(Game& g, const std::string& s, double sep, double w);   // fn_draw.cpp
static const double NOONE = -4;
static inline uint32_t col(const Value& v) { return (uint32_t)v.num() & 0xFFFFFF; }
static void stub(Game& g, const char* n) { g.warnOnce(std::string("sustituto (sin efecto): ") + n); }

// ------------------------------------------------------------------ matematicas y utilidades
VS_FN(sin) { return Value(std::sin(a[0].num())); }
VS_FN(cos) { return Value(std::cos(a[0].num())); }
VS_FN(abs) { return Value(std::fabs(a[0].num())); }
VS_FN(sign) { double v = a[0].num(); return Value(v > 0 ? 1.0 : v < 0 ? -1.0 : 0.0); }
VS_FN(irandom) { int k = a[0].ival(); return Value((double)(int)std::floor(g.random(k + 1.0))); }
VS_FN(irandom_range) { double lo = std::ceil(std::min(a[0].num(), a[1].num())), hi = std::floor(std::max(a[0].num(), a[1].num())); return Value(lo + std::floor(g.random(hi - lo + 1))); }
VS_FN(random_range) { double lo = a[0].num(), hi = a[1].num(); return Value(lo + g.random(hi - lo)); }
VS_FN(action_kill_object) { if (c.self) g.destroyInstance(c.self); return Value(); }
VS_FN(exp) { return Value(std::exp(a[0].num())); }
VS_FN(power) { return Value(std::pow(a[0].num(), a[1].num())); }
VS_FN(lerp) { return Value(a[0].num() + (a[1].num() - a[0].num()) * a[2].num()); }
VS_FN(clamp) { double v = a[0].num(), lo = a[1].num(), hi = a[2].num(); return Value(v < lo ? lo : v > hi ? hi : v); }
VS_FN(max) { if (n <= 0) return Value(0.0); double m = a[0].num(); for (int k = 1; k < n; k++) m = std::max(m, a[k].num()); return Value(m); }
VS_FN(min) { if (n <= 0) return Value(0.0); double m = a[0].num(); for (int k = 1; k < n; k++) m = std::min(m, a[k].num()); return Value(m); }
VS_FN(real) { return a[0].isStr() ? Value(std::atof(a[0].sref().c_str())) : Value(a[0].num()); }
VS_FN(is_undefined) { return Value(a[0].isUndef() ? 1.0 : 0.0); }
VS_FN(random_set_seed) { g.rng->seed((uint32_t)a[0].num()); return Value(); }
VS_FN(randomize) { if (!g.det) g.rng->seed((uint32_t)std::time(nullptr)); return Value(); }
VS_FN(color_get_red) { return Value((double)((uint32_t)a[0].num() & 255)); }
VS_FN(color_get_green) { return Value((double)(((uint32_t)a[0].num() >> 8) & 255)); }
VS_FN(color_get_blue) { return Value((double)(((uint32_t)a[0].num() >> 16) & 255)); }
VS_FN(date_current_datetime) { return Value((double)std::time(nullptr) / 86400.0 + 25569.0); }   // dias desde 30-12-1899
VS_FN(date_get_hour) { double d = a[0].num(); double f = d - std::floor(d); return Value(std::floor(f * 24)); }
VS_FN(date_get_minute) { double d = a[0].num(); double f = d - std::floor(d); return Value(std::fmod(std::floor(f * 1440), 60.0)); }

// ------------------------------------------------------------------ cadenas (indices desde 1, como GMS)
VS_FN(string_char_at) {
    const std::string s = a[0].toString(); int i = a[1].ival();
    if (i < 1 || i > (int)s.size()) return Value::str("");
    return Value::str(s.substr(i - 1, 1));
}
VS_FN(string_pos) {
    std::string sub = a[0].toString(), s = a[1].toString();
    size_t p = s.find(sub); return Value(p == std::string::npos ? 0.0 : (double)(p + 1));
}
VS_FN(string_count) {
    std::string sub = a[0].toString(), s = a[1].toString(); if (sub.empty()) return Value(0.0);
    int k = 0; for (size_t p = s.find(sub); p != std::string::npos; p = s.find(sub, p + sub.size())) k++;
    return Value((double)k);
}
VS_FN(string_delete) {
    std::string s = a[0].toString(); int i = a[1].ival() - 1, cnt = a[2].ival();
    if (i < 0 || i >= (int)s.size() || cnt <= 0) return Value::str(s);
    s.erase(i, cnt); return Value::str(s);
}
VS_FN(string_width) { return Value(momoTextWidth(g, a[0].toString())); }
VS_FN(string_height_ext) { return Value(momoTextHeight(g, a[0].toString(), a[1].num(), a[2].num())); }

// ------------------------------------------------------------------ archivos de texto (lectura: partidas y luego el juego)
struct TextFile { bool write = false; std::vector<std::string> lines; size_t line = 0, col = 0; std::string path; std::string out; };
static std::vector<std::unique_ptr<TextFile>> gTF;
static std::string findReadPath(Game& g, const std::string& name) {
    for (const std::string& p : {g.savePath(name), g.gameDir + "/" + name, name}) { std::ifstream f(p); if (f) return p; }
    return std::string();
}
VS_FN(file_text_open_read) {
    std::string p = findReadPath(g, a[0].toString());
    if (p.empty()) { g.warnOnce("file_text_open_read: no existe " + a[0].toString()); return Value(-1.0); }
    auto t = std::make_unique<TextFile>(); t->path = p;
    std::ifstream f(p, std::ios::binary); std::string l;
    while (std::getline(f, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); t->lines.push_back(l); }
    gTF.push_back(std::move(t)); return Value((double)(gTF.size() - 1));
}
VS_FN(file_text_open_write) {
    auto t = std::make_unique<TextFile>(); t->write = true; t->path = g.savePath(a[0].toString());
    gTF.push_back(std::move(t)); return Value((double)(gTF.size() - 1));
}
static TextFile* tf(const Value& v) { int i = v.ival(); return i >= 0 && i < (int)gTF.size() ? gTF[i].get() : nullptr; }
VS_FN(file_text_close) {
    TextFile* t = tf(a[0]); if (!t) return Value();
    // por bgio, como file_exists y file_delete: escribiendo aparte, una partida en un hueco vacio al arrancar (o borrado) "no existia"
    // hasta reiniciar el juego y RETRY llevaba a partida nueva. flush: al volver, la partida ya esta en la tarjeta
    if (t->write) { bgio::write(t->path, t->out); bgio::flush(); }
    gTF[a[0].ival()].reset(); return Value();
}
VS_FN(file_text_eof) { TextFile* t = tf(a[0]); return Value(!t || t->line >= t->lines.size() ? 1.0 : 0.0); }
VS_FN(file_text_readln) {
    TextFile* t = tf(a[0]); if (!t || t->line >= t->lines.size()) return Value::str("");
    std::string r = t->lines[t->line].substr(std::min(t->col, t->lines[t->line].size())); t->line++; t->col = 0;
    return Value::str(r + "\r\n");
}
VS_FN(file_text_read_string) {
    TextFile* t = tf(a[0]); if (!t || t->line >= t->lines.size()) return Value::str("");
    std::string r = t->lines[t->line].substr(std::min(t->col, t->lines[t->line].size())); t->col = t->lines[t->line].size();
    return Value::str(r);
}
VS_FN(file_text_write_string) { TextFile* t = tf(a[0]); if (t) t->out += a[1].toString(); return Value(); }

// ------------------------------------------------------------------ ds_list / ds_map / ds_queue / ds_grid
static std::vector<Value>* L(Game& g, const Value& v) { int i = v.ival(); return i >= 0 && i < (int)g.dsLists.size() ? g.dsLists[i].get() : nullptr; }
static std::map<std::string, Value>* M(Game& g, const Value& v) { int i = v.ival(); return i >= 0 && i < (int)g.dsMaps.size() ? g.dsMaps[i].get() : nullptr; }
// GMS reutiliza el indice libre mas bajo al crear una estructura; antes solo creciamos (pal_swap_set crea y destruye una lista en
// cada llamada: el vector crecia sin limite durante la partida). Al reutilizar un indice se borran las marcas de anidado viejas.
static std::map<std::pair<int, std::string>, char> gMapMark; static std::map<std::pair<int, int>, char> gListMark;
template <class V> static int dsSlot(V& vec) {
    for (size_t i = 0; i < vec.size(); i++) if (!vec[i]) { vec[i] = std::make_unique<typename V::value_type::element_type>(); return (int)i; }
    vec.push_back(std::make_unique<typename V::value_type::element_type>()); return (int)vec.size() - 1;
}
static int newList(Game& g) {
    int id = dsSlot(g.dsLists);
    gListMark.erase(gListMark.lower_bound({id, INT_MIN}), gListMark.lower_bound({id + 1, INT_MIN})); return id;
}
static int newMap(Game& g) {
    int id = dsSlot(g.dsMaps);
    gMapMark.erase(gMapMark.lower_bound({id, std::string()}), gMapMark.lower_bound({id + 1, std::string()})); return id;
}
VS_FN(ds_list_create) { return Value((double)newList(g)); }
VS_FN(ds_list_add) { auto* l = L(g, a[0]); if (l) for (int k = 1; k < n; k++) l->push_back(a[k]); return Value(); }
VS_FN(ds_list_clear) { auto* l = L(g, a[0]); if (l) l->clear(); return Value(); }
VS_FN(ds_list_copy) { auto* d = L(g, a[0]); auto* s = L(g, a[1]); if (d && s) *d = *s; return Value(); }
VS_FN(ds_list_delete) { auto* l = L(g, a[0]); int k = a[1].ival(); if (l && k >= 0 && k < (int)l->size()) l->erase(l->begin() + k); return Value(); }
static bool sameVal(const Value& x, const Value& y) {
    if (x.isStr() || y.isStr()) return x.isStr() && y.isStr() && x.sref() == y.sref();
    return x.num() == y.num();
}
VS_FN(ds_list_find_index) { auto* l = L(g, a[0]); if (l) for (size_t k = 0; k < l->size(); k++) if (sameVal((*l)[k], a[1])) return Value((double)k); return Value(-1.0); }
VS_FN(ds_list_replace) { auto* l = L(g, a[0]); int k = a[1].ival(); if (l && k >= 0 && k < (int)l->size()) (*l)[k] = a[2]; return Value(); }
// marcas de anidado (GMS: ds_map_add_list / ds_map_add_map / ds_list_mark_as_map): las usa json_encode (gMapMark/gListMark, arriba)
VS_FN(ds_list_mark_as_map) { gListMark[{a[0].ival(), a[1].ival()}] = 'm'; return Value(); }
VS_FN(ds_map_create) { return Value((double)newMap(g)); }
VS_FN(ds_map_add) { auto* m = M(g, a[0]); if (m) m->emplace(a[1].toString(), a[2]); return Value(); }
VS_FN(ds_map_add_list) { auto* m = M(g, a[0]); if (m && m->emplace(a[1].toString(), a[2]).second) gMapMark[{a[0].ival(), a[1].toString()}] = 'l'; return Value(); }
VS_FN(ds_map_add_map) { auto* m = M(g, a[0]); if (m && m->emplace(a[1].toString(), a[2]).second) gMapMark[{a[0].ival(), a[1].toString()}] = 'm'; return Value(); }
VS_FN(ds_map_clear) { auto* m = M(g, a[0]); if (m) m->clear(); return Value(); }
static std::vector<std::unique_ptr<std::deque<Value>>> gQ;
static std::deque<Value>* Q(const Value& v) { int i = v.ival(); return i >= 0 && i < (int)gQ.size() ? gQ[i].get() : nullptr; }
VS_FN(ds_queue_create) { gQ.push_back(std::make_unique<std::deque<Value>>()); return Value((double)(gQ.size() - 1)); }
VS_FN(ds_queue_destroy) { int i = a[0].ival(); if (i >= 0 && i < (int)gQ.size()) gQ[i].reset(); return Value(); }
VS_FN(ds_queue_clear) { auto* q = Q(a[0]); if (q) q->clear(); return Value(); }
VS_FN(ds_queue_enqueue) { auto* q = Q(a[0]); if (q) for (int k = 1; k < n; k++) q->push_back(a[k]); return Value(); }
VS_FN(ds_queue_dequeue) { auto* q = Q(a[0]); if (!q || q->empty()) return Value::undef(); Value v = q->front(); q->pop_front(); return v; }
VS_FN(ds_queue_empty) { auto* q = Q(a[0]); return Value(!q || q->empty() ? 1.0 : 0.0); }
VS_FN(ds_queue_size) { auto* q = Q(a[0]); return Value(q ? (double)q->size() : 0.0); }
struct Grid { int w = 0, h = 0; std::vector<Value> v; Value& at(int x, int y) { return v[(size_t)y * w + x]; } bool in(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; } };
static std::vector<std::unique_ptr<Grid>> gG;
static Grid* GR(const Value& v) { int i = v.ival(); return i >= 0 && i < (int)gG.size() ? gG[i].get() : nullptr; }
VS_FN(ds_grid_create) { auto gr = std::make_unique<Grid>(); gr->w = std::max(0, a[0].ival()); gr->h = std::max(0, a[1].ival()); gr->v.assign((size_t)gr->w * gr->h, Value(0.0)); int id = dsSlot(gG); gG[id] = std::move(gr); return Value((double)id); }
VS_FN(ds_grid_destroy) { int i = a[0].ival(); if (i >= 0 && i < (int)gG.size()) gG[i].reset(); return Value(); }
VS_FN(ds_grid_width) { auto* gr = GR(a[0]); return Value(gr ? (double)gr->w : 0.0); }
VS_FN(ds_grid_height) { auto* gr = GR(a[0]); return Value(gr ? (double)gr->h : 0.0); }
VS_FN(ds_grid_resize) {
    auto* gr = GR(a[0]); if (!gr) return Value();
    Grid n2; n2.w = std::max(0, a[1].ival()); n2.h = std::max(0, a[2].ival()); n2.v.assign((size_t)n2.w * n2.h, Value(0.0));
    for (int y = 0; y < std::min(gr->h, n2.h); y++) for (int x = 0; x < std::min(gr->w, n2.w); x++) n2.at(x, y) = gr->at(x, y);
    *gr = std::move(n2); return Value();
}
VS_FN(ds_grid_clear) { auto* gr = GR(a[0]); if (gr) for (auto& v : gr->v) v = a[1]; return Value(); }
// acceso directo para la ruta rapida de YYGML_ds_grid_get (yyc.cpp): misma celda que ds_grid_get, sin construir argumentos
const Value* momoGridCell(int id, int x, int y) { if (id < 0 || id >= (int)gG.size() || !gG[id]) return nullptr; Grid* g = gG[id].get(); return g->in(x, y) ? &g->at(x, y) : nullptr; }
VS_FN(ds_grid_get) { auto* gr = GR(a[0]); int x = a[1].ival(), y = a[2].ival(); return gr && gr->in(x, y) ? gr->at(x, y) : Value::undef(); }
VS_FN(ds_grid_set) { auto* gr = GR(a[0]); int x = a[1].ival(), y = a[2].ival(); if (gr && gr->in(x, y)) gr->at(x, y) = a[3]; return Value(); }
VS_FN(ds_grid_set_region) {
    auto* gr = GR(a[0]); if (!gr) return Value();
    int x1 = std::max(0, std::min(a[1].ival(), a[3].ival())), x2 = std::min(gr->w - 1, std::max(a[1].ival(), a[3].ival()));
    int y1 = std::max(0, std::min(a[2].ival(), a[4].ival())), y2 = std::min(gr->h - 1, std::max(a[2].ival(), a[4].ival()));
    for (int y = y1; y <= y2; y++) for (int x = x1; x <= x2; x++) gr->at(x, y) = a[5];
    return Value();
}
VS_FN(ds_grid_set_grid_region) {
    auto* d = GR(a[0]); auto* s = GR(a[1]); if (!d || !s) return Value();
    int x1 = a[2].ival(), y1 = a[3].ival(), x2 = a[4].ival(), y2 = a[5].ival(), xp = a[6].ival(), yp = a[7].ival();
    Grid tmp = *s;
    for (int y = std::min(y1, y2); y <= std::max(y1, y2); y++) for (int x = std::min(x1, x2); x <= std::max(x1, x2); x++) {
        int dx = xp + x - std::min(x1, x2), dy = yp + y - std::min(y1, y2);
        if (tmp.in(x, y) && d->in(dx, dy)) d->at(dx, dy) = tmp.at(x, y);
    }
    return Value();
}
VS_FN(ds_grid_copy) { auto* d = GR(a[0]); auto* s = GR(a[1]); if (d && s) *d = *s; return Value(); }
VS_FN(ds_grid_value_exists) {
    auto* gr = GR(a[0]); if (!gr) return Value(0.0);
    int x1 = std::max(0, std::min(a[1].ival(), a[3].ival())), x2 = std::min(gr->w - 1, std::max(a[1].ival(), a[3].ival()));
    int y1 = std::max(0, std::min(a[2].ival(), a[4].ival())), y2 = std::min(gr->h - 1, std::max(a[2].ival(), a[4].ival()));
    for (int y = y1; y <= y2; y++) for (int x = x1; x <= x2; x++) if (sameVal(gr->at(x, y), a[5])) return Value(1.0);
    return Value(0.0);
}
VS_FN(ds_grid_value_y) {
    auto* gr = GR(a[0]); if (!gr) return Value(-1.0);
    int x1 = std::max(0, std::min(a[1].ival(), a[3].ival())), x2 = std::min(gr->w - 1, std::max(a[1].ival(), a[3].ival()));
    int y1 = std::max(0, std::min(a[2].ival(), a[4].ival())), y2 = std::min(gr->h - 1, std::max(a[2].ival(), a[4].ival()));
    for (int y = y1; y <= y2; y++) for (int x = x1; x <= x2; x++) if (sameVal(gr->at(x, y), a[5])) return Value((double)y);
    return Value(-1.0);
}
static std::string jsonStr(const std::string& v) {
    std::string o = "\""; for (char ch : v) { if (ch == '"' || ch == '\\') { o += '\\'; o += ch; } else if (ch == '\n') o += "\\n"; else if (ch == '\r') o += "\\r"; else if (ch == '\t') o += "\\t"; else o += ch; } return o + "\"";
}
static std::string jsonNum(double d) { char b[64]; if (d == std::floor(d) && std::fabs(d) < 1e15) std::snprintf(b, sizeof b, "%.0f", d); else std::snprintf(b, sizeof b, "%.17g", d); return b; }
static std::string jsonVal(Game& g, const Value& v, char mark, int depth);
static std::string jsonMap(Game& g, int id, int depth) {
    auto* m = M(g, Value((double)id)); if (!m || depth > 64) return "{ }";
    std::string s = "{ "; bool first = true;
    for (auto& [k, v] : *m) {
        auto it = gMapMark.find({id, k});
        if (!first) s += ", "; first = false;
        s += jsonStr(k) + ": " + jsonVal(g, v, it == gMapMark.end() ? 0 : it->second, depth + 1);
    }
    return s + " }";
}
static std::string jsonList(Game& g, int id, int depth) {
    auto* l = L(g, Value((double)id)); if (!l || depth > 64) return "[ ]";
    std::string s = "[ "; for (size_t k = 0; k < l->size(); k++) {
        auto it = gListMark.find({id, (int)k}); if (k) s += ", ";
        s += jsonVal(g, (*l)[k], it == gListMark.end() ? 0 : it->second, depth + 1);
    }
    return s + " ]";
}
static std::string jsonVal(Game& g, const Value& v, char mark, int depth) {
    if (mark == 'l') return jsonList(g, v.ival(), depth);
    if (mark == 'm') return jsonMap(g, v.ival(), depth);
    if (v.isStr()) return jsonStr(v.sref());
    if (v.isUndef()) return "null";
    return jsonNum(v.num());
}
VS_FN(json_encode) { return Value::str(jsonMap(g, a[0].ival(), 0)); }
// json_decode: objetos -> ds_map, arrays -> ds_list (marcados como anidados); si la raiz no es objeto, se envuelve en "default"
struct JP { const std::string& s; size_t i = 0; void ws() { while (i < s.size() && (unsigned char)s[i] <= ' ') i++; } };
static bool jparse(Game& g, JP& p, Value& out, char& mark);
static bool jstring(JP& p, std::string& o) {
    if (p.i >= p.s.size() || p.s[p.i] != '"') return false; p.i++;
    while (p.i < p.s.size() && p.s[p.i] != '"') {
        char ch = p.s[p.i++];
        if (ch == '\\' && p.i < p.s.size()) {
            char e = p.s[p.i++];
            if (e == 'n') o += '\n'; else if (e == 't') o += '\t'; else if (e == 'r') o += '\r'; else if (e == 'b') o += '\b'; else if (e == 'f') o += '\f';
            else if (e == 'u' && p.i + 4 <= p.s.size()) { unsigned cp = (unsigned)std::strtoul(p.s.substr(p.i, 4).c_str(), nullptr, 16); p.i += 4;
                if (cp < 0x80) o += (char)cp; else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 63)); }
                else { o += (char)(0xE0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 63)); o += (char)(0x80 | (cp & 63)); } }
            else o += e;
        } else o += ch;
    }
    if (p.i >= p.s.size()) return false; p.i++; return true;
}
static bool jparse(Game& g, JP& p, Value& out, char& mark) {
    p.ws(); mark = 0; if (p.i >= p.s.size()) return false;
    char c = p.s[p.i];
    if (c == '{') {
        p.i++; int id = newMap(g);
        p.ws(); if (p.i < p.s.size() && p.s[p.i] == '}') { p.i++; out = Value((double)id); mark = 'm'; return true; }
        for (;;) {
            p.ws(); std::string k; if (!jstring(p, k)) return false; p.ws();
            if (p.i >= p.s.size() || p.s[p.i] != ':') return false; p.i++;
            Value v; char mk; if (!jparse(g, p, v, mk)) return false;
            (*g.dsMaps[id])[k] = v; if (mk) gMapMark[{id, k}] = mk;
            p.ws(); if (p.i < p.s.size() && p.s[p.i] == ',') { p.i++; continue; }
            if (p.i < p.s.size() && p.s[p.i] == '}') { p.i++; break; } return false;
        }
        out = Value((double)id); mark = 'm'; return true;
    }
    if (c == '[') {
        p.i++; int id = newList(g);
        p.ws(); if (p.i < p.s.size() && p.s[p.i] == ']') { p.i++; out = Value((double)id); mark = 'l'; return true; }
        for (;;) {
            Value v; char mk; if (!jparse(g, p, v, mk)) return false;
            g.dsLists[id]->push_back(v); if (mk == 'm') gListMark[{id, (int)g.dsLists[id]->size() - 1}] = 'm';
            p.ws(); if (p.i < p.s.size() && p.s[p.i] == ',') { p.i++; continue; }
            if (p.i < p.s.size() && p.s[p.i] == ']') { p.i++; break; } return false;
        }
        out = Value((double)id); mark = 'l'; return true;
    }
    if (c == '"') { std::string s2; if (!jstring(p, s2)) return false; out = Value::str(s2); return true; }
    if (!p.s.compare(p.i, 4, "true")) { p.i += 4; out = Value(1.0); return true; }
    if (!p.s.compare(p.i, 5, "false")) { p.i += 5; out = Value(0.0); return true; }
    if (!p.s.compare(p.i, 4, "null")) { p.i += 4; out = Value::undef(); return true; }
    char* e = nullptr; double d = std::strtod(p.s.c_str() + p.i, &e);
    if (e == p.s.c_str() + p.i) return false;
    p.i = e - p.s.c_str(); out = Value(d); return true;
}
VS_FN(json_decode) {
    std::string s = a[0].toString(); JP p{s}; Value v; char mk;
    if (!jparse(g, p, v, mk)) { g.warnOnce("json_decode: texto no valido"); return Value(-1.0); }
    if (mk == 'm') return v;
    int id = newMap(g);
    (*g.dsMaps[id])["default"] = v; if (mk) gMapMark[{id, "default"}] = mk;
    return Value((double)id);
}

// ------------------------------------------------------------------ instancias, colisiones y eventos
VS_FN(instance_activate_all) { for (auto& p : g.insts) p->active = true; g.byObjDirty = true; return Value(); }
VS_FN(instance_deactivate_all) { bool notme = a[0].truthy(); for (auto& p : g.insts) if (!(notme && p.get() == c.self)) p->active = false; g.byObjDirty = true; return Value(); }
VS_FN(instance_activate_object) { int t = a[0].ival(); for (auto& p : g.insts) if ((t >= 100000 && p->id == t) || (t >= 0 && t < (int)g.isA.size() && p->obj >= 0 && g.isA[p->obj][t])) p->active = true; g.byObjDirty = true; return Value(); }
// descarte rapido por distancia entre origenes (radio maximo de cada mascara, como la fase de colisiones): mismo resultado
static bool farApart(Game& g, const Instance* s, double sx, double sy, const Instance* i) {
    int ms = g.maskOf(s), mo = g.maskOf(i), n = (int)g.sprites.size();
    if (ms < 0 || ms >= n || mo < 0 || mo >= n) return false;
    double ss = std::fabs((double)s->xscale) > std::fabs((double)s->yscale) ? std::fabs((double)s->xscale) : std::fabs((double)s->yscale);
    double si = std::fabs((double)i->xscale) > std::fabs((double)i->yscale) ? std::fabs((double)i->xscale) : std::fabs((double)i->yscale);
    double R = g.sprites[ms].ext * ss + g.sprites[mo].ext * si;
    return std::fabs((double)i->x - sx) > R || std::fabs((double)i->y - sy) > R;
}
const void* placeGridGet(Game& g, int target); void placeGridQuery(const void* G, double l, double t, double r, double b, std::vector<int>& out);   // runtime.cpp
static Instance* placeFirst(Game& g, Ctx& c, double x, double y, double target) {
    Instance* s = c.self; if (!s) return nullptr;
    {   // muchas instancias del objetivo: rejilla espacial (mismo orden de recorrido y mismas pruebas; las que no estan en las
        // celdas de la caja no pueden chocar). Mismo resultado que recorrerlas todas.
        int t = (int)target;
        static const bool sinRejilla = std::getenv("VS_SINREJILLA") != nullptr;   // comparar
        if (!sinRejilla && t >= 0 && t < (int)g.d.objects.size()) {
            const void* G = placeGridGet(g, t);   // antes de mover a s
            if (G) {
                static std::vector<int> cand;
                double ox = s->x, oy = s->y; s->x = x; s->y = y; s->bbc.m = -2;
                double l, tp, r, b; g.bbox(s, l, tp, r, b);
                placeGridQuery(G, l, tp, r, b, cand);
                const auto& list = g.instancesOf(t);
                Instance* hit = nullptr;
                for (int k : cand) {
                    Instance* i = list[k];
                    if (!i->alive || i == s || !i->active || farApart(g, s, x, y, i)) continue;
                    if (g.instancesCollide(s, i)) { hit = i; break; }
                }
                s->x = ox; s->y = oy; s->bbc.m = -2;
                return hit;
            }
        }
    }
    double ox = s->x, oy = s->y; s->x = x; s->y = y; s->bbc.m = -2;
    Instance* hit = nullptr;
    g.eachTarget(target, c, [&](Instance* i) { if (i != s && i->active && !farApart(g, s, x, y, i) && g.instancesCollide(s, i)) { hit = i; return true; } return false; });
    s->x = ox; s->y = oy; s->bbc.m = -2;
    return hit;
}
// pruebas (PC): VS_LOGPM="F0 F1 [OBJETO]" anota las llamadas de place_meeting/instance_place del objeto (oPlayer) entre esos frames
static void logPlace(Game& g, Ctx& c, const char* fn, double x, double y, double t, Instance* hit) {
    static int f0 = -1, f1 = -1; static std::string ob = "oPlayer"; static bool rd = false;
    if (!rd) { rd = true; if (const char* e = std::getenv("VS_LOGPM")) { char b[64] = ""; if (std::sscanf(e, "%d %d %63s", &f0, &f1, b) >= 3) ob = b; } }
    if (f0 < 0 || g.frame < f0 || g.frame > f1 || !c.self || c.self->obj < 0) return;
    int ti = (int)t;
    if (ob == "*") { if (!hit || g.d.objects[hit->obj].name != "oPlayer") return; }   // "*": cualquiera que encuentre a oPlayer
    else if (g.d.objects[c.self->obj].name != ob) return;
    logf("[pm] f%d %s %s(%g, %g, %s) desde %g,%g -> %s%c", g.frame, g.d.objects[c.self->obj].name.c_str(), fn, x, y, ti >= 0 && ti < (int)g.d.objects.size() ? g.d.objects[ti].name.c_str() : "?",
         (double)c.self->x, (double)c.self->y, hit ? g.d.objects[hit->obj].name.c_str() : "-", 10);
}
// pruebas: VS_PMSTAT=1 (PC) o save/pmstat (Vita): llamadas, tamano de la lista y tiempo de place_meeting por objetivo, cada 1000 frames
// (un arreglo fijo y sin std::map/chrono: menos codigo nuevo, por el fallo de vita-elf-create)
static long gPmN[1024], gPmHit[1024], gPmLista[1024]; static double gPmUs[1024]; extern long gByObjRebuilds; double momoNowUs();
static void pmStatDump(Game& g) {
    logf("[pmstat] f%d reconstrucciones de listas por objeto: %.1f/frame (%d instancias)%c", g.frame, gByObjRebuilds / 1000.0, (int)g.insts.size(), 10); gByObjRebuilds = 0;
    for (int k = 0; k < 1024; k++) if (gPmN[k]) logf("[pmstat] f%d objetivo %s: %ld llamadas (%.1f/frame), %.0f%% choca, %.2f us/llamada, lista %.1f%c", g.frame,
        k < (int)g.d.objects.size() ? g.d.objects[k].name.c_str() : "otro", gPmN[k], gPmN[k] / 1000.0, 100.0 * gPmHit[k] / gPmN[k], gPmUs[k] / gPmN[k], (double)gPmLista[k] / gPmN[k], 10);
    for (int k = 0; k < 1024; k++) { gPmN[k] = gPmHit[k] = gPmLista[k] = 0; gPmUs[k] = 0; }
}
VS_FN(place_meeting) {
    static const bool st = std::getenv("VS_PMSTAT") != nullptr || std::ifstream(g.saveDir + "/pmstat").good();
    if (st) {
        double t0 = momoNowUs(); Instance* i = placeFirst(g, c, a[0].num(), a[1].num(), a[2].num()); double dt = momoNowUs() - t0;
        int t = (int)a[2].num(), k = t >= 0 && t < (int)g.d.objects.size() && t < 1023 ? t : 1023;
        gPmN[k]++; gPmHit[k] += i != nullptr; gPmUs[k] += dt; if (k < 1023) gPmLista[k] += (long)g.instancesOf(t).size();
        static int lf = -1; if (g.frame % 1000 == 0 && lf != g.frame) { lf = g.frame; pmStatDump(g); }
        return Value(i ? 1.0 : 0.0);
    }
    Instance* i = placeFirst(g, c, a[0].num(), a[1].num(), a[2].num()); logPlace(g, c, "place_meeting", a[0].num(), a[1].num(), a[2].num(), i); return Value(i ? 1.0 : 0.0); }
VS_FN(instance_place) { Instance* i = placeFirst(g, c, a[0].num(), a[1].num(), a[2].num()); logPlace(g, c, "instance_place", a[0].num(), a[1].num(), a[2].num(), i); return Value(i ? (double)i->id : NOONE); }
// collision_line: prueba los puntos k/steps del segmento, pero solo los que pueden caer en la caja [l,r]x[t,b] (fuera de ella
// pointInInstance da falso). El rango se calcula con un paso de margen a cada lado: mismo resultado que probarlos todos.
static bool lineHits(Game& g, Instance* i, double x1, double y1, double x2, double y2, int steps, double l, double t, double r, double b) {
    double k0 = 0, k1 = steps;
    auto clip = [&](double a, double d, double lo, double hi) {
        if (d == 0) return;
        double ta = (lo - a) / d * steps, tb = (hi - a) / d * steps; if (ta > tb) std::swap(ta, tb);
        k0 = std::max(k0, std::floor(ta) - 1); k1 = std::min(k1, std::ceil(tb) + 1);
    };
    clip(x1, x2 - x1, l, r); clip(y1, y2 - y1, t, b);
    if (!(k0 <= k1)) return false;
    for (int k = (int)k0, e = (int)k1; k <= e; k++) { double u = (double)k / steps; if (g.pointInInstance(i, x1 + (x2 - x1) * u, y1 + (y2 - y1) * u)) return true; }
    return false;
}
// Para quien repite collision_line con muchos segmentos dentro de una misma caja [l,r]x[t,b] sin que nada se mueva entretanto
// (atajos): las instancias del objetivo cuya caja toca esa zona, en el orden de collision_line (eachTarget), y la prueba de un
// segmento contra esa lista (las mismas pruebas que collision_line: caja y puntos del segmento). Mismo resultado: una instancia
// fuera de la zona no puede tocar ningun segmento contenido en ella.
void momoLineCandidates(Game& g, Ctx& c, double target, bool notme, double l, double t, double r, double b, std::vector<Instance*>& out) {
    out.clear();
    g.eachTarget(target, c, [&](Instance* i) {
        if (notme && i == c.self) return false;
        double il, it, ir, ib; g.bbox(i, il, it, ir, ib);
        if (!(r < il || l > ir || b < it || t > ib)) out.push_back(i);
        return false;
    });
}
double momoLineTest(Game& g, const std::vector<Instance*>& cand, double x1, double y1, double x2, double y2) {
    double len = std::hypot(x2 - x1, y2 - y1); int steps = std::max(1, (int)std::ceil(len));
    for (Instance* i : cand) {
        double l, t, r, b; g.bbox(i, l, t, r, b);
        if (std::max(x1, x2) < l || std::min(x1, x2) > r || std::max(y1, y2) < t || std::min(y1, y2) > b) continue;
        if (lineHits(g, i, x1, y1, x2, y2, steps, l, t, r, b)) return (double)i->id;
    }
    return NOONE;
}
VS_FN(collision_line) {
    double x1 = a[0].num(), y1 = a[1].num(), x2 = a[2].num(), y2 = a[3].num(); bool notme = a[6].truthy();
    double len = std::hypot(x2 - x1, y2 - y1); int steps = std::max(1, (int)std::ceil(len));
    int found = -1;
    {   // muchas instancias del objetivo: rejilla espacial con la caja del segmento (mismo orden y mismas pruebas que eachTarget)
        int t = (int)a[4].num();
        static const bool sinRejilla = std::getenv("VS_SINREJILLA") != nullptr;
        if (!sinRejilla && t >= 0 && t < (int)g.d.objects.size() && (double)t == a[4].num()) {
            if (const void* G = placeGridGet(g, t)) {
                static std::vector<int> cand;
                placeGridQuery(G, std::min(x1, x2), std::min(y1, y2), std::max(x1, x2), std::max(y1, y2), cand);
                const auto& list = g.instancesOf(t);
                for (int k : cand) {
                    Instance* i = list[k];
                    if (!i->alive || (notme && i == c.self)) continue;
                    double l, tp, r, b; g.bbox(i, l, tp, r, b);
                    if (std::max(x1, x2) < l || std::min(x1, x2) > r || std::max(y1, y2) < tp || std::min(y1, y2) > b) continue;
                    if (lineHits(g, i, x1, y1, x2, y2, steps, l, tp, r, b)) { found = i->id; break; }
                }
                return found >= 0 ? Value((double)found) : Value(NOONE);
            }
        }
    }
    g.eachTarget(a[4].num(), c, [&](Instance* i) {
        if (notme && i == c.self) return false;
        {   // descarte: ningun punto del segmento puede caer en la instancia si su caja no toca la del segmento (mismo resultado)
            double l, t, r, b; g.bbox(i, l, t, r, b);
            if (std::max(x1, x2) < l || std::min(x1, x2) > r || std::max(y1, y2) < t || std::min(y1, y2) > b) return false;
            if (lineHits(g, i, x1, y1, x2, y2, steps, l, t, r, b)) { found = i->id; return true; }
        }
        return false;
    });
    return found >= 0 ? Value((double)found) : Value(NOONE);
}
static void inherited(Game& g, Ctx& c) {
    if (g.evStack.empty() || !c.self) return;
    auto ev = g.evStack.back();
    for (int o = ev.owner >= 0 ? g.d.objects[ev.owner].parent : -1, guard = 0; o >= 0 && guard < 64; o = g.d.objects[o].parent, guard++)
        for (auto& e : g.d.objects[o].events)
            if (e.type == ev.type && e.sub == ev.sub && e.code >= 0) {
                g.evStack.push_back({o, ev.type, ev.sub}); g.call(e.code, c, nullptr, 0); g.evStack.pop_back();
                return;
            }
}
VS_FN(event_inherited) { inherited(g, c); return Value(); }
VS_FN(action_inherited) { inherited(g, c); return Value(); }
VS_FN(event_user) { if (c.self) g.fireEvent(c.self, EV_OTHER, 10 + a[0].ival(), c.other); return Value(); }
VS_FN(event_perform) { if (c.self) g.fireEvent(c.self, a[0].ival(), (uint32_t)a[1].ival(), c.other); return Value(); }
VS_FN(object_get_name) { int o = a[0].ival(); return Value::str(o >= 0 && o < (int)g.d.objects.size() ? g.d.objects[o].name : "<undefined>"); }
VS_FN(object_get_parent) { int o = a[0].ival(); return Value(o >= 0 && o < (int)g.d.objects.size() ? (double)g.d.objects[o].parent : -1.0); }
VS_FN(object_is_ancestor) { int o = a[0].ival(), p = a[1].ival(); return Value(o >= 0 && p >= 0 && o < (int)g.isA.size() && p < (int)g.isA.size() && o != p && g.isA[o][p] ? 1.0 : 0.0); }
VS_FN(asset_get_index) {
    std::string s = a[0].toString();
    for (size_t i = 0; i < g.d.objects.size(); i++) if (g.d.objects[i].name == s) return Value((double)i);
    for (size_t i = 0; i < g.d.sprites.size(); i++) if (g.d.sprites[i].name == s) return Value((double)i);
    for (size_t i = 0; i < g.d.rooms.size(); i++) if (g.d.rooms[i].name == s) return Value((double)i);
    for (size_t i = 0; i < g.d.sounds.size(); i++) if (g.d.sounds[i].name == s) return Value((double)i);
    for (size_t i = 0; i < g.d.backgrounds.size(); i++) if (g.d.backgrounds[i].name == s) return Value((double)i);
    for (size_t i = 0; i < g.d.scripts.size(); i++) if (g.d.scripts[i].name == s) return Value((double)i);
    return Value(-1.0);
}
VS_FN(room_exists) { int r = a[0].ival(); return Value(r >= 0 && r < (int)g.d.rooms.size() ? 1.0 : 0.0); }
VS_FN(room_get_name) { int r = a[0].ival(); return Value::str(r >= 0 && r < (int)g.d.rooms.size() ? g.d.rooms[r].name : ""); }
VS_FN(background_exists) { int b = a[0].ival(); return Value(b >= 0 && b < (int)g.backgrounds.size() ? 1.0 : 0.0); }
VS_FN(sprite_get_name) { int s = a[0].ival(); return Value::str(s >= 0 && s < (int)g.sprites.size() ? g.sprites[s].name : "<undefined>"); }
VS_FN(sprite_get_number) { int s = a[0].ival(); return Value(s >= 0 && s < (int)g.sprites.size() ? (double)g.sprites[s].frames.size() : 0.0); }
VS_FN(sprite_get_bbox_right) { int s = a[0].ival(); return Value(s >= 0 && s < (int)g.sprites.size() ? (double)g.sprites[s].br : 0.0); }
VS_FN(sprite_set_offset) { int s = a[0].ival(); if (s >= 0 && s < (int)g.sprites.size()) { g.sprites[s].ox = a[1].ival(); g.sprites[s].oy = a[2].ival(); } return Value(); }
VS_FN(sprite_duplicate) { int s = a[0].ival(); if (s < 0 || s >= (int)g.sprites.size()) return Value(-1.0); RSprite cp = g.sprites[s]; g.sprites.push_back(cp); return Value((double)(g.sprites.size() - 1)); }
VS_FN(sprite_create_from_surface) { stub(g, "sprite_create_from_surface"); return Value(-1.0); }
VS_FN(sprite_save) { stub(g, "sprite_save"); return Value(); }

// ------------------------------------------------------------------ dibujo
VS_FN(draw_set_colour) { g.drawColour = col(a[0]); return Value(); }
VS_FN(draw_set_alpha) { g.drawAlpha = a[0].num(); return Value(); }
VS_FN(draw_set_valign) { g.drawValign = a[0].ival(); return Value(); }
VS_FN(draw_set_colour_write_enable) { gfx::colorMask(a[0].truthy(), a[1].truthy(), a[2].truthy(), a[3].truthy()); return Value(); }
VS_FN(draw_clear) { gfx::clear(col(a[0])); return Value(); }
VS_FN(draw_clear_alpha) { gfx::clearAlpha(col(a[0]), (float)a[1].num()); return Value(); }
VS_FN(draw_line) { gfx::line((float)a[0].num(), (float)a[1].num(), (float)a[2].num(), (float)a[3].num(), g.drawColour, g.drawColour, (float)g.drawAlpha, 1); return Value(); }
static void solidTri(float x1, float y1, float x2, float y2, float x3, float y3, uint32_t c, float al) {
    float xy[8] = {x1, y1, x2, y2, x3, y3, x3, y3}, uv[8] = {0}; uint32_t cc[4] = {c, c, c, c};
    gfx::quad(-1, xy, uv, cc, al);
}
VS_FN(draw_rectangle) {
    float x1 = (float)a[0].num(), y1 = (float)a[1].num(), x2 = (float)a[2].num(), y2 = (float)a[3].num(); bool outline = a[4].truthy();
    uint32_t cc = g.drawColour; float al = (float)g.drawAlpha;
    if (outline) { gfx::line(x1, y1, x2, y1, cc, cc, al, 1); gfx::line(x2, y1, x2, y2, cc, cc, al, 1); gfx::line(x2, y2, x1, y2, cc, cc, al, 1); gfx::line(x1, y2, x1, y1, cc, cc, al, 1); }
    else { float xy[8] = {x1, y1, x2 + 1, y1, x2 + 1, y2 + 1, x1, y2 + 1}, uv[8] = {0}; uint32_t c4[4] = {cc, cc, cc, cc}; gfx::quad(-1, xy, uv, c4, al); }
    return Value();
}
VS_FN(draw_circle) {
    double x = a[0].num(), y = a[1].num(), r = a[2].num(); bool outline = a[3].truthy(); const int N = 24;
    // senos y cosenos de los N+1 angulos, una vez (los mismos valores: misma expresion k * 2 * M_PI / N; en la Vita eran ~38 us por circulo)
    static double cs[N + 1], sn[N + 1]; static bool init = false;
    if (!init) { for (int k = 0; k <= N; k++) { double t = k * 2 * M_PI / N; cs[k] = std::cos(t); sn[k] = std::sin(t); } init = true; }
    // relleno: los N triangulos en una sola llamada (antes un quad por triangulo, con uno degenerado: mismos triangulos y en el mismo
    // orden, los mismos pixeles, la mitad de vertices). Con el HUD reducido, por piezas como antes (el ancla se calcula por pieza).
    if (!outline && !gfx::hudGet().on) {
        {   // entero fuera de lo que se ve (luces lejanas sobre la superficie de oscuridad): no pinta nada
            static const bool sin = std::getenv("VS_SINRECORTE") != nullptr; double q[4], R = std::fabs(r) + 2;
            if (!sin && gfx::cameraRect(q) && (x + R < q[0] || x - R > q[2] || y + R < q[1] || y - R > q[3])) return Value();
        }
        float xy[N * 6]; uint32_t cc[N * 3]; float al[N * 3]; float fx = (float)x, fy = (float)y, fa = (float)g.drawAlpha;
        for (int k = 0; k < N; k++) {
            float* p = xy + k * 6;
            p[0] = fx; p[1] = fy; p[2] = (float)(x + r * cs[k]); p[3] = (float)(y + r * sn[k]); p[4] = (float)(x + r * cs[k + 1]); p[5] = (float)(y + r * sn[k + 1]);
            cc[k * 3] = cc[k * 3 + 1] = cc[k * 3 + 2] = g.drawColour; al[k * 3] = al[k * 3 + 1] = al[k * 3 + 2] = fa;
        }
        gfx::tris(-1, N * 3, xy, nullptr, cc, al);
        return Value();
    }
    for (int k = 0; k < N; k++) {
        float ax = (float)(x + r * cs[k]), ay = (float)(y + r * sn[k]), bx = (float)(x + r * cs[k + 1]), by = (float)(y + r * sn[k + 1]);
        if (outline) gfx::line(ax, ay, bx, by, g.drawColour, g.drawColour, (float)g.drawAlpha, 1);
        else solidTri((float)x, (float)y, ax, ay, bx, by, g.drawColour, (float)g.drawAlpha);
    }
    return Value();
}
VS_FN(draw_triangle) {
    float x1 = (float)a[0].num(), y1 = (float)a[1].num(), x2 = (float)a[2].num(), y2 = (float)a[3].num(), x3 = (float)a[4].num(), y3 = (float)a[5].num();
    if (a[6].truthy()) { gfx::line(x1, y1, x2, y2, g.drawColour, g.drawColour, (float)g.drawAlpha, 1); gfx::line(x2, y2, x3, y3, g.drawColour, g.drawColour, (float)g.drawAlpha, 1); gfx::line(x3, y3, x1, y1, g.drawColour, g.drawColour, (float)g.drawAlpha, 1); }
    else solidTri(x1, y1, x2, y2, x3, y3, g.drawColour, (float)g.drawAlpha);
    return Value();
}
VS_FN(draw_text) { uint32_t cc = g.drawColour; g.drawText(a[0].num(), a[1].num(), a[2].toString(), 1, 1, 0, cc, cc, cc, cc, g.drawAlpha, -1, -1); return Value(); }
VS_FN(draw_text_ext) { uint32_t cc = g.drawColour; g.drawText(a[0].num(), a[1].num(), a[2].toString(), 1, 1, 0, cc, cc, cc, cc, g.drawAlpha, a[3].num(), a[4].num()); return Value(); }
VS_FN(draw_text_ext_color) { g.drawText(a[0].num(), a[1].num(), a[2].toString(), 1, 1, 0, col(a[5]), col(a[6]), col(a[7]), col(a[8]), a[9].num(), a[3].num(), a[4].num()); return Value(); }
VS_FN(draw_sprite_stretched) {
    int s = a[0].ival(); if (s < 0 || s >= (int)g.sprites.size()) return Value();
    const RSprite& sp = g.sprites[s]; double xs = sp.w ? a[4].num() / sp.w : 1, ys = sp.h ? a[5].num() / sp.h : 1;
    g.drawSpriteFrame(s, a[1].num(), a[2].num() + sp.ox * xs, a[3].num() + sp.oy * ys, xs, ys, 0, 0xFFFFFF, g.drawAlpha); return Value();
}
VS_FN(draw_sprite_stretched_ext) {
    int s = a[0].ival(); if (s < 0 || s >= (int)g.sprites.size()) return Value();
    const RSprite& sp = g.sprites[s]; double xs = sp.w ? a[4].num() / sp.w : 1, ys = sp.h ? a[5].num() / sp.h : 1;
    g.drawSpriteFrame(s, a[1].num(), a[2].num() + sp.ox * xs, a[3].num() + sp.oy * ys, xs, ys, 0, col(a[6]), a[7].num()); return Value();
}
VS_FN(draw_sprite_tiled_ext) {
    int s = a[0].ival(); if (s < 0 || s >= (int)g.sprites.size()) return Value();
    const RSprite& sp = g.sprites[s]; double xs = a[4].num(), ys = a[5].num(), w = sp.w * xs, h = sp.h * ys; if (w <= 0 || h <= 0) return Value();
    double vx = g.views[0].xview, vy = g.views[0].yview, vw = g.views[0].enabled ? g.views[0].wview : g.roomW, vh = g.views[0].enabled ? g.views[0].hview : g.roomH;
    double x0 = a[2].num() - std::ceil((a[2].num() - vx) / w) * w, y0 = a[3].num() - std::ceil((a[3].num() - vy) / h) * h;
    for (double y = y0; y < vy + vh; y += h) for (double x = x0; x < vx + vw; x += w)
        g.drawSpriteFrame(s, a[1].num(), x + sp.ox * xs, y + sp.oy * ys, xs, ys, 0, col(a[6]), a[7].num());
    return Value();
}
// superficies: numero GMS (0, 1, ...) -> handle de gfx
static std::vector<int> gSurf;
int momoSurfHandle(int id) { return id >= 0 && id < (int)gSurf.size() ? gSurf[id] : 0; }
int momoSurfNew(int w, int h) {
    // GMS 1.4 (GR_Surface_Create del ejecutable de Mac): el numero sale de un contador que solo sube; un numero liberado NO se
    // reutiliza. Antes se reutilizaba el hueco mas bajo y en rmCity10 oDarknessFogFX liberaba con su numero viejo la superficie
    // nueva de oWater (en la Vita acababa en un fallo dentro de glTexImage2D).
    int hd = gfx::surfaceCreate(w, h); if (hd == -1) return -1;
    gSurf.push_back(hd); return (int)gSurf.size() - 1;
}
bool gpuDbgActive(); void gpuDbgMark(const char* what);   // runtime.cpp (save/gpudebug)
// la capa de luces (degradados suaves) a un cuarto de resolucion: hasta 2100 x 1300 con luces enormes, la GPU de la Vita no llegaba a 60
static int divLuz(Game& g, Instance* i) { static const bool sin = [&] { if (std::getenv("VS_LUZENTERA")) return true; FILE* f = std::fopen(g.savePath("luzentera").c_str(), "rb"); if (f) std::fclose(f); return f != nullptr; }();   /* save/luzentera: capa de luces completa */ return !sin && i && i->obj >= 0 && g.d.objects[i->obj].name == "obj_light_controller" ? 4 : 1; }
VS_FN(surface_create) {
    struct Dv { ~Dv() { gfx::gSurfDiv = 1; } } dv; gfx::gSurfDiv = divLuz(g, c.self);
    int id = momoSurfNew(a[0].ival(), a[1].ival());
    if (gpuDbgActive()) { char b[120]; std::snprintf(b, sizeof b, "surface_create %d x %d -> %d (gfx %d, fbos creados %d)", a[0].ival(), a[1].ival(), id, momoSurfHandle(id), gfx::gFbosCreated); gpuDbgMark(b); }
    return Value((double)id);
}
VS_FN(surface_free) {
    int id = a[0].ival(); int hd = momoSurfHandle(id); if (hd && id != g.appSurface) { gfx::surfaceFree(hd); gSurf[id] = 0; }
    if (gpuDbgActive()) { char b[120]; std::snprintf(b, sizeof b, "surface_free %d (gfx %d)", id, hd); gpuDbgMark(b); }
    return Value();
}
VS_FN(surface_exists) { int hd = momoSurfHandle(a[0].ival()); return Value(hd && gfx::surfaceExists(hd) ? 1.0 : 0.0); }
VS_FN(surface_set_target) { int hd = momoSurfHandle(a[0].ival()); return Value(hd && gfx::surfaceSetTarget(hd) ? 1.0 : 0.0); }
VS_FN(surface_reset_target) { gfx::surfaceResetTarget(); return Value(1.0); }
VS_FN(surface_getpixel) { int hd = momoSurfHandle(a[0].ival()); return Value(hd ? (double)gfx::surfaceGetPixel(hd, a[1].ival(), a[2].ival()) : 0.0); }
VS_FN(surface_get_width) { int w, h; return Value(gfx::surfaceSize(momoSurfHandle(a[0].ival()), w, h) ? (double)w : -1.0); }
VS_FN(surface_get_height) { int w, h; return Value(gfx::surfaceSize(momoSurfHandle(a[0].ival()), w, h) ? (double)h : -1.0); }
VS_FN(surface_resize) {
    struct Dv { ~Dv() { gfx::gSurfDiv = 1; } } dv; gfx::gSurfDiv = divLuz(g, c.self);
    int id = a[0].ival(), hd = momoSurfHandle(id); if (!hd) return Value();
    int nh = gfx::surfaceCreate(a[1].ival(), a[2].ival()); if (nh == -1) return Value();
    gfx::surfaceFree(hd); gSurf[id] = nh; return Value();
}
// cuadrilatero de una parte de la superficie (uv en pixeles) con escala y giro alrededor de (x, y)
static void surfQuad(int id, double l, double t, double w, double h, double x, double y, double xs, double ys, double rot, uint32_t col, double alpha) {
    int hd = momoSurfHandle(id); if (!hd) return;
    double r = rot * M_PI / 180.0, ca = std::cos(r), sa = std::sin(r);
    double px[4] = {0, w * xs, w * xs, 0}, py[4] = {0, 0, h * ys, h * ys};
    float xy[8], uv[8] = {(float)l, (float)t, (float)(l + w), (float)t, (float)(l + w), (float)(t + h), (float)l, (float)(t + h)};
    for (int k = 0; k < 4; k++) { xy[k * 2] = (float)(x + px[k] * ca + py[k] * sa); xy[k * 2 + 1] = (float)(y - px[k] * sa + py[k] * ca); }
    uint32_t cc[4] = {col, col, col, col};
    gfx::quad(hd, xy, uv, cc, (float)alpha);
}
static void surfWH(int id, double& w, double& h) { int iw = 0, ih = 0; gfx::surfaceSize(momoSurfHandle(id), iw, ih); w = iw; h = ih; }
VS_FN(draw_surface) { double w, h; surfWH(a[0].ival(), w, h); surfQuad(a[0].ival(), 0, 0, w, h, a[1].num(), a[2].num(), 1, 1, 0, 0xFFFFFF, g.drawAlpha); return Value(); }
// La capa de oscuridad de Aquatic mide 1100 x 1000 y en varios jefes la vista se aleja hasta 1920 x 1080: quedaba una franja sin
// oscurecer. Se rellena con el color del borde de la propia capa (esa fila o columna, estirada).
static void capaLuz(Game& g, Instance* i, int id, double w, double h, double x, double y, double rot) {
    static int lc = -2; if (lc == -2) { auto it = g.d.objByName.find("obj_light_controller"); lc = it == g.d.objByName.end() ? -1 : it->second; }
    if (lc < 0 || !i || i->obj != lc) return;
    const auto& v = g.views[0]; const double mas = rot != 0 ? 400 : 4, dx = v.xview + v.wview + mas - (x + w), dy = v.yview + v.hview + mas - (y + h);   // con la vista inclinada, margen de sobra
    const double a = rot * M_PI / 180.0, ca = std::cos(a), sa = std::sin(a);
    auto tira = [&](double l, double t, double tw, double th, double px, double py, double xs, double ys) { surfQuad(id, l, t, tw, th, x + px * ca + py * sa, y - px * sa + py * ca, xs, ys, rot, 0xFFFFFF, 1); };
    if (dx > 0) tira(w - 8, 0, 1, h, w, 0, dx, 1);
    if (dy > 0) tira(0, h - 8, w, 1, 0, h, 1, dy);
    if (dx > 0 && dy > 0) tira(w - 8, h - 8, 1, 1, w, h, dx, dy);
}
VS_FN(draw_surface_ext) { double w, h; surfWH(a[0].ival(), w, h); surfQuad(a[0].ival(), 0, 0, w, h, a[1].num(), a[2].num(), a[3].num(), a[4].num(), a[5].num(), col(a[6]), a[7].num()); capaLuz(g, c.self, a[0].ival(), w, h, a[1].num(), a[2].num(), a[5].num()); return Value(); }
VS_FN(draw_surface_stretched) { double w, h; surfWH(a[0].ival(), w, h); surfQuad(a[0].ival(), 0, 0, w, h, a[1].num(), a[2].num(), w ? a[3].num() / w : 1, h ? a[4].num() / h : 1, 0, 0xFFFFFF, g.drawAlpha); return Value(); }
VS_FN(draw_surface_part) { surfQuad(a[0].ival(), a[1].num(), a[2].num(), a[3].num(), a[4].num(), a[5].num(), a[6].num(), 1, 1, 0, 0xFFFFFF, g.drawAlpha); return Value(); }
VS_FN(draw_surface_part_ext) { surfQuad(a[0].ival(), a[1].num(), a[2].num(), a[3].num(), a[4].num(), a[5].num(), a[6].num(), a[7].num(), a[8].num(), 0, col(a[9]), a[10].num()); return Value(); }
VS_FN(application_surface_draw_enable) { g.appSurfaceDraw = a[0].truthy(); return Value(); }
// shaders: fuentes exportadas en <vsdata>/shaders/N.glv|glf (GLSL de escritorio; la Vita usara N.esv|esf)
static std::vector<int> gShProg; static bool gShLoaded = false;
static void loadShaders(Game& g) {
    if (gShLoaded) return; gShLoaded = true;
    // gfx::gShaderCacheDir = g.dataDir + "/shaders";   // DESACTIVADA: vglGetShaderBinary hacia caer el juego en la Vita (01-12)
    uint64_t tSh0 = (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    for (int k = 0; k < 64; k++) {
        #ifdef __vita__
        const char *ev = ".esv", *ef = ".esf";   // vitaGL: GLSL ES
#else
        const char *ev = ".glv", *ef = ".glf";   // PC: GLSL de escritorio
#endif
        std::ifstream v(g.dataDir + "/shaders/" + std::to_string(k) + ev), f(g.dataDir + "/shaders/" + std::to_string(k) + ef);
        if (!v || !f) break;
        std::stringstream sv, sf; sv << v.rdbuf(); sf << f.rdbuf();
        std::string fsrc = sf.str();
#ifdef __vita__
        // pal_swap compara cada pixel con la paleta con un umbral de 5e-8 (igualdad exacta). En mediump (media precision) la
        // textura y los colores de la paleta no redondean igual y solo algunos colores coincidian: personajes "manchados"
        // (gatos de rmChurch17). Con highp la comparacion es exacta, como en PC.
        if (fsrc.find("f_Colour0") != std::string::npos) { size_t q = fsrc.find("precision mediump float"); if (q != std::string::npos) fsrc.replace(q, 23, "precision highp float"); }
#endif
        std::string log; int id = gfx::shaderCreate(sv.str(), fsrc, log);
        if (id < 0) logf("[shader] %d no compila: %s\n", k, log.c_str());
        gShProg.push_back(id);
    }
    logf("[shader] %d shaders cargados en %lld ms\n", (int)gShProg.size(), (long long)(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() - (long long)tSh0));
}
// compilar los shaders al arrancar (antes del menu) y no en la primera sala: en la Vita son ~5 s (main_vita.cpp)
void momoPreloadShaders(Game& g) { loadShaders(g); }
static int shProg(Game& g, const Value& v) { loadShaders(g); int k = v.ival(); return k >= 0 && k < (int)gShProg.size() ? gShProg[k] : -1; }
VS_FN(shader_set) { gfx::shaderSet(shProg(g, a[0])); return Value(); }
VS_FN(shader_reset) { gfx::shaderSet(-1); return Value(); }
// ruta rapida de yyc.cpp: lo mismo que shader_get_uniform sin vector de argumentos
double momoShaderGetUniform(Game& g, const Value& sh, const std::string& name) { return (double)gfx::shaderUniform(shProg(g, sh), name); }
VS_FN(shader_get_uniform) { return Value((double)gfx::shaderUniform(shProg(g, a[0]), a[1].toString())); }
VS_FN(shader_set_uniform_f) { float v[4] = {0, 0, 0, 0}; int k = std::min(4, n - 1); for (int i = 0; i < k; i++) v[i] = (float)a[1 + i].num(); gfx::shaderUniformF(a[0].ival(), v, k); return Value(); }
VS_FN(shader_is_compiled) { return Value(shProg(g, a[0]) >= 0 ? 1.0 : 0.0); }

// ------------------------------------------------------------------ tiles
VS_FN(tile_delete) { int id = a[0].ival(); for (size_t i = 0; i < g.tiles.size(); i++) if (g.tiles[i].id == id) { g.tiles.erase(g.tiles.begin() + i); g.tileSig++; break; } return Value(); }
VS_FN(tile_get_ids) {   // GMS 1.4: array con los ids de todos los tiles de la sala (scr_world_swap los recorre; sin el array se colgaba)
    Value r = Value::newArr(); int k = 0;
    for (auto& t : g.tiles) r.set(0, k++, Value((double)t.id));
    return r;
}
VS_FN(tile_set_alpha) { int id = a[0].ival(); for (auto& t : g.tiles) if (t.id == id) t.alpha = a[1].num(); return Value(); }
VS_FN(tile_set_background) { int id = a[0].ival(); for (auto& t : g.tiles) if (t.id == id) { t.bg = a[1].ival(); g.tileSig++; } return Value(); }

// ------------------------------------------------------------------ audio (de momento sin streams ni posicion)
VS_FN(audio_get_name) { int s = a[0].ival(); return Value::str(s >= 0 && s < (int)g.d.sounds.size() ? g.d.sounds[s].name : ""); }
VS_FN(audio_listener_orientation) { return Value(); }

// ------------------------------------------------------------------ sistema, ventana, mando, Steam, extensiones
VS_FN(display_get_width) { return Value(960.0); }
VS_FN(display_get_height) { return Value(544.0); }
VS_FN(display_get_windows_vertex_buffer_method) { return Value(0.0); }
VS_FN(display_set_windows_vertex_buffer_method) { return Value(); }
VS_FN(window_center) { return Value(); }
VS_FN(window_get_cursor) { return Value(0.0); }
VS_FN(window_set_cursor) { return Value(); }
VS_FN(os_get_language) { return Value::str("en"); }
VS_FN(show_debug_message) { logf("[juego] %s\n", a[0].toString().c_str()); return Value(); }
VS_FN(show_debug_overlay) { return Value(); }
VS_FN(show_error) { logf("[juego] ERROR: %s\n", a[0].toString().c_str()); return Value(); }
VS_FN(show_message) { logf("[juego] mensaje: %s\n", a[0].toString().c_str()); return Value(); }
VS_FN(get_string) { return n > 1 ? a[1] : Value::str(""); }
VS_FN(get_string_async) { return Value(-1.0); }
VS_FN(external_define) { return Value(-1.0); }
VS_FN(external_call) { return Value(0.0); }
VS_FN(external_free) { return Value(); }
VS_FN(steam_is_overlay_enabled) { return Value(1.0); }   // sin esto oMain no da los logros por disponibles (casilla 293; logros.cpp)
VS_FN(steam_reset_all_stats_achievements) { return Value(); }
static int gpB(const Value& v) { int b = v.ival() - 32769; return (b >= 0 && b < 16) ? b : -1; }
VS_FN(gamepad_button_check_pressed) { int b = gpB(a[1]); return Value(a[0].ival() == 0 && b >= 0 && g.in.gpPressed[b] ? 1.0 : 0.0); }
VS_FN(gamepad_button_check_released) { int b = gpB(a[1]); return Value(a[0].ival() == 0 && b >= 0 && g.in.gpReleased[b] ? 1.0 : 0.0); }
VS_FN(gamepad_set_colour) { return Value(); }
VS_FN(gamepad_set_vibration) { return Value(); }
VS_FN(mouse_check_button_pressed) { return Value(0.0); }
void geomTouchObj(int obj); extern uint64_t gGeomEpoch;
// path_start(path, velocidad, al_final, absoluto) como CInstance::SetPath de GMS 1.4. En Momodora solo lo usa Edea (rmForest17):
// sin esto se quedaba quieta en su sitio (solo atacaba). El avance por paso esta en Game::adaptPath (runtime.cpp).
VS_FN(path_start) {
    Instance* i = c.self;
    if (!i || n < 4) return Value();
    int p = a[0].ival(); float sp = (float)a[1].num();
    i->path_index = p; i->path_speed = sp; i->path_endaction = a[2].ival(); i->path_scale = 1; i->path_orientation = 0;
    i->path_position = 0; i->path_positionprevious = 0;
    float x0, y0, s0, x1, y1, s1;
    if (!g.pathPos(p, 0, x0, y0, s0) || g.paths[p].len <= 0) { i->path_index = -1; return Value(); }
    g.pathPos(p, 1, x1, y1, s1);
    if (sp < 0) i->path_position = i->path_positionprevious = 1;
    if (a[3].truthy()) {   // absoluto: la instancia salta al punto del path
        i->path_xstart = x0; i->path_ystart = y0;
        float px, py, ps; g.pathPos(p, i->path_position, px, py, ps);
        i->x = px; i->y = py; gGeomEpoch++; geomTouchObj(i->obj);
    } else if (sp >= 0) { i->path_xstart = i->x; i->path_ystart = i->y; }
    else { i->path_xstart = i->x - (x1 - x0); i->path_ystart = i->y - (y1 - y0); }
    static int nlog = 0;
    if (nlog++ < 20) logf("[paths] path_start(%d, %g, %d, %d) %s en %.1f,%.1f%c", p, sp, i->path_endaction, (int)a[3].truthy(),
                          i->obj >= 0 ? g.d.objects[i->obj].name.c_str() : "?", i->x, i->y, 10);
    return Value();
}
VS_FN(path_end) { if (c.self) c.self->path_index = -1; return Value(); }

} // namespace vs

namespace vs {
static int roomPos(Game& g) { for (size_t i = 0; i < g.d.roomOrder.size(); i++) if (g.d.roomOrder[i] == g.room) return (int)i; return -1; }
VS_FN(room_goto_next) { int p = roomPos(g); if (p >= 0 && p + 1 < (int)g.d.roomOrder.size()) g.pendingRoom = g.d.roomOrder[p + 1]; return Value(); }
VS_FN(room_goto_previous) { int p = roomPos(g); if (p > 0) g.pendingRoom = g.d.roomOrder[p - 1]; return Value(); }
VS_FN(room_next) { int r = a[0].ival(); for (size_t i = 0; i + 1 < g.d.roomOrder.size(); i++) if (g.d.roomOrder[i] == r) return Value((double)g.d.roomOrder[i + 1]); return Value(-1.0); }
VS_FN(room_previous) { int r = a[0].ival(); for (size_t i = 1; i < g.d.roomOrder.size(); i++) if (g.d.roomOrder[i] == r) return Value((double)g.d.roomOrder[i - 1]); return Value(-1.0); }
} // namespace vs
