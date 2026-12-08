// Sistema de particulas GMS1 (subconjunto usado por Valdis Story).
#include "runtime.h"
#include "gfx.h"
#include <algorithm>

namespace vs {


static ParticleType* ptype(Game& g, const Value& v) { int i = v.ival(); return (i >= 0 && i < (int)g.partTypes.size() && g.partTypes[i]) ? g.partTypes[i].get() : nullptr; }
static ParticleSystem* psys(Game& g, const Value& v) { int i = v.ival(); return (i >= 0 && i < (int)g.partSystems.size() && g.partSystems[i] && g.partSystems[i]->alive) ? g.partSystems[i].get() : nullptr; }

static double rr(Game& g, double a, double b) { return a + g.random(b - a); }
static uint32_t mixc(uint32_t p, uint32_t q, double t) {
    if (((p ^ q) & 0xFFFFFF) == 0) return p & 0xFFFFFF;
    auto ch = [&](int sh) { return (uint32_t)(int)(((p >> sh) & 255) * (1 - t) + ((q >> sh) & 255) * t + 0.5) << sh; };
    return ch(0) | ch(8) | ch(16);
}

VS_FN(part_type_create) { g.partTypes.push_back(std::make_unique<ParticleType>()); return Value((double)(g.partTypes.size() - 1)); }
VS_FN(part_type_sprite) { if (auto* t = ptype(g, a[0])) { t->sprite = a[1].ival(); t->animate = a[2].truthy(); t->stretch = a[3].truthy(); t->randomFrame = a[4].truthy(); } return Value(); }
VS_FN(part_type_life) { if (auto* t = ptype(g, a[0])) { t->lifeMin = a[1].num(); t->lifeMax = a[2].num(); } return Value(); }
VS_FN(part_type_size) { if (auto* t = ptype(g, a[0])) { t->sizeMin = a[1].num(); t->sizeMax = a[2].num(); t->sizeIncr = a[3].num(); t->sizeWiggle = a[4].num(); } return Value(); }
VS_FN(part_type_scale) { if (auto* t = ptype(g, a[0])) { t->xscale = a[1].num(); t->yscale = a[2].num(); } return Value(); }
VS_FN(part_type_speed) { if (auto* t = ptype(g, a[0])) { t->speedMin = a[1].num(); t->speedMax = a[2].num(); t->speedIncr = a[3].num(); t->speedWiggle = a[4].num(); } return Value(); }
VS_FN(part_type_direction) { if (auto* t = ptype(g, a[0])) { t->dirMin = a[1].num(); t->dirMax = a[2].num(); t->dirIncr = a[3].num(); t->dirWiggle = a[4].num(); } return Value(); }
VS_FN(part_type_orientation) { if (auto* t = ptype(g, a[0])) { t->angMin = a[1].num(); t->angMax = a[2].num(); t->angIncr = a[3].num(); t->angWiggle = a[4].num(); t->angRelative = a[5].truthy(); } return Value(); }
VS_FN(part_type_gravity) { if (auto* t = ptype(g, a[0])) { t->grav = a[1].num(); t->gravDir = a[2].num(); } return Value(); }
VS_FN(part_type_color2) { if (auto* t = ptype(g, a[0])) { t->colorMode = 2; t->c[0] = (uint32_t)a[1].num(); t->c[1] = (uint32_t)a[2].num(); } return Value(); }
VS_FN(part_type_color3) { if (auto* t = ptype(g, a[0])) { t->colorMode = 3; t->c[0] = (uint32_t)a[1].num(); t->c[1] = (uint32_t)a[2].num(); t->c[2] = (uint32_t)a[3].num(); } return Value(); }
VS_FN(part_type_alpha2) { if (auto* t = ptype(g, a[0])) { t->alphaMode = 2; t->al[0] = a[1].num(); t->al[1] = a[2].num(); } return Value(); }
VS_FN(part_type_alpha3) { if (auto* t = ptype(g, a[0])) { t->alphaMode = 3; t->al[0] = a[1].num(); t->al[1] = a[2].num(); t->al[2] = a[3].num(); } return Value(); }

VS_FN(part_type_color1) { if (auto* t = ptype(g, a[0])) { t->colorMode = 1; t->c[0] = (uint32_t)a[1].num(); } return Value(); }
VS_FN(part_type_colour1) { return fn_part_type_color1(g, c, a, n); }
VS_FN(part_type_colour2) { return fn_part_type_color2(g, c, a, n); }
VS_FN(part_type_alpha1) { if (auto* t = ptype(g, a[0])) { t->alphaMode = 1; t->al[0] = a[1].num(); } return Value(); }
VS_FN(part_type_blend) { if (auto* t = ptype(g, a[0])) t->additive = a[1].truthy(); return Value(); }
VS_FN(part_type_clear) { if (auto* t = ptype(g, a[0])) *t = ParticleType(); return Value(); }
VS_FN(part_type_destroy) { int i = a[0].ival(); if (i >= 0 && i < (int)g.partTypes.size()) g.partTypes[i].reset(); return Value(); }
VS_FN(part_type_death) { if (auto* t = ptype(g, a[0])) { t->deathN = a[1].ival(); t->deathT = a[2].ival(); } return Value(); }
VS_FN(part_type_step) { if (auto* t = ptype(g, a[0])) { t->stepN = a[1].ival(); t->stepT = a[2].ival(); } return Value(); }
VS_FN(part_system_clear) { if (auto* s = psys(g, a[0])) { s->parts.clear(); s->ems.clear(); } return Value(); }
VS_FN(part_emitter_create) { auto* s = psys(g, a[0]); if (!s) return Value(-1.0); s->ems.emplace_back(); return Value((double)(s->ems.size() - 1)); }
static PartEmitter* pem(Game& g, Value* a) { auto* s = psys(g, a[0]); int k = a[1].ival(); return s && k >= 0 && k < (int)s->ems.size() ? &s->ems[k] : nullptr; }
VS_FN(part_emitter_destroy) { if (auto* e = pem(g, a)) e->alive = false; return Value(); }
VS_FN(part_emitter_region) { if (auto* e = pem(g, a)) { e->x0 = a[2].num(); e->x1 = a[3].num(); e->y0 = a[4].num(); e->y1 = a[5].num(); e->shape = a[6].ival(); e->distr = a[7].ival(); } return Value(); }
VS_FN(part_emitter_stream) { if (auto* e = pem(g, a)) { e->type = a[2].ival(); e->num = a[3].ival(); } return Value(); }
VS_FN(part_system_create) { g.partSystems.push_back(std::make_unique<ParticleSystem>()); return Value((double)(g.partSystems.size() - 1)); }
VS_FN(part_system_destroy) { if (auto* s = psys(g, a[0])) { s->alive = false; s->parts.clear(); } return Value(); }
VS_FN(part_system_exists) { return Value(psys(g, a[0]) ? 1.0 : 0.0); }
VS_FN(part_system_depth) { if (auto* s = psys(g, a[0])) s->depth = a[1].num(); return Value(); }
VS_FN(part_system_automatic_draw) { if (auto* s = psys(g, a[0])) s->autoDraw = a[1].truthy(); return Value(); }
VS_FN(part_system_drawit) { int k = a[0].ival(); if (psys(g, a[0])) g.drawParticleSystem((size_t)k); return Value(); }
VS_FN(part_particles_clear) { if (auto* s = psys(g, a[0])) s->parts.clear(); return Value(); }
VS_FN(part_particles_count) { auto* s = psys(g, a[0]); return Value(s ? (double)s->parts.size() : 0.0); }

// Recorte para la Vita: cuantas mas particulas vivas, menos se crean (un jefe llega a pedir 18000). VS_SINTOPE: todas
static int gVivas = 0;
static bool cabe() {
    static const bool sin = std::getenv("VS_SINTOPE") != nullptr; static unsigned n = 0;
    if (sin || gVivas < 1000) return true;
    return gVivas < 2600 && (++n & (gVivas < 1400 ? 1 : gVivas < 1900 ? 3 : 7)) == 0;
}
static void spawn(Game& g, ParticleSystem* s, int ti, double x, double y, int count, bool fixed, uint32_t col) {
    ParticleType* t = (ti >= 0 && ti < (int)g.partTypes.size()) ? g.partTypes[ti].get() : nullptr;
    if (!t || !s) return;
    for (int k = 0; k < count; k++) {
        if (!cabe()) continue;
        gVivas++;
        Particle p; p.type = (int16_t)ti; p.x = (float)x; p.y = (float)y;
        p.speed = rr(g, t->speedMin, t->speedMax); p.dir = rr(g, t->dirMin, t->dirMax);
        p.ang = rr(g, t->angMin, t->angMax); p.size = rr(g, t->sizeMin, t->sizeMax);
        p.maxLife = p.life = (float)std::max(1.0, std::round(rr(g, t->lifeMin, t->lifeMax)));
        int nf = (t->sprite >= 0 && t->sprite < (int)g.sprites.size()) ? (int)g.sprites[t->sprite].frames.size() : 1;
        p.frame = t->randomFrame ? (int)g.random(nf) : 0;
        p.fixedCol = fixed; p.col = fixed ? col : t->c[0];
        s->parts.push_back(p);
    }
}
VS_FN(part_particles_create) { spawn(g, psys(g, a[0]), a[3].ival(), a[1].num(), a[2].num(), a[4].ival(), false, 0); return Value(); }
VS_FN(part_particles_create_color) { spawn(g, psys(g, a[0]), a[3].ival(), a[1].num(), a[2].num(), a[5].ival(), true, (uint32_t)a[4].num() & 0xFFFFFF); return Value(); }

// VS_PARTLENTO: las cuentas de siempre, para comparar
static bool partLento() { static const bool b = std::getenv("VS_PARTLENTO") != nullptr; return b; }
static ParticleSystem* gSoloSistema = nullptr;   // part_system_update: avanza solo ese
void Game::updateParticles() {
    gVivas = 0; for (auto& s : partSystems) if (s && s->alive) gVivas += (int)s->parts.size();
    for (auto& sp : partSystems) {
        if (gSoloSistema && sp.get() != gSoloSistema) continue;
        if (!sp || !sp->alive) continue;
        for (auto& e : sp->ems) if (e.alive && e.type >= 0 && e.num) {
            int k = e.num > 0 ? e.num : (random(-e.num) < 1 ? 1 : 0);
            while (k-- > 0) spawn(*this, sp.get(), e.type, rr(*this, e.x0, e.x1), rr(*this, e.y0, e.y1), 1, false, 0);
        }
        struct Nueva { int t, n; double x, y; }; static std::vector<Nueva> nuevas; nuevas.clear();
        auto hija = [&](int nn, int tt, const Particle& p) { if (tt >= 0 && nn) { int k = nn > 0 ? nn : (random(-nn) < 1 ? 1 : 0); if (k) nuevas.push_back({tt, k, p.x, p.y}); } };
        auto& v = sp->parts; size_t w = 0; int ult = -1; ParticleType* ut = nullptr; bool simple = false; float dAng = 0, dSize = 0, dFr = 0, gx = 0, gy = 0; const bool lento = partLento();
        for (size_t i = 0; i < v.size(); i++) {
            Particle& p = v[i];
            if (p.type != ult) {
                ult = p.type; ut = (p.type >= 0 && p.type < (int)partTypes.size()) ? partTypes[p.type].get() : nullptr;
                if (ut) { simple = !lento && ut->speedIncr == 0 && ut->dirIncr == 0 && !(ut->deathN && ut->deathT >= 0) && !(ut->stepN && ut->stepT >= 0);
                    dAng = (float)ut->angIncr; dSize = (float)ut->sizeIncr; dFr = ut->animate ? 1.f : 0.f; gx = gy = 0;
                    if (ut->grav != 0) { double gr = ut->gravDir * M_PI / 180.0; gx = (float)(std::cos(gr) * ut->grav); gy = (float)(-std::sin(gr) * ut->grav); } }
            }
            ParticleType* t = ut;
            if (!t) continue;
            // va recta y no crea otras: lo mismo que abajo, sin volver a mirar el tipo (miles por frame en la intro)
            if (simple && p.recta) {
                __builtin_prefetch(&p + 5, 1);
                float l = p.life - 1; if (l <= 0) continue;
                p.life = l; p.vx += gx; p.vy += gy; p.x += p.vx; p.y += p.vy; p.ang += dAng; p.size = std::max(0.f, p.size + dSize); p.frame += dFr;
                if (w != i) v[w] = p;
                w++; continue;
            }
            if (--p.life <= 0) { hija(t->deathN, t->deathT, p); continue; }
            hija(t->stepN, t->stepT, p);
            // sin cambios de rumbo o velocidad propios basta guardar el vector: seno y coseno una sola vez (en la Vita ~5 us por particula)
            if (!lento && t->speedIncr == 0 && t->dirIncr == 0) {
                if (!p.recta) { p.recta = true; double r = p.dir * M_PI / 180.0; p.vx = p.speed == 0 ? 0.f : (float)(std::cos(r) * p.speed); p.vy = p.speed == 0 ? 0.f : (float)(-std::sin(r) * p.speed); }
                p.vx += gx; p.vy += gy; p.x += p.vx; p.y += p.vy; p.ang += dAng; p.size = std::max(0.f, p.size + dSize); p.frame += dFr;
                if (w != i) v[w] = p;
                w++; continue;
            }
            if (p.recta) { p.recta = false; p.speed = std::sqrt(p.vx * p.vx + p.vy * p.vy); if (p.speed > 0) p.dir = (float)(std::atan2(-p.vy, p.vx) * 180.0 / M_PI); }   // cambio el tipo: de vuelta a velocidad y rumbo
            double r = p.dir * M_PI / 180.0;
            double hx = std::cos(r) * p.speed, vy = -std::sin(r) * p.speed;
            if (t->grav != 0) { double gr = t->gravDir * M_PI / 180.0; hx += std::cos(gr) * t->grav; vy -= std::sin(gr) * t->grav; }
            p.speed = std::sqrt(hx * hx + vy * vy); if (hx != 0 || vy != 0) p.dir = std::atan2(-vy, hx) * 180.0 / M_PI;
            p.x += hx; p.y += vy;
            p.speed = (float)std::max(0.0, p.speed + t->speedIncr);
            p.dir += t->dirIncr; p.ang += t->angIncr; p.size = (float)std::max(0.0, p.size + t->sizeIncr);
            if (t->animate) p.frame += 1;
            v[w++] = p;
        }
        v.resize(w);
        for (auto& q : nuevas) spawn(*this, sp.get(), q.t, q.x, q.y, q.n, false, 0);
    }
}

bool Game::particleAutoDraw(size_t k, double& depth) const {
    if (k >= partSystems.size() || !partSystems[k] || !partSystems[k]->alive || !partSystems[k]->autoDraw) return false;
    depth = partSystems[k]->depth; return true;
}

void Game::drawParticleSystem(size_t k) {
    if (k >= partSystems.size() || !partSystems[k] || !partSystems[k]->alive) return;
    bool adit = false; struct Fin { bool& a; int m; ~Fin() { if (a) gfx::setBlend(m); } } fin{adit, blendMode};
    // ruta rapida: se descarta primero lo que no se ve y los quads se escriben directamente en el lote, de 64 en 64
    const auto& parts = partSystems[k]->parts; double cam[4]; const bool hayCam = gfx::cameraRect(cam); const bool rapido = !partLento() && !gfx::hudGet().on;
    const float c0 = hayCam ? (float)cam[0] - 2 : -1e9f, c1 = hayCam ? (float)cam[1] - 2 : -1e9f, c2 = hayCam ? (float)cam[2] + 2 : 1e9f, c3 = hayCam ? (float)cam[3] + 2 : 1e9f;
    // datos del tipo, una vez por tipo seguido
    int ult = -1; ParticleType* t = nullptr; const RSprite* rs = nullptr; int nf = 0; float txs = 1, tys = 1, a0 = 1, a1 = 1, a2 = 1;
    // Se juntan por modo (normales y luego aditivas) y pagina de textura, y se envian al final: las imagenes de un mismo efecto
    // estan repartidas en varias paginas y cada cambio cortaba el lote (850 envios por frame y ~30 us cada uno en la Vita)
    struct Monton { int clave, tex; std::vector<gfx::Vert> v; }; static std::vector<std::unique_ptr<Monton>> montones; Monton* mt = nullptr;
    for (auto& p : parts) {
        if (p.type != ult) {
            ult = p.type; t = (p.type >= 0 && p.type < (int)partTypes.size()) ? partTypes[p.type].get() : nullptr; rs = nullptr;
            if (t && t->sprite >= 0 && t->sprite < (int)sprites.size() && !sprites[t->sprite].frames.empty()) rs = &sprites[t->sprite];
            if (rs) { nf = (int)rs->frames.size(); txs = (float)t->xscale; tys = (float)t->yscale; a0 = (float)t->al[0]; a1 = (float)t->al[1]; a2 = (float)t->al[2]; }
        }
        if (!t || t->sprite < 0) continue;
        if (rapido && rs) {
            __builtin_prefetch(&p + 5);
            float edad = t->alphaMode >= 2 || t->stretch || (!p.fixedCol && t->colorMode >= 2) ? 1.f - p.life / p.maxLife : 0.f;
            int fi = 0; if (nf > 1) { fi = (int)std::floor(t->stretch ? edad * nf : p.frame) % nf; if (fi < 0) fi += nf; }
            const SFrame* f = &rs->frames[fi];
            float xs = p.size * txs, ys = p.size * tys, lx = (float)(f->tx - rs->ox), ly = (float)(f->ty - rs->oy);
            float X0 = lx * xs, X1 = (lx + f->sw) * xs, Y0 = ly * ys, Y1 = (ly + f->sh) * ys, e[8];
            if (t->angRelative || p.ang != 0) {
                float R = std::max(std::fabs(X0), std::fabs(X1)) + std::max(std::fabs(Y0), std::fabs(Y1));
                if (p.x + R < c0 || p.x - R > c2 || p.y + R < c1 || p.y - R > c3) continue;
                float ca, sa, v2;
                if (p.recta && t->angRelative && p.ang == 0 && (v2 = p.vx * p.vx + p.vy * p.vy) > 0) { float q = 1.f / std::sqrt(v2); ca = p.vx * q; sa = -p.vy * q; }   // el rumbo ya es el vector
                else {
                    double g0 = p.ang; if (t->angRelative) g0 += p.recta && (p.vx != 0 || p.vy != 0) ? std::atan2(-p.vy, p.vx) * 180.0 / M_PI : p.dir;
                    float g1 = (float)(g0 * M_PI / 180.0); ca = std::cos(g1); sa = std::sin(g1);
                }
                auto P = [&](int q, float px, float py) { e[q] = p.x + px * ca + py * sa; e[q + 1] = p.y - px * sa + py * ca; };
                P(0, X0, Y0); P(2, X1, Y0); P(4, X1, Y1); P(6, X0, Y1);
            } else {
                X0 += p.x; X1 += p.x; Y0 += p.y; Y1 += p.y;
                if ((X0 < c0 && X1 < c0) || (X0 > c2 && X1 > c2) || (Y0 < c1 && Y1 < c1) || (Y0 > c3 && Y1 > c3)) continue;
                e[0] = e[6] = X0; e[2] = e[4] = X1; e[1] = e[3] = Y0; e[5] = e[7] = Y1;
            }
            float al = a0;
            if (t->alphaMode == 2) al = a0 + (a1 - a0) * edad; else if (t->alphaMode == 3) al = edad < 0.5f ? a0 + (a1 - a0) * edad * 2 : a1 + (a2 - a1) * (edad - 0.5f) * 2;
            if (gfx::sinEfecto(al)) continue;
            uint32_t col = p.col;
            if (!p.fixedCol) { if (t->colorMode == 2) col = mixc(t->c[0], t->c[1], edad); else if (t->colorMode == 3) col = edad < 0.5f ? mixc(t->c[0], t->c[1], edad * 2) : mixc(t->c[1], t->c[2], (edad - 0.5f) * 2); }
            const int clave = f->tex * 2 + (t->additive ? 1 : 0);
            if (!mt || mt->clave != clave) {
                mt = nullptr; for (auto& m : montones) if (m->clave == clave) { mt = m.get(); break; }
                if (!mt) { montones.push_back(std::make_unique<Monton>()); mt = montones.back().get(); mt->clave = clave; mt->tex = f->tex; }
            }
            const uint32_t c = (col & 0xFFFFFF) | (uint32_t)(std::max(0.f, std::min(1.f, al)) * 255 + 0.5f) << 24;
            const float u0 = f->sx, v0 = f->sy, u1 = f->sx + f->sw, v1 = f->sy + f->sh;   // en pixeles: se escalan al enviar
            size_t n0 = mt->v.size(); mt->v.resize(n0 + 4); gfx::Vert* q = &mt->v[n0];
            q[0] = {e[0], e[1], u0, v0, c}; q[1] = {e[2], e[3], u1, v0, c}; q[2] = {e[4], e[5], u1, v1, c}; q[3] = {e[6], e[7], u0, v1, c};
            continue;
        }
        double age = 1.0 - p.life / p.maxLife; // 0..1
        uint32_t col = p.col;
        if (!p.fixedCol) {
            if (t->colorMode == 2) col = mixc(t->c[0], t->c[1], age);
            else if (t->colorMode == 3) col = age < 0.5 ? mixc(t->c[0], t->c[1], age * 2) : mixc(t->c[1], t->c[2], (age - 0.5) * 2);
        }
        double al = t->al[0];
        if (t->alphaMode == 2) al = t->al[0] + (t->al[1] - t->al[0]) * age;
        else if (t->alphaMode == 3) al = age < 0.5 ? t->al[0] + (t->al[1] - t->al[0]) * age * 2 : t->al[1] + (t->al[2] - t->al[1]) * (age - 0.5) * 2;
        double frame = p.frame;
        if (t->stretch) { int nf = (int)sprites[t->sprite].frames.size(); frame = age * nf; }
        double ang = p.ang + (t->angRelative ? p.dir : 0);
        if (t->additive != adit) { adit = t->additive; gfx::setBlend(adit ? 1 : blendMode); }
        drawSpriteFrame(t->sprite, frame, p.x, p.y, p.size * t->xscale, p.size * t->yscale, ang, col & 0xFFFFFF, al);
    }
    for (int ad = 0; ad < 2; ad++) for (auto& m : montones) {
        if ((m->clave & 1) != ad || m->v.empty()) continue;
        if ((bool)ad != adit) { adit = ad; gfx::setBlend(adit ? 1 : blendMode); }
        for (size_t q = 0; q < m->v.size(); ) {
            int n = (int)std::min<size_t>(512, (m->v.size() - q) / 4); float iw = 0, ih = 0; gfx::Vert* o = gfx::quadsAbrir(m->tex, n, iw, ih);
            for (int k = 0; k < n; k++, q += 4) {
                gfx::Vert* z = &m->v[q];
                if (!o) { float e[8], uv[8]; for (int w = 0; w < 4; w++) { e[w * 2] = z[w].x; e[w * 2 + 1] = z[w].y; uv[w * 2] = z[w].u; uv[w * 2 + 1] = z[w].v; } uint32_t c = z->c & 0xFFFFFF, c4[4] = {c, c, c, c}; gfx::quad(m->tex, e, uv, c4, (z->c >> 24) / 255.f); continue; }
                for (int w = 0; w < 4; w++) { z[w].u *= iw; z[w].v *= ih; }
                o[0] = z[0]; o[1] = z[1]; o[2] = z[2]; o[3] = z[0]; o[4] = z[2]; o[5] = z[3]; o += 6;
            }
            if (o) gfx::quadsCerrar(0);
        }
        m->v.clear();
    }
}

VS_FN(part_system_update) { if (auto* s = psys(g, a[0])) { gSoloSistema = s; g.updateParticles(); gSoloSistema = nullptr; } return Value(); }

} // namespace vs
