#include <map>
// Modos de prueba de rendimiento (archivos en la carpeta save/; no afectan al juego normal si no existen):
//   tour.txt   recorrido: primera linea "FRAMES n" (opcional, 360 por defecto) y luego una sala por linea. Cuando se
//              llega a una sala de juego, salta a cada sala de la lista y se queda n frames. Al salir de cada una
//              escribe una linea [recorrido] con fps, peor frame, frames de mas de 16,7 ms e instancias.
//   stress.txt estres: "SALA CADA_FRAMES CUANTOS MAXIMO OBJ1 [OBJ2 ...]". En SALA crea CUANTOS enemigos cada
//              CADA_FRAMES frames junto al jugador (alternando los objetos) hasta MAXIMO, y por cada tanda escribe una
//              linea [estres] con el coste medido.
//   monkey     botones al azar en las salas de juego (prueba de estabilidad de cada personaje)
//   unlockchars  personajes desbloqueados en la seleccion (global.unlock_char = 1 en cada frame)
//   bossrush.txt  Boss Rush de prueba: "SALA FRAMES JEFE1 JEFE2 ...". Va a SALA y saca los jefes de uno en uno
//              (FRAMES frames cada uno, con monkey y godmode tiene combate real). Linea [jefe] por cada uno: coste,
//              frames perdidos, instancias, si sigue vivo y avisos nuevos.
//   godmode    el jugador no muere en combate: hp a 999999 en cada frame (un foso si puede matarlo; el
//              recorrido sigue en la sala siguiente). OJO: el autoguardado puede guardar ese hp: restaurar las partidas. (Reiniciar tambien el contador "death"
//              dejaba al jugador atrapado en un bucle de golpes que repetia un sonido sin parar.)
#include "debugtour.h"
#include "runtime.h"
#include "gfx.h"
#include "yyc.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <cstdlib>
#include <dirent.h>

namespace vs {
extern long gWarnCount;   // vm.cpp: avisos distintos emitidos
extern bool gMomoDraw;    // fn_draw.cpp: Momodora (ruta mixta)
void geomTouchObj(int obj); extern uint64_t gGeomEpoch;   // runtime.cpp

extern int gTextoFuente; extern double gTextoMult;
std::string gVerInstObj;   // save/verinst_XX: objeto cuyas instancias se anotan
std::string gLogColObj;   // objeto cuyas colisiones se anotan (runtime.cpp)
namespace {
struct Stats {
    int frames = 0, over = 0, maxInst = 0;
    double cpuSum = 0, cpuMax = 0, stepSum = 0, stepMax = 0, drawSum = 0, drawMax = 0, frameMax = 0, entryMax = 0, wallSum = 0;
    void add(double step, double draw, double frame, int inst, bool entry) {
        double cpu = step + draw;
        if (entry) { entryMax = std::max(entryMax, std::max(cpu, frame)); return; }
        frames++; wallSum += frame; cpuSum += cpu; stepSum += step; drawSum += draw;
        cpuMax = std::max(cpuMax, cpu); stepMax = std::max(stepMax, step); drawMax = std::max(drawMax, draw);
        frameMax = std::max(frameMax, frame);
        if (frame > 17.5) over++;   // un frame de vsync son 16,7 ms; >17,5 = se perdio al menos un refresco
        maxInst = std::max(maxInst, inst);
    }
};
const int kEntryFrames = 20;   // los primeros frames de cada sala/tanda se cuentan aparte (carga)

int gPlaceOnRoom = -1, gPlaceAt = 0;   // Momodora: tras un salto de sala (menu o recorrido), colocar a Kaho en una entrada
bool gGod = false; bool gMonkey = false; bool gUnlockChars = false; int gVarUnlockChar = -1; int gVarHp = -1, gVarHpMax = -1, gVarDeath = -1, gObjPlayer = -1;
// recorrido
std::vector<std::string> gTour; int gTourFrames = 360; int gTourIdx = -1; int gTourAt = 0; Stats gTourSt; bool gTourOn = false;
// estres
struct StressCfg { std::string room; int every = 300, add = 2, max = 60; std::vector<int> objs; } gStress; bool gStressOn = false;
int gStressCount = 0, gStressAt = -1, gStressNext = 0; Stats gStressSt; uint32_t gRand = 12345;

bool isMenuRoom(const std::string& n) {
    if (gMomoDraw) {   // Momodora: menus, intro, creditos y salas de prueba o descartadas
        static const char* mm[] = {"rmInit", "rmMenu", "rmIntro", "rmCellsTest", "rmDev01", "rmDev02"};
        for (const char* m : mm) if (n == m) return true;
        return n.compare(0, 6, "rmTest") == 0 || n.compare(0, 11, "rmStaffRoll") == 0 || n.find("_OLD") != std::string::npos
            || (n.size() > 3 && n.compare(n.size() - 3, 3, "Old") == 0) || n.find("Debug") != std::string::npos;
    }
    static const char* menus[] = {"start_game", "status_room", "control_room", "store_room", "spell_room", "eqp_room", "profile_room",
                                  "lore_room", "char_room", "death_room", "after_life", "attract_room", "ship_room", "ending_room", "end_demo"};
    for (const char* m : menus) if (n == m) return true;
    return false;
}
int roomByName(Game& g, const std::string& n) { for (size_t r = 0; r < g.d.rooms.size(); r++) if (g.d.rooms[r].name == n) return (int)r; return -1; }
int objByName(Game& g, const std::string& n) { for (size_t o = 0; o < g.d.objects.size(); o++) if (g.d.objects[o].name == n) return (int)o; return -1; }
int varByName(Game& g, const char* n) { for (size_t v = 0; v < g.d.varNames.size(); v++) if (g.d.varNames[v] == n) return (int)v; return -1; }
bool fileExists(const std::string& p) { if (FILE* f = std::fopen(p.c_str(), "r")) { std::fclose(f); return true; } return false; }
// Archivos de prueba en save/: vale el nombre exacto ("godmode", "keys.txt") o con un sufijo "_loquesea" antes de la
// extension ("godmode_0815", "keys_0815.txt"). vita-agent no deja volver a crear un archivo en una ruta de la que antes
// movio otro (la subida dice "completa" pero el archivo no aparece): cada prueba sube los suyos con nombres nuevos.
std::vector<std::string> gSaveList; std::string gSaveListDir;
std::string testPath(const std::string& dir, const std::string& base) {
    if (fileExists(dir + "/" + base)) return dir + "/" + base;
    if (gSaveListDir != dir) {
        gSaveListDir = dir; gSaveList.clear();
        if (DIR* d = opendir(dir.c_str())) { while (dirent* e = readdir(d)) gSaveList.push_back(e->d_name); closedir(d); }
        std::sort(gSaveList.begin(), gSaveList.end());
    }
    size_t dot = base.rfind('.'); std::string stem = base.substr(0, dot), ext = dot == std::string::npos ? "" : base.substr(dot);
    for (auto it = gSaveList.rbegin(); it != gSaveList.rend(); ++it) {   // el mas reciente por nombre
        const std::string& n = *it;
        // "_off_" / "_old_": archivos apagados a proposito (renombrados) o restos de subidas: no cuentan como activos
        if (n.find("_off_") != std::string::npos || n.find("_old_") != std::string::npos) continue;
        if (ext.empty() && n.find('.') != std::string::npos) continue;   // "gpudebug" no es "gpudebug_0125.log"
        if (n.size() > stem.size() + 1 + ext.size() && n.compare(0, stem.size() + 1, stem + "_") == 0 &&
            n.compare(n.size() - ext.size(), ext.size(), ext) == 0) return dir + "/" + n;
    }
    return "";
}
bool testExists(const std::string& dir, const std::string& base) {
#ifdef VS_PUBLICO   // version publicada: ninguna prueba por archivo da ventajas (modo dios, mana infinito, desbloqueos, recorridos)
    for (const char* k : {"godmode", "infmana", "unlockchars", "monkey", "monkeypausa", "bossrush_auto"}) if (base == k) return false;
#endif
    return !testPath(dir, base).empty();
}
}  // namespace (reabierto abajo)
bool testFileExists(const std::string& dir, const std::string& base) { return testExists(dir, base); }
std::string testFilePath(const std::string& dir, const std::string& base) { return testPath(dir, base); }
bool isMenuRoomPub(const std::string& n) { return isMenuRoom(n); }   // bossrush.cpp (modo Nivel 1)
namespace {

void logStats(const char* tag, const std::string& what, const Stats& s) {
    if (s.frames == 0) { logf("%s %s: sin frames medidos\n", tag, what.c_str()); return; }
    double cpu = s.cpuSum / s.frames;
    const char* lim = s.over == 0 ? "[OK]" : (s.stepSum > s.drawSum ? "[CPU-bound]" : "[CPU-bound dibujo]");
    double steps = s.wallSum > 0 ? s.frames * 1000.0 / s.wallSum : 0;   // pasos de logica por segundo (60 = velocidad normal)
    logf("%s %s %s | %.0f pasos/s | %d frames, %d perdidos (%.1f%%) | cpu media %.1f ms, max %.1f | logica %.1f/%.1f | dibujo %.1f/%.1f | peor frame %.1f ms | entrada %.0f ms | instancias %d\n",
         tag, lim, what.c_str(), steps, s.frames, s.over, 100.0 * s.over / s.frames, cpu, s.cpuMax, s.stepSum / s.frames, s.stepMax,
         s.drawSum / s.frames, s.drawMax, s.frameMax, s.entryMax, s.maxInst);
}

// Monkey: botones al azar (moverse, saltar, atacar, magia, bloquear) para ejercitar el codigo de cada personaje en
// todas las salas. Nunca pausa ni mapa. Mando: botones 0 salto, 1 bloqueo, 2 ataque, 3 ataque 2, 7 magia, 14/15
// izquierda/derecha; teclado (PC): flechas, D, A, S, W.
struct Monkey { int dir = 0, dirLeft = 0; int hold[8] = {}; } gMk;
uint32_t mkRand() { gRand = gRand * 1103515245u + 12345u; return gRand >> 16; }
void monkeyStep(Game& g) {
    auto& in = g.in;
    if (gMk.dirLeft-- <= 0) { gMk.dir = (int)(mkRand() % 3) - 1; gMk.dirLeft = 30 + (int)(mkRand() % 90); }
    const int btn[5] = {0, 1, 2, 3, 7}; const int key[5] = {38, 65, 68, 87, 83};
    const int chance[5] = {40, 120, 8, 30, 90};   // 1 de cada N frames empieza a pulsarlo
    for (int k = 0; k < 5; k++) {
        if (gMk.hold[k] > 0) gMk.hold[k]--;
        else if (mkRand() % chance[k] == 0) gMk.hold[k] = 2 + (int)(mkRand() % (k == 1 ? 40 : 8));
    }
    // magia + bloqueo a la vez abre el menu de hechizos (general_control Step): nunca juntos
    if (gMk.hold[1] > 0 && gMk.hold[4] > 0) gMk.hold[4] = 0;
    auto setKey = [&](int kc, bool on) { in.down[kc] = on; in.pressed[kc] = on && !in.prev[kc]; in.released[kc] = !on && in.prev[kc]; };
    for (int k = 0; k < 5; k++) { in.gpBtn[btn[k]] = gMk.hold[k] > 0; setKey(key[k], gMk.hold[k] > 0); }
    in.gpBtn[14] = gMk.dir < 0; in.gpBtn[15] = gMk.dir > 0; in.gpAxis[0] = (float)gMk.dir;
    setKey(37, gMk.dir < 0); setKey(39, gMk.dir > 0);
}

// ---- Teclas programadas (save/keys.txt), lo mismo que --key / --onroom del PC pero en cualquier plataforma.
// Codigo 256+N = boton N del mando (265 = Start).
// Lineas: "at FRAME TECLA" o "onroom SALA RETRASO TECLA" (codigos de tecla de GMS: 68 = D, 39 = derecha, 13 = Enter).
// Cada linea se dispara una sola vez (onroom: RETRASO frames despues de entrar en SALA).
struct KeyEv { bool onroom = false, pos = false, crear = false; int obj = -1; int room = -1, at = 0, key = 0, x = 0, y = 0; bool done = false; };
std::vector<KeyEv> gKeys; int gKeyHold[288] = {}; int gKeysRoomAt = -1, gKeysLastRoom = -1;
void keysInit(Game& g, const std::string& saveDir) {
    {   // save/textofuente_XX: "INDICE_FUENTE MULTIPLICADOR" para los menus del runner
        std::string tp = testPath(saveDir, "textofuente");
        if (!tp.empty()) if (FILE* tf = std::fopen(tp.c_str(), "r")) { int fi = -1; double m = 1; if (std::fscanf(tf, "%d %lf", &fi, &m) >= 1) { gTextoFuente = fi; gTextoMult = m; } std::fclose(tf); }
    }
    if (const char* si = std::getenv("VS_SALAINFO")) {   // pruebas (PC): fondos, color y vistas de una sala
        for (auto& r : g.d.rooms) if (r.name == si || !strcmp(si, "*")) {
            logf("[salainfo] %s %ux%u drawbg %d flags %x bgcolor %06x insts %d tiles %d%c", r.name.c_str(), r.w, r.h, (int)r.drawbg, r.flags, r.bgcolor, (int)r.insts.size(), (int)r.tiles.size(), 10);
            for (auto& bg : r.bgs) logf("[salainfo]   fondo en %d prim %d bg %d %s pos %d,%d tile %d,%d vel %d,%d estirar %d%c", (int)bg.enabled, (int)bg.foreground, bg.bg, bg.bg >= 0 && bg.bg < (int)g.d.backgrounds.size() ? g.d.backgrounds[bg.bg].name.c_str() : "-", bg.x, bg.y, (int)bg.htiled, (int)bg.vtiled, bg.hspeed, bg.vspeed, (int)bg.stretch, 10);
            std::map<std::string, int> cnt; for (auto& in : r.insts) if (in.obj >= 0) cnt[g.d.objects[in.obj].name]++;
            std::string t; for (auto& kv : cnt) t += kv.first + "x" + std::to_string(kv.second) + " "; logf("[salainfo]   objetos: %s%c", t.c_str(), 10);
        }
    }
    if (const char* sc = std::getenv("VS_SALASCON")) {   // pruebas (PC): salas que traen (en su definicion) alguno de esos objetos "a,b,c"
        std::string l = sc; size_t q = 0; std::vector<int> ids;
        while (q <= l.size()) { size_t w = l.find(',', q); if (w == std::string::npos) w = l.size(); int o = objByName(g, l.substr(q, w - q)); if (o >= 0) ids.push_back(o); q = w + 1; }
        for (auto& r : g.d.rooms) for (auto& bg : r.bgs) if (bg.enabled && bg.foreground) logf("[salascon] %s: fondo en primer plano bg %d %s (%d,%d) vel %d,%d%c", r.name.c_str(), bg.bg, bg.bg >= 0 && bg.bg < (int)g.d.backgrounds.size() ? "" : "?", bg.x, bg.y, bg.hspeed, bg.vspeed, 10);
        for (auto& r : g.d.rooms) { std::string t; for (auto& in : r.insts) for (int o : ids) if (in.obj == o) { t += " " + g.d.objects[o].name; break; } if (!t.empty()) logf("[salascon] %s:%s%c", r.name.c_str(), t.c_str(), 10); }
    }
    {   // save/verinst_XX (texto: nombre del objeto)
        std::string vp = testPath(saveDir, "verinst");
        if (!vp.empty()) if (FILE* vf = std::fopen(vp.c_str(), "r")) { char nb[128] = {}; if (std::fscanf(vf, "%127s", nb) == 1) gVerInstObj = nb; std::fclose(vf); }
    }
    {   // save/logcol_XX (texto: nombre del objeto): anota sus colisiones (como VS_LOGCOL del PC)
        std::string lp = testPath(saveDir, "logcol");
        if (!lp.empty()) if (FILE* lf = std::fopen(lp.c_str(), "r")) { char nb[128] = {}; if (std::fscanf(lf, "%127s", nb) == 1) gLogColObj = nb; std::fclose(lf); }
    }
    FILE* f = std::fopen(testPath(saveDir, "keys.txt").c_str(), "r");
    if (!f) return;
    char w[128], room[128], ob2[128];
    while (std::fscanf(f, "%127s", w) == 1) {
        KeyEv e;
        if (!std::strcmp(w, "at") && std::fscanf(f, "%d %d", &e.at, &e.key) == 2) gKeys.push_back(e);
        else if (!std::strcmp(w, "pos") && std::fscanf(f, "%127s %d %d %d", room, &e.at, &e.x, &e.y) == 4) {   // pos SALA RETRASO X Y: mueve a oPlayer
            e.onroom = true; e.pos = true; e.room = roomByName(g, room);
            if (e.room >= 0) gKeys.push_back(e); else logf("[teclas] sala desconocida: %s%c", room, 10);
        }
        else if (!std::strcmp(w, "crear") && std::fscanf(f, "%127s %d %127s %d %d", room, &e.at, ob2, &e.x, &e.y) == 5) {   // crear SALA RETRASO OBJETO X Y
            e.onroom = true; e.crear = true; e.room = roomByName(g, room); e.obj = objByName(g, ob2);
            if (e.room >= 0 && e.obj >= 0) gKeys.push_back(e); else logf("[teclas] crear: sala u objeto desconocido%c", 10);
        }
        else if (!std::strcmp(w, "onroom") && std::fscanf(f, "%127s %d %d", room, &e.at, &e.key) == 3) {
            e.onroom = true; e.room = roomByName(g, room);
            if (e.room >= 0) gKeys.push_back(e); else logf("[teclas] sala desconocida: %s\n", room);
        }
    }
    std::fclose(f);
    logf("[teclas] %d pulsaciones programadas\n", (int)gKeys.size());
}
void keysStep(Game& g) {
    if (const char* hj = std::getenv("VS_HIJOS")) {   // pruebas: objetos cuyo padre es ese
        static bool hecho = false; int o = objByName(g, hj);
        if (!hecho && o >= 0) { hecho = true; std::string l; for (size_t k = 0; k < g.d.objects.size(); k++) if (g.d.objects[k].parent == o) l += g.d.objects[k].name + "(" + std::to_string(k) + ") "; logf("[hijos] %s (%d): %s%c", hj, o, l.c_str(), 10); }
    }
    const char* obv = std::getenv("VS_VERINST"); if (!obv && !gVerInstObj.empty()) obv = gVerInstObj.c_str();
    if (const char* ob = obv) {   // pruebas (PC o save/verinst_XX): estado de las instancias de un objeto en cada frame que cambia (alarmas, posicion)
        static std::string ult; int o = objByName(g, ob);
        if (o >= 0) for (Instance* in : g.instancesOf(o)) {
            char b[200]; std::snprintf(b, sizeof b, "x %g y %g a0 %g a1 %g a2 %g a3 %g spr %d img %g", (double)in->x, (double)in->y, (double)in->alarm[0], (double)in->alarm[1], (double)in->alarm[2], (double)in->alarm[3], in->sprite, (double)in->image_index);
            if (ult != b) { ult = b; logf("[inst] f%d %s id %d %s%c", g.frame, ob, in->id, b, 10); }
        }
    }
    if (const char* bus = std::getenv("VS_BUSCAR")) {   // pruebas (PC): anota las salas que tienen una instancia de ese objeto (nombre exacto)
        static int ult = -1;
        if (g.room != ult && g.frame > 2) { ult = g.room; int n = 0; for (auto& p : g.insts) if (p->alive && g.d.objects[p->obj].name == bus) { n++; logf("[buscar] %s: %s (obj %d) en %g,%g%c", g.d.rooms[g.room].name.c_str(), bus, p->obj, (double)p->x, (double)p->y, 10); } }
    }
    if (gKeys.empty()) return;
    if (g.room != gKeysLastRoom) { gKeysLastRoom = g.room; gKeysRoomAt = g.frame; }
    for (auto& e : gKeys) {
        if (e.done) continue;
        bool fire = e.onroom ? (g.room == e.room && g.frame - gKeysRoomAt >= e.at) : g.frame >= e.at;
        if (fire && e.crear) { e.done = true; g.createInstance(e.x, e.y, e.obj); logf("[teclas] frame %d creado %s en %d,%d%c", g.frame, g.d.objects[e.obj].name.c_str(), e.x, e.y, 10); continue; }
        if (fire && e.pos) {
            e.done = true; int o = objByName(g, "oPlayer");
            if (o >= 0) for (Instance* in : g.instancesOf(o)) { in->x = e.x; in->y = e.y; geomTouchObj(in->obj); gGeomEpoch++; }
            logf("[teclas] frame %d oPlayer a %d,%d%c", g.frame, e.x, e.y, 10); continue;
        }
        if (fire) { e.done = true; if (e.key > 0 && e.key < 288) gKeyHold[e.key] = 6; logf("[teclas] frame %d tecla %d\n", g.frame, e.key); }
    }
    // como una tecla fisica: entra en el siguiente inputBeginFrame (tambien vk_anykey, que pide el titulo)
    for (int k = 1; k < 288; k++) {
        bool* dst = k < 256 ? &g.in.phys[k] : &g.in.gpBtn[k - 256];
        if (k >= 256 && gKeyHold[k] > 0) g.in.gpConnected = true;
        if (gKeyHold[k] > 0) { *dst = true; if (--gKeyHold[k] == 0) gKeyHold[k] = -1; }
        else if (gKeyHold[k] < 0) { *dst = false; gKeyHold[k] = 0; }
    }
}

// ---- Boss Rush de prueba
// bossrush.txt, dos formatos:
//   "SALA FRAMES JEFE1 JEFE2 ..."          todos los jefes en la misma sala (la Arena del pueblo, 19-11)
//   "salas FRAMES" + lineas "JEFE SALA"     cada jefe en su propia sala de combate (decision del usuario, 20-11)
struct BossRush { int frames = 1800; std::vector<int> objs, rooms; int idx = -1, at = 0, enteredAt = -1, lastRoom = -1; long warn0 = 0; Stats st; } gBR;
bool gBROn = false;
std::string gBRSaveDir;
void bossRushInit(Game& g, const std::string& saveDir) {
    gBRSaveDir = saveDir;
    FILE* f = std::fopen(testPath(saveDir, "bossrush.txt").c_str(), "r");
    if (!f) return;
    char room[128], ob[128];
    if (std::fscanf(f, "%127s %d", room, &gBR.frames) == 2) {
        if (!std::strcmp(room, "salas")) {
            while (std::fscanf(f, "%127s %127s", ob, room) == 2) {
                int o = objByName(g, ob), r = roomByName(g, room);
                if (o >= 0 && r >= 0) { gBR.objs.push_back(o); gBR.rooms.push_back(r); }
                else logf("[jefe] desconocido: %s en %s\n", ob, room);
            }
        } else {
            int r = roomByName(g, room);
            while (std::fscanf(f, "%127s", ob) == 1) {
                int o = objByName(g, ob);
                if (o >= 0 && r >= 0) { gBR.objs.push_back(o); gBR.rooms.push_back(r); } else logf("[jefe] objeto desconocido: %s\n", ob);
            }
        }
    }
    std::fclose(f);
    gBROn = !gBR.objs.empty();
    if (gBROn) logf("[jefe] Boss Rush de prueba: %d jefes, %d frames cada uno\n", (int)gBR.objs.size(), gBR.frames);
}
void bossRushStep(Game& g) {
    if (!gBROn || g.pendingRoom >= 0) return;
    const std::string& rn = g.d.rooms[g.room].name;
    if (g.room != gBR.lastRoom) { gBR.lastRoom = g.room; gBR.enteredAt = g.frame; }
    if (gBR.idx < 0) {
        if (isMenuRoom(rn) || g.frame < 60) return;
        gBR.idx = 0; gBR.at = 0;
    }
    int target = gBR.rooms[gBR.idx], o = gBR.objs[gBR.idx];
    if (g.room != target) {   // a la sala del jefe (o de vuelta, si una puerta o una muerte lo saca)
        if (gBR.at != 0) logf("[jefe] %s: el jugador salio de %s, se repite\n", g.d.objects[o].name.c_str(), g.d.rooms[target].name.c_str());
        gBR.at = 0; g.pendingRoom = target; return;
    }
    if (gBR.at == 0) {
        if (g.frame - gBR.enteredAt < 90) return;   // que la sala termine de cargar y de colocar a todos
        Instance* pl = gObjPlayer >= 0 ? g.firstOf(gObjPlayer) : nullptr;
        if (pl) {   // como el salto de sala de los trucos: dentro de los limites de la sala
            pl->x = std::max(48.0, std::min((double)pl->x, (double)g.roomW - 48));
            pl->y = std::max(48.0, std::min((double)pl->y, (double)g.roomH - 96));
        }
        double px = pl ? pl->x : g.roomW / 2.0, py = pl ? pl->y : g.roomH / 2.0;
        gBR.warn0 = gWarnCount;
        logf("[jefe] sale %s en %s\n", g.d.objects[o].name.c_str(), rn.c_str());
        double bx = px + 220 < g.roomW - 64 ? px + 220 : px - 220;
        bool placed = false; for (Instance* i : g.instancesOf(o)) if (i->alive) placed = true;
        if (placed) logf("[jefe] %s ya esta colocado en la sala: no se crea otro\n", g.d.objects[o].name.c_str());
        else g.createInstance(bx, py - 60, o, true);
        gBR.at = g.frame; gBR.st = Stats{};
        return;
    }
    static std::string brCrea = [] { const char* e = std::getenv("VS_BRCREA"); if (e) return std::string(e);
        char w[160] = {0}; if (FILE* f = std::fopen(testPath(gBRSaveDir, "brcrea").c_str(), "r")) { if (std::fscanf(f, "%159s", w) != 1) w[0] = 0; std::fclose(f); } return std::string(w); }();
    if (!brCrea.empty()) {   // pruebas: VS_BRCREA o save/brcrea "DT:OBJETO:N:CADA" crea N instancias junto al jugador a los DT frames del jefe, y cada CADA frames
        const char* cr = brCrea.c_str();
        static int dt = -1, n = 1, cada = 0, obj = -2;
        if (obj == -2) { char on[128] = {0}; obj = -1;
            if (std::sscanf(cr, "%d:%127[^:]:%d:%d", &dt, on, &n, &cada) >= 2) obj = objByName(g, on);
            logf("[jefe] VS_BRCREA %s -> objeto %d%c", cr, obj, 10); }
        int t = g.frame - gBR.at;
        if (obj >= 0 && t >= dt && (t == dt || (cada > 0 && (t - dt) % cada == 0))) {
            Instance* pl = gObjPlayer >= 0 ? g.firstOf(gObjPlayer) : nullptr;
            double px = pl ? pl->x : g.roomW / 2.0, py = pl ? pl->y : g.roomH / 2.0;
            for (int k = 0; k < n; k++) g.createInstance(px - 60 + 60 * (k % 3), py - 16, obj, true);
            logf("[jefe] VS_BRCREA: %d instancias en el frame %d%c", n, g.frame, 10);
        }
    }
    if (g.frame - gBR.at >= gBR.frames) {   // cerrar el jefe actual
        int alive = 0;
        for (Instance* i : g.instancesOf(o)) if (i->alive) alive++;
        logStats("[jefe]", std::to_string(gBR.idx + 1) + "/" + std::to_string(gBR.objs.size()) + " " + g.d.objects[o].name + " en " + rn +
                 (alive ? " (sigue vivo)" : " (derrotado)") + " avisos nuevos " + std::to_string(gWarnCount - gBR.warn0), gBR.st);
        for (Instance* i : g.instancesOf(o)) if (i->alive) g.destroyInstance(i, false);
        gBR.idx++; gBR.at = 0;
        if (gBR.idx >= (int)gBR.objs.size()) { logf("[jefe] Boss Rush terminado\n"); gBROn = false; }
    }
}
} // namespace

std::string gSaveDir; double gLastStep = 0, gLastDraw = 0;
void cheatsInit(Game& g);
void bossRushModeInit(Game& g);
bool bossRushModeInput(Game& g, uint32_t b, bool menuOpen);
void bossRushModeStep(Game& g);
bool bossRushModeOverlay(Game& g);
namespace { extern std::vector<int> gWarpRooms; }   // menu Ir a sala (mas abajo)
void debugTourInit(Game& g, const std::string& saveDir) {
    gSaveDir = saveDir;
    gGod = testExists(saveDir, "godmode");
    gMonkey = testExists(saveDir, "monkey");
    bossRushInit(g, saveDir);
    keysInit(g, saveDir);
    { extern int gGpuDebug; extern std::string gGpuDbgRoom; if (testExists(saveDir, "gpudebug")) { gGpuDebug = 120;
        if (FILE* f = std::fopen(testPath(saveDir, "gpudebug").c_str(), "r")) { char w[128]; if (std::fscanf(f, "%127s", w) == 1) gGpuDbgRoom = w; std::fclose(f); }   // primera palabra: solo esa sala
        logf("[prueba] gpudebug: eventos Draw de los primeros 60 frames de cada sala en save/gpudebug.log%c", 10); } }
    if (FILE* f = std::fopen(testPath(saveDir, "sindibujo").c_str(), "r")) {   // diagnostico: objetos sin evento Draw
        extern std::vector<int> gSinDibujo, gSinDibujoSub; char w[128];
        while (std::fscanf(f, "%127s", w) == 1) {   // "OBJETO" (todos sus Draw) u "OBJETO:SUBTIPO" (oMain:77 = solo Post Draw)
            int sub = -1; if (char* c = std::strchr(w, ':')) { *c = 0; sub = std::atoi(c + 1); }
            int o = objByName(g, w); if (o >= 0) { gSinDibujo.push_back(o); gSinDibujoSub.push_back(sub); logf("[prueba] sin Draw: %s subtipo %d%c", w, sub, 10); }
        }
        std::fclose(f);
    }
    if (testExists(saveDir, "gfxcheck") || std::getenv("VS_GFXCHECK")) { gfx::gGfxCheck = true; logf("[prueba] comprobacion de vertices y uniformes activa%c", 10); }
    if (testExists(saveDir, "sincopia")) { gfx::gNoSelfCopy = true; logf("[prueba] sin copia previa al dibujar una superficie sobre si misma%c", 10); }
    { extern int gDrawDebug; if (testExists(saveDir, "drawdebug")) gDrawDebug = 400; }
    if (testExists(saveDir, "drawdebug")) gfx::gUploadDebug = true;
    gUnlockChars = testExists(saveDir, "unlockchars"); gVarUnlockChar = varByName(g, "unlock_char");
    if (gUnlockChars) logf("[prueba] personajes desbloqueados (global.unlock_char = 1, variable %d)\n", gVarUnlockChar);
    gVarHp = varByName(g, "hp"); gVarHpMax = varByName(g, "hp_max"); gVarDeath = varByName(g, "death"); gObjPlayer = objByName(g, "player_wyatt"); if (gObjPlayer < 0) gObjPlayer = objByName(g, "oPlayer");
    cheatsInit(g);
    if (gGod) logf("[prueba] modo sin morir activo (hp=%d hp_max=%d jugador=%d)\n", gVarHp, gVarHpMax, gObjPlayer);
#ifdef VS_PUBLICO
    if (FILE* f = (FILE*)nullptr) {   // version publicada: sin recorridos ni estres por archivo
#else
    if (FILE* f = std::fopen(testPath(saveDir, "tour.txt").c_str(), "r")) {
#endif
        char w[128];
        while (std::fscanf(f, "%127s", w) == 1) {
            if (!std::strcmp(w, "FRAMES")) { int n; if (std::fscanf(f, "%d", &n) == 1) gTourFrames = std::max(60, n); continue; }
            if (!std::strcmp(w, "TODAS")) { for (int r : gWarpRooms) gTour.push_back(g.d.rooms[r].name); continue; }   // las del menu Ir a sala
            if (!std::strcmp(w, "DESDE")) { int n; if (std::fscanf(f, "%d", &n) == 1 && n > 1 && n <= (int)gTour.size()) gTour.erase(gTour.begin(), gTour.begin() + (n - 1)); continue; }
            if (roomByName(g, w) >= 0) gTour.push_back(w); else logf("[recorrido] sala desconocida: %s\n", w);
        }
        std::fclose(f);
        gTourOn = !gTour.empty();
        if (gTourOn) logf("[recorrido] %d salas, %d frames cada una (%.0f min)\n", (int)gTour.size(), gTourFrames, gTour.size() * gTourFrames / 3600.0);
    }
#ifdef VS_PUBLICO
    if (FILE* f = (FILE*)nullptr) {
#else
    if (FILE* f = std::fopen(testPath(saveDir, "stress.txt").c_str(), "r")) {
#endif
        char room[128], ob[128];
        if (std::fscanf(f, "%127s %d %d %d", room, &gStress.every, &gStress.add, &gStress.max) == 4) {
            gStress.room = room;
            while (std::fscanf(f, "%127s", ob) == 1) { int o = objByName(g, ob); if (o >= 0) gStress.objs.push_back(o); else logf("[estres] objeto desconocido: %s\n", ob); }
            gStressOn = !gStress.objs.empty() && roomByName(g, room) >= 0;
            if (gStressOn) logf("[estres] en %s: %d enemigos cada %d frames hasta %d (%d tipos)\n", room, gStress.add, gStress.every, gStress.max, (int)gStress.objs.size());
        }
        std::fclose(f);
    }
}

void cheatsStep(Game& g);
// Vita: la lectura del mando pisa gpBtn en cada frame antes de inputBeginFrame, asi que lo inyectado por keysStep (que llega
// despues) nunca se veia. Se llama justo despues de leer el mando: reaplica los botones del mando que keys.txt mantiene pulsados.
void keysApplyPad(Game& g) {
    for (int k = 256; k < 288; k++) if (gKeyHold[k] > 0) { g.in.gpBtn[k - 256] = true; g.in.gpConnected = true; }
}
// Iconos de boton: el juego trae los de PlayStation (los usaria en "PS4" y "VITA"), pero el binario del Mac elige los de Xbox o los de
// teclado. Se cambian los fotogramas de esos sprites por los de sSony_1Keys (0 cruceta, 1 cruz, 2 cuadrado, 3 triangulo, 4 circulo,
// 5 L1, 6 L2, 7 R1, 8 R2, 9 options), cada uno segun el boton de su accion (gMods.mando). La Vita no tiene L1 ni R1: L y R, y
// "abajo + saltar" cuando saltar no es cruz, se dibujan aqui (Lienzo).
enum { A_SALTAR, A_GOLPEAR, A_ARCO, A_ESQUIVAR, A_USAR, A_CAMBIAR };
static const int kBotonSony[6] = {1, 4, 2, 3, 5, 7};   // cruz, circulo, cuadrado, triangulo, L, R -> fotograma de sSony_1Keys
typedef decltype(RSprite::frames) Fotogramas;
static Fotogramas gBotones;   // sSony_1Keys con L y R
struct Lienzo {   // 32x24, como los iconos del juego
    uint32_t px[24][32] = {};
    void p(int x, int y, uint32_t c) { if (x >= 0 && x < 32 && y >= 0 && y < 24) px[y][x] = c; }
    void marco(int x0, int y0, int x1, int y1, uint32_t c) { for (int x = x0; x <= x1; x++) p(x, y0, c), p(x, y1, c); for (int y = y0; y <= y1; y++) p(x0, y, c), p(x1, y, c); }
    void pix(int x, int y, const char* const* f, int n, uint32_t c) { for (int j = 0; j < n; j++) for (int i = 0; f[j][i]; i++) if (f[j][i] == '#') p(x + i, y + j, c); }
    void letra(int x, int y, bool r, uint32_t c) {   // L o R en su recuadro de 12x8
        static const char* const L[4] = {"#..", "#..", "#..", "###"}; static const char* const R[4] = {"###", "#.#", "##.", "#.#"};
        marco(x, y, x + 10, y + 7, c); pix(x + 4, y + 2, r ? R : L, 4, c);
    }
};
static void momoIconos(Game& g, const int* m) {
    auto spr = [&](const char* n) { for (size_t k = 0; k < g.d.sprites.size() && k < g.sprites.size(); k++) if (g.d.sprites[k].name == n) return &g.sprites[k]; return (decltype(&g.sprites[0]))nullptr; };
    auto* sony = spr("sSony_1Keys"); auto* tut = spr("sTutorialSony_1");
    if (!sony || !tut || sony->frames.size() < 10 || tut->frames.size() < 9) return;
    const uint32_t kCrema = 0xFF84AFB7, kGris = 0xFF2B3740;   // ABGR
    auto foto = [](const Lienzo& l, int x, int y) {   // x, y: donde cae en el icono
        SFrame f; f.tex = gfx::createDynamic((const unsigned char*)l.px, 32, 24, false); f.texW = 32; f.texH = 24;
        f.sw = 32 - x; f.sh = 24 - y; f.tx = x; f.ty = y; f.bw = 32; f.bh = 24; return f;
    };
    static SFrame abajo[6]; static bool hecho = false;
    if (!hecho) {
        hecho = true; gBotones = sony->frames;
        Lienzo l, r; l.letra(1, 0, false, kCrema); r.letra(1, 0, true, kCrema);
        const SFrame fl = foto(l, gBotones[5].tx, gBotones[5].ty), fr = foto(r, gBotones[7].tx, gBotones[7].ty);
        if (fl.tex != -1 && fr.tex != -1) { gBotones[5] = gBotones[6] = fl; gBotones[7] = gBotones[8] = fr; }
        abajo[0] = tut->frames[2];
        for (int b = 1; b < 6; b++) {   // abajo + boton
            static const char* const kFlecha[3] = {"###", "###", ".#."}; static const char* const kMas[5] = {"..#..", "..#..", "#####", "..#..", "..#.."};
            static const char* const kSim[3][5] = {{".###.", "#...#", "#...#", "#...#", ".###."}, {"#####", "#...#", "#...#", "#...#", "#####"}, {"..#..", ".#.#.", ".#.#.", "#...#", "#####"}};
            static const char* const kAro[12] = {"....#####....", "..##.....##..", ".#.........#.", ".#.........#.", "#...........#", "#...........#", "#...........#", "#...........#", ".#.........#.", ".#.........#.", "..##.....##..", "....#####...."};
            static const uint32_t kCol[3] = {0xFF2222CC, 0xFFC45CE8, 0xFF5CDE7C};
            Lienzo c;
            c.pix(0, 3, kFlecha, 2, kGris); c.pix(6, 3, kFlecha, 2, kGris); c.pix(3, 0, kFlecha, 2, kGris); c.pix(3, 7, kFlecha, 3, kCrema);
            c.pix(12, 4, kMas, 5, kCrema);
            if (b < 4) { c.pix(19, 0, kAro, 12, kCrema); c.pix(23, 3, kSim[b - 1], 5, kCol[b - 1]); } else c.letra(20, 2, b == 5, kCrema);
            abajo[b] = foto(c, abajo[0].tx, abajo[0].ty); if (abajo[b].tex == -1) abajo[b] = abajo[0];
        }
    }
    auto de = [&](int accion) { return gBotones[kBotonSony[m[accion]]]; };
    auto tutorial = tut->frames;   // 1 saltar, 2 abajo + saltar, 4 usar objeto, 5 golpear, 6 arco, 7 esquivar
    tutorial[1] = de(A_SALTAR); tutorial[2] = abajo[m[A_SALTAR]]; tutorial[4] = de(A_USAR); tutorial[5] = de(A_GOLPEAR); tutorial[6] = de(A_ARCO); tutorial[7] = de(A_ESQUIVAR);
    int n = 0;
    for (const char* s : {"s360_1Keys", "s360_2Keys"}) if (auto* p = spr(s); p && p->frames.size() == gBotones.size()) { p->frames = gBotones; n++; }
    for (const char* s : {"sTutorialPC", "sTutorial360_1", "sTutorial360_2"}) if (auto* p = spr(s); p && p->frames.size() == tutorial.size()) { p->frames = tutorial; n++; }
    const Fotogramas tec = {gBotones[0], de(A_SALTAR), de(A_ARCO), de(A_ESQUIVAR), de(A_GOLPEAR), de(A_USAR), de(A_CAMBIAR), gBotones[9]};
    if (auto* p = spr("sPCKeys"); p && p->frames.size() == tec.size()) { p->frames = tec; n++; }
    logf("[mandos] iconos de la Vita en %d sprites%c", n, 10);
}
// Momodora: mandos. Por defecto, los elegidos por el usuario (06-12): L esquivar, R arco, circulo cambiar de objeto (cruz saltar,
// cuadrado golpear, triangulo usar objeto, SELECT mapa y START menu ya eran asi); se cambian desde la ficha de controles (gMods.mando). Se cambia el boton de cada accion en las globales del juego y no el
// mando, para que circulo siga siendo "cancelar" en los menus. Vale para cualquier perfil de mando del juego (la Vita arranca con
// otros valores que el PC); las teclas tienen sus propias globales y no se tocan.
// Con monkey no se aplica (mismos botones al azar que en las medidas anteriores). En PC, solo con VS_MANDOVITA.
static Game* gMomoG = nullptr;   // lo pone momoMandos en el primer paso
static bool momoMandosOn() {
#ifdef __vita__
    return gMomoDraw && !gMonkey;
#else
    static const bool on = std::getenv("VS_MANDOVITA") != nullptr;
    return on && gMomoDraw;
#endif
}
// Tipo de control (global 70 del juego): 2 mando, 3 mando alternativo. 1 (teclado) se quita (pedido por el usuario): al cargar pasa a 2,
// y en los menus el selector salta de uno a otro tambien hacia la izquierda. Devuelve el tipo, o 0 si no hay que tocar nada.
int momoTipoDe(double v, int& ultimo) {
    if (!gMomoG || !momoMandosOn()) return 0;
    const auto& in = gMomoG->in;
    if (v != 2 && v != 3) v = ultimo == 2 && (in.gpBtn[14] || in.gpAxis[0] < -0.3) ? 3 : 2;
    return ultimo = (int)v;
}
int momoTipo() {
    static int ultimo = 0;
    double v; if (!yycGlobalGet(70, v)) return 0;
    const int t = momoTipoDe(v, ultimo);
    if (t && t != v) yycGlobalSet(70, t);
    return t;
}
static void momoMandos(Game& g) {
    gMomoG = &g;
    if (!momoMandosOn()) return;
    const int tipo = momoTipo(); if (!tipo) return;
    const int* m = gMods.mando[tipo == 3];
    static int conIconos[6] = {-1};
    if (!std::equal(m, m + 6, conIconos)) { std::copy(m, m + 6, conIconos); momoIconos(g, m); }
    enum { A = 32769, B, X, Y, LB, RB, LT, RT, SEL, START };   // gp_face1...; LT y RT: L y R de la Vita (main_vita.cpp)
    static const int kB[6] = {A, B, X, Y, LT, RT};
    const struct { int casilla, boton; } kM[] = {{32, kB[m[A_SALTAR]]}, {34, kB[m[A_ESQUIVAR]]}, {42, kB[m[A_GOLPEAR]]}, {44, kB[m[A_ARCO]]}, {38, kB[m[A_USAR]]}, {40, kB[m[A_CAMBIAR]]}, {36, SEL}, {17, START}, {66, LB}};
    std::string antes, ahora; bool cambia = false;
    for (auto& k : kM) {
        double v; if (!yycGlobalGet(k.casilla, v)) return;   // el juego aun no las ha puesto
        cambia |= v != k.boton; antes += " " + std::to_string((int)v - A); ahora += " " + std::to_string(k.boton - A);
    }
    if (!cambia) return;
    for (auto& k : kM) yycGlobalSet(k.casilla, k.boton);
    logf("[mandos] tipo %d, saltar esquivar golpear arco usar cambiar mapa menu -:%s (antes:%s)%c", tipo, ahora.c_str(), antes.c_str(), 10);
}
void debugTourBeforeStep(Game& g) {
    momoMandos(g);
    bossRushStep(g);
    keysStep(g);
    if (gMonkey && !isMenuRoom(g.d.rooms[g.room].name)) monkeyStep(g);
    {   // pruebas (9.13, save/monkeypausa): ademas de monkey, abre la pausa cada ~15 s, cambia de pestaña con L/R unas
        // veces y sale con START (el ultimo error de GPU fue con la pausa abierta)
        static int st = -1, t = 0;
        if (st < 0) st = testExists(gSaveDir, "monkeypausa") ? 1 : 0;
        if (st) {
            bool menu = g.d.rooms[g.room].name == "status_room";
            t++;
            if (!menu) { if (t > 900) { t = 0; } if (t >= 897) g.in.gpBtn[9] = true; }
            else {
                if (t > 600) t = 0;
                if (t >= 60 && t < 420 && t % 45 < 3) g.in.gpBtn[(t / 45) % 2 ? 7 : 6] = true;   // L / R: pestañas
                if (t >= 597) g.in.gpBtn[9] = true;                                          // START: salir
            }
        }
    }
    // unlockchars: el juego pone global.unlock_char = 1 al desbloquear el lore 63 (general_control Step) y lo vuelve a 0
    // en room_settings; aqui se mantiene a 1 para poder elegir a Gilda y Vladyn sin la partida completa
    if (gUnlockChars && gVarUnlockChar >= 0) g.globals[gVarUnlockChar] = Value(1.0);
    if (gMomoDraw) gYycSinGolpes = gGod;   // modo dios = sin golpes ni empujones (playerHit/playerHurt envueltos)
    if (gGod && gMomoDraw) {   // Momodora: global.hp (casilla 0) = global.maxhp (casilla 10), las de saveGame
        double mx = 0;
        if (yycGlobalGet(10, mx) && mx >= 1 && mx <= 999) yycGlobalSet(0, mx);
    }
    if (gGod && gObjPlayer >= 0 && gVarHp >= 0)
        for (Instance* p : g.instancesOf(gObjPlayer)) if (p->alive) {
            p->vars[gVarHp] = Value(999999.0);   // el jugador no tiene hp_max (usa otros nombres): hp directo
        }
    cheatsStep(g);
    const std::string& rn = g.d.rooms[g.room].name;
    if (gTourOn && g.pendingRoom < 0) {
        static int stableRoom = -1, stableSince = 0;   // empieza tras 300 frames seguidos en una sala jugable (no en una cinematica de paso)
        if (g.room != stableRoom) { stableRoom = g.room; stableSince = g.frame; }
        bool start = gTourIdx < 0 && !isMenuRoom(rn) && g.frame - stableSince > 300 && (gObjPlayer < 0 || g.firstOf(gObjPlayer));
        bool next = gTourIdx >= 0 && g.frame - gTourAt >= gTourFrames + kEntryFrames;
        if (start || next) {
            if (gTourIdx >= 0) logStats("[recorrido]", std::to_string(gTourIdx + 1) + "/" + std::to_string(gTour.size()) + " " + gTour[gTourIdx], gTourSt);
            gTourIdx++;
            if (gTourIdx >= (int)gTour.size()) { logf("[recorrido] terminado\n"); gTourOn = false; }
            else { g.pendingRoom = roomByName(g, gTour[gTourIdx]); gTourAt = g.frame + 1; gTourSt = Stats{}; gPlaceOnRoom = g.pendingRoom; gPlaceAt = 0; }
        }
    }
    // estres: si se arranca en otra sala de juego (o una puerta lo saca), vuelve solo a la suya (como el Boss Rush)
    if (gStressOn && !gTourOn && rn != gStress.room && !isMenuRoom(rn) && g.frame > 60 && g.pendingRoom < 0)
        g.pendingRoom = roomByName(g, gStress.room);
    if (gStressOn && rn == gStress.room && !gTourOn) {
        if (gStressAt < 0) { gStressAt = g.frame; gStressNext = g.frame + gStress.every; gStressSt = Stats{}; logf("[estres] empieza en %s\n", rn.c_str()); }
        if (g.frame >= gStressNext && gStressCount < gStress.max) {
            logStats("[estres]", "enemigos " + std::to_string(gStressCount), gStressSt);
            Instance* pl = gObjPlayer >= 0 ? g.firstOf(gObjPlayer) : nullptr;
            double px = pl ? pl->x : g.roomW / 2.0, py = pl ? pl->y : g.roomH / 2.0;
            for (int k = 0; k < gStress.add && gStressCount < gStress.max; k++) {
                gRand = gRand * 1103515245u + 12345u;
                double dx = ((int)((gRand >> 16) % 500) - 250);
                if (std::abs(dx) < 60) dx = dx < 0 ? -60 : 60;
                int obj = gStress.objs[gStressCount % gStress.objs.size()];
                g.createInstance(px + dx, py - 40, obj, true);
                gStressCount++;
            }
            gStressNext = g.frame + gStress.every; gStressAt = g.frame; gStressSt = Stats{};
        } else if (g.frame >= gStressNext && gStressCount >= gStress.max) {
            logStats("[estres]", "enemigos " + std::to_string(gStressCount) + " (final)", gStressSt);
            gStressOn = false;
        }
    }
}

void debugTourAfterFrame(Game& g, double stepMs, double drawMs, double frameMs) {
    if (static const char* tr = std::getenv("VS_TRAZA_OBJ"); tr) {   // pruebas (PC): posicion de las instancias de ese objeto en cada frame
        static int o = objByName(g, tr);
        for (auto& p : g.insts) if (p->alive && p->obj == o)
            logf("[traza] f%d %s %s x %.2f y %.2f spr %s%c", g.frame, g.d.rooms[g.room].name.c_str(), tr, (double)p->x, (double)p->y,
                 p->sprite >= 0 && p->sprite < (int)g.d.sprites.size() ? g.d.sprites[p->sprite].name.c_str() : "-", 10);
    }
    if (static const char* me = std::getenv("VS_MEDIA_OBJ"); me) {   // pruebas (PC) "DESDE:HASTA": media y maximo de instancias vivas y altas por objeto
        static int f0 = std::atoi(me), f1 = std::strchr(me, ':') ? std::atoi(std::strchr(me, ':') + 1) : f0 + 600; static int ultId = 0;
        struct M { long sum = 0; int mx = 0, altas = 0; }; static std::map<int, M> tot;
        if (g.frame >= f0 && g.frame < f1) {
            std::map<int, int> n; for (auto& p : g.insts) if (p->alive) { n[p->obj]++; if (g.frame > f0 && p->id > ultId) tot[p->obj].altas++; }
            for (auto& [o, k] : n) { M& m = tot[o]; m.sum += k; m.mx = std::max(m.mx, k); }
        }
        ultId = g.nextId;
        if (g.frame == f1) for (auto& [o, m] : tot) logf("[media] %7.1f vivas, max %4d, altas %5d  %s%c", (double)m.sum / (f1 - f0), m.mx, m.altas, g.d.objects[o].name.c_str(), 10);
    }
    if (static const char* co = std::getenv("VS_CUENTA_OBJ"); co && g.frame == std::atoi(co)) {   // pruebas (PC): instancias por objeto
        std::map<int, int> n; int tot = 0;
        if (const char* on = std::getenv("VS_OBJN")) { int k = std::atoi(on); logf("[cuenta] objeto %d = %s%c", k, k >= 0 && k < (int)g.d.objects.size() ? g.d.objects[k].name.c_str() : "?", 10); }
        for (auto& p : g.insts) if (p->alive) { n[p->obj]++; tot++; }
        std::vector<std::pair<int, int>> v(n.begin(), n.end());
        std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second > b.second; });
        logf("[cuenta] frame %d sala %s: %d instancias (activas o no), %d objetos%c", g.frame, g.d.rooms[g.room].name.c_str(), tot, (int)v.size(), 10);
        for (auto& [o, k] : v) {
            const auto& f = g.fastEv[o];
            logf("[cuenta] %5d %-34s step %d begin %d end %d draw %d%c", k, g.d.objects[o].name.c_str(), f[0].code >= 0, f[1].code >= 0, f[2].code >= 0, f[3].code >= 0, 10);
            if (k <= 3) for (auto& p : g.insts) if (p->alive && p->obj == o)   // posicion y sprite de los objetos sueltos
                logf("[cuenta]         x %.0f y %.0f sprite %s visible %d activa %d%c", (double)p->x, (double)p->y,
                     p->sprite >= 0 && p->sprite < (int)g.d.sprites.size() ? g.d.sprites[p->sprite].name.c_str() : "-", (int)p->visible, (int)p->active, 10);
            if (std::getenv("VS_CUENTA_MASK")) for (auto& p : g.insts) if (p->alive && p->obj == o) {   // mascara de colision de la primera
                int m = g.maskOf(p.get()); if (m < 0 || m >= (int)g.sprites.size()) break;
                const auto& S = g.sprites[m];
                logf("[cuenta]         mascara %s precisa %d tipo %d mascaras %d caja %d,%d-%d,%d origen %d,%d escala %.2f,%.2f%c", S.name.c_str(), (int)S.precise, S.kind,
                     (int)S.masks.size(), S.bl, S.bt, S.br, S.bb, S.ox, S.oy, (double)p->xscale, (double)p->yscale, 10);
                if (S.precise && !S.masks.empty() && S.masks[0].w <= 64 && S.masks[0].h <= 64)
                    for (uint32_t yy = 0; yy < S.masks[0].h; yy++) { std::string row; for (uint32_t xx = 0; xx < S.masks[0].w; xx++) row += S.masks[0].get(xx, yy) ? '#' : '.'; logf("[cuenta]           %s%c", row.c_str(), 10); }
                break;
            }
        }
    }
    {   // diagnostico (save/surfstress N [modo] [porframe]): crea y borra N superficies (limpias) esperando a la GPU tras cada
        // una; anota cada numero en save/surfstress.log en el acto. modo 0: crear y borrar de verdad; 1: reutilizacion normal
        // (320x240); 2: reutilizacion con tamanos distintos. porframe 1: una vuelta por frame (vitaGL purga lo borrado al
        // cambiar de frame), si no todas en el frame 30.
        static int sN = 0, sPool = 0, sPorFrame = 0, sK = -1;
        static std::string lp;
        auto w = [&](const char* s) { if (FILE* o = std::fopen(lp.c_str(), "a")) { std::fputs(s, o); std::fflush(o); std::fclose(o); } };
        if (sK < 0 && g.frame == 30) {
            sK = 1 << 30;
            if (FILE* f = std::fopen(testPath(g.saveDir, "surfstress").c_str(), "r")) {
                sN = 200; if (std::fscanf(f, "%d %d %d", &sN, &sPool, &sPorFrame) < 1) sN = 200; std::fclose(f);
                lp = g.saveDir + "/surfstress.log"; sK = 0;
                char b[96]; std::snprintf(b, sizeof b, "inicio: %d vueltas, modo %d, por frame %d@", sN, sPool, sPorFrame); b[std::strlen(b) - 1] = 10; w(b);
            }
        }
        if (sK >= 0 && sK < sN) {
            bool old = gfx::gNoSurfPool; gfx::gNoSurfPool = sPool == 0;
            int hasta = sPorFrame ? sK + 1 : sN;
            for (; sK < hasta; sK++) {
                char b[64]; std::snprintf(b, sizeof b, "%d (fbos %d)@", sK, gfx::gFbosCreated); b[std::strlen(b) - 1] = 10; w(b);
                int h = gfx::surfaceCreate(sPool == 2 ? 300 + (sK % 13) * 7 : 320, 240); gfx::finishGpu();
                gfx::surfaceFree(h); gfx::finishGpu();
            }
            gfx::gNoSurfPool = old;
            if (sK >= sN) { w("fin\x0a"); logf("[prueba] surfstress: %d superficies creadas y borradas sin caer%c", sN, 10); }
        }
    }
    {   // diagnostico: instancias con valores no finitos o enormes (geometria rota que puede colgar la GPU de la Vita)
        static int avisos = 0;
        // sin orderedAlive(): ordenaba todas las instancias en cada frame solo para esto (4-5 % del tiempo del ejecutable en PC)
        if (avisos < 40) for (auto& up : g.insts) { Instance* i = up.get();
            if (!i || !i->alive) continue;
            float v[9] = {i->x, i->y, i->xscale, i->yscale, i->angle, i->alpha, i->image_index, i->hspeed, i->vspeed};
            bool raro = false; for (float f : v) if (!std::isfinite(f) || std::fabs(f) > 1e6f) raro = true;
            if (raro) { avisos++; logf("[raro] frame %d sala %s %s id %d: x %g y %g xs %g ys %g ang %g alfa %g img %g hsp %g vsp %g%c", g.frame,
                g.d.rooms[g.room].name.c_str(), g.d.objects[i->obj].name.c_str(), i->id, v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], 10); }
        }
    }
    static const char* vst = std::getenv("VS_VARSTATS"); static const char* vdu = std::getenv("VS_VARDUMP");
    if (vst && g.frame == std::atoi(vst)) {   // TEMPORAL: variables por instancia
        std::vector<std::pair<int,int>> per(g.d.objects.size(), {0, 0}); long tot = 0; int n = 0;
        for (auto& p : g.insts) { per[p->obj].first++; per[p->obj].second += p->vars.size(); tot += p->vars.size(); n++; }
        logf("[vars] %d instancias, media %.1f variables\n", n, n ? (double)tot / n : 0.0);
        for (size_t o = 0; o < per.size(); o++) if (per[o].first) logf("[vars] %-22s x%3d  %5.1f vars\n", g.d.objects[o].name.c_str(), per[o].first, (double)per[o].second / per[o].first);
    }
    if (const char* e = vdu) if (g.frame == std::atoi(e)) {   // TEMPORAL: valores numericos de todo
        for (auto& p : g.insts) if (p->alive) p->vars.forEach([&](int k, const Value& v) {
            if (v.isReal()) logf("[vardump] %s.%s = %.17g\n", g.d.objects[p->obj].name.c_str(), g.d.varNames[k].c_str(), v.r);
            else logf("[vardump] %s.%s = <tipo %d> %s\n", g.d.objects[p->obj].name.c_str(), g.d.varNames[k].c_str(), (int)v.t, v.isStr() ? v.toString().c_str() : ""); });
        for (size_t k = 0; k < g.d.varNames.size(); k++) if (const Value* gv = g.globals.get((int)k)) {   // todas (IntMap: size() no es el rango)
            if (gv->isReal()) logf("[vardump] global.%s = %.17g\n", g.d.varNames[k].c_str(), gv->r);
            else logf("[vardump] global.%s = <tipo %d> %s\n", g.d.varNames[k].c_str(), (int)gv->t, gv->isStr() ? gv->toString().c_str() : "");
        }
        for (auto& p : g.insts) if (p->alive) logf("[vardump] %s xy %.17g %.17g id %d img %.17g spd %.17g depth %.17g spr %d alarmas %d %d %d %d %d %d\n", g.d.objects[p->obj].name.c_str(), p->x, p->y,
            (int)p->id, p->image_index, p->image_speed, p->depth, p->sprite, p->alarm[0], p->alarm[1], p->alarm[2], p->alarm[3], p->alarm[4], p->alarm[5]);
    }
    gLastStep = gLastStep * 0.9 + stepMs * 0.1; gLastDraw = gLastDraw * 0.9 + drawMs * 0.1;
    int inst = (int)g.insts.size();
    if (gTourOn && gTourIdx >= 0) gTourSt.add(stepMs, drawMs, frameMs, inst, g.frame - gTourAt < kEntryFrames);
    {   // diagnostico (save/frameslentos): cada frame del recorrido de mas de 17,5 ms con el anterior (logica, dibujo, total)
        static int on = -1, n = 0, lastRoom = -1; static double pS = 0, pD = 0, pF = 0, pDP[12];
        if (on < 0) on = testExists(g.saveDir, "frameslentos") ? 1 : 0;
        if (g.room != lastRoom) { lastRoom = g.room; n = 0; }
        if (on && gTourOn && gTourIdx >= 0 && g.frame - gTourAt >= kEntryFrames && frameMs > 17.5 && n < 80) {
            n++; logf("[lento] %s f%d | logica %.1f dibujo %.1f total %.1f | anterior %.1f %.1f %.1f\n", g.d.rooms[g.room].name.c_str(),
                      g.frame - gTourAt, stepMs, drawMs, frameMs, pS, pD, pF);
            if (gDrawProf) {   // fases del dibujo del anterior (save/profdibujo), ms: pre, begin, eventos, defecto, tiles, part, end, superficie, gui, envio, orden, otros
                std::string o; char b[16]; for (double v : pDP) { std::snprintf(b, sizeof b, " %.1f", v / 1000); o += b; }
                logf("[lento]   fases del anterior:%s\n", o.c_str());
            }
        }
        pS = stepMs; pD = drawMs; pF = frameMs; for (int k = 0; k < 12; k++) pDP[k] = gDPframe[k];
    }
    if (gBROn && gBR.idx >= 0 && gBR.at > 0) gBR.st.add(stepMs, drawMs, frameMs, inst, g.frame - gBR.at < kEntryFrames);
    if (gStressOn && gStressAt >= 0) gStressSt.add(stepMs, drawMs, frameMs, inst, g.frame - gStressAt < kEntryFrames);
}

// ================================================================ menu de TRUCOS
// Se abre con SELECT (libre en los controles del juego). Mientras esta abierto el juego queda en pausa (no avanza la
// logica; los eventos Draw siguen dibujando la escena). Las opciones de encendido/apagado se guardan como archivos en
// save/ (los mismos de las herramientas de prueba: godmode, unlockchars...), asi que siguen activas al volver a entrar.
extern void (*gOverlayHook)(Game&);
extern int gHudPercent;   // vm.cpp: tamano del HUD (MODS)
int logrosTotal(); int logrosHechos(); bool logroInfo(int k, std::string& name); void logrosReset();   // logros.cpp
extern void (*gLogroToast)(const std::string&);
bool logrosOverlay(Game& g); void momoLogrosDibujar(Game& g, bool verOcultos);
extern void (*gPreDrawHook)(Game&);
void overlayBegin(Game& g);
void overlaySize(int& w, int& h);
void overlayRect(float x1, float y1, float x2, float y2, uint32_t bgr, float alpha);
void overlayText(Game& g, double x, double y, const std::string& s, double scale, uint32_t bgr, double alpha);

ModsCfg gMods;
int rearTouchZone(int x, int y) {
    if (gMods.touch == 0 || x < 0 || x >= 1920 || y < 0 || y >= 1088) return 0;
    if (gMods.touch == 2) return x < 960 ? 1 : 2;
    // Como Shotgun King Vita: dos zonas anchas solo en la parte de arriba del panel, con margen exterior y un gran
    // hueco central, para que las palmas que sujetan la consola no pulsen L1/R1 sin querer.
    if (x >= 120 && x < 820 && y >= 40 && y < 420) return 1;
    if (x >= 1100 && x < 1800 && y >= 40 && y < 420) return 2;
    return 0;
}

namespace {
bool gInfMana = false, gShowPerf = false;
int gMenu = 0;   // 0 ninguno, 1 TRUCOS, 2 MODS
bool gMenuOpen = false, gBlockInput = false; uint32_t gPrevBtn = 0; int gSel = 0, gSelMods = 0, gRepeat = 0;
bool gSelectHeld = false, gSelectUsed = false, gSelectLR = false;
std::vector<int> gWarpRooms; int gWarpSel = 0; int gWarpTarget = -1;
int gVarMp = -1, gVarSetMp = -1, gVarXp = -1, gVarXpMax = -1, gVarPStat = -1, gVarPSkill = -1;
std::string gMsg; int gMsgFrames = 0;

enum { C_GOD, C_MANA, C_LEVEL, C_POINTS, C_UNLOCK, C_WARP, C_PERF, C_FOG, C_ORBES, C_HOJAS, C_FONT, C_TSIZE, C_LOGROS, C_CLOSE, C_COUNT };
int gLogroResetArm = 0;   // C_LOGROS: el primer X pide confirmacion, el segundo borra
// Momodora: solo las opciones que tienen sentido en este juego
bool itemVisible(int k) { return !gMomoDraw || k == C_GOD || k == C_WARP || k == C_PERF || k == C_FOG || k == C_ORBES || k == C_HOJAS || k == C_FONT || k == C_TSIZE || k == C_CLOSE; }
int stepSel(int sel, int d) { for (int i = 0; i < C_COUNT; i++) { sel = (sel + d + C_COUNT) % C_COUNT; if (itemVisible(sel)) return sel; } return sel; }
enum { M_LANG, M_FONT, M_TSIZE, M_ICONS, M_TOUCH, M_HUD, M_LOGROS, M_CLOSE, M_COUNT };
bool gLogroList = false; int gLogroTop = 0;   // lista de logros (MODS -> Logros)
const char* kFontNames[] = {"Original", "Sistema negrita", "Sistema normal", "Sistema estrecha", "Sistema con remates"};
const int kTsizeSteps[] = {100, 90, 80, 70};

const int kHudSteps[] = {100, 85, 70, 60, 50};

void modsLoad() {
    gHudPercent = gMods.hud;   // sin mods.ini: el valor por defecto
    FILE* f = std::fopen((gSaveDir + "/mods.ini").c_str(), "r");
    if (!f) return;
    char k[64]; int v;
    while (std::fscanf(f, " %63[^=]=%d", k, &v) == 2) {
        std::string s = k;
        if (s == "lang") gMods.lang = std::max(0, std::min(1, v));
        else if (s == "font") gMods.font = std::max(0, std::min(99, v));
        else if (s == "tsize") gMods.tsize = std::max(70, std::min(100, v));
        else if (s == "icons") gMods.icons = std::max(0, std::min(1, v));
        else if (s == "touch") gMods.touch = std::max(0, std::min(2, v));
        else if (s == "hud") gMods.hud = std::max(50, std::min(100, v));
        else if (s == "barreras") gMods.fog = std::max(0, std::min(4, v));
        else if (s == "orbes") gMods.orbes = std::max(0, std::min(1, v));
        else if (s == "hojas") gMods.hojas = std::max(0, std::min(2, v));
        else if (s == "mando1" || s == "mando2") {   // 1 y el boton de cada accion (1025431); solo si estan los seis
            int m[6], vistos = 0, r = v; for (int k = 5; k >= 0; k--) { m[k] = r % 10; r /= 10; if (m[k] < 6) vistos |= 1 << m[k]; }
            if (r == 1 && vistos == 63) std::copy(m, m + 6, gMods.mando[s == "mando2"]);
        }
    }
    std::fclose(f);
    gHudPercent = gMods.hud;
}
void modsSave() {
    if (FILE* f = std::fopen((gSaveDir + "/mods.ini").c_str(), "w")) {
        std::fprintf(f, "lang=%d\nfont=%d\ntsize=%d\nicons=%d\ntouch=%d\nhud=%d\nbarreras=%d\norbes=%d\nhojas=%d\n", gMods.lang, gMods.font, gMods.tsize, gMods.icons, gMods.touch, gMods.hud, gMods.fog, gMods.orbes, gMods.hojas);
        for (int t = 0; t < 2; t++) { int v = 1; for (int b : gMods.mando[t]) v = v * 10 + b; std::fprintf(f, "mando%d=%d\n", t + 1, v); }
        std::fclose(f);
    }
    logf("[mods] lang=%d font=%d tsize=%d icons=%d touch=%d hud=%d\n", gMods.lang, gMods.font, gMods.tsize, gMods.icons, gMods.touch, gMods.hud);
}

void setFlagFile(const char* name, bool on) {
    std::string p = gSaveDir + "/" + name;
    if (on) { if (FILE* f = std::fopen(p.c_str(), "w")) { std::fputs("1", f); std::fclose(f); } }
    else {   // tambien las variantes con sufijo que subio una prueba (godmode_0815...)
        for (int k = 0; k < 16; k++) { std::string q = testPath(gSaveDir, name); if (q.empty()) break; std::remove(q.c_str()); gSaveListDir.clear(); }
    }
    gSaveListDir.clear();
}
Instance* player(Game& g) { return gObjPlayer >= 0 ? g.firstOf(gObjPlayer) : nullptr; }
bool inGameplay(Game& g) { const std::string& n = g.d.rooms[g.room].name; return !isMenuRoom(n) && n != "quit_room" && player(g); }
void say(const std::string& m) { gMsg = m; gMsgFrames = 150; logf("[trucos] %s\n", m.c_str()); }

std::string label(Game& g, int k) {
    auto onoff = [](bool b) { return std::string(b ? "SÍ" : "NO"); };
    switch (k) {
        case C_GOD: return "Modo dios (no mueres): " + onoff(gGod);
        case C_MANA: return "Maná infinito: " + onoff(gInfMana);
        case C_LEVEL: return "Subir un nivel";
        case C_POINTS: return "+5 puntos de atributo y de habilidad";
        case C_UNLOCK: return "Personajes y Boss Rush desbloqueados: " + onoff(gUnlockChars);
        case C_WARP: {   // la fuente del juego dibuja '_' como una flecha: se muestra con espacios
            std::string n = gWarpRooms.empty() ? std::string("-") : g.d.rooms[gWarpRooms[gWarpSel]].name;
            std::replace(n.begin(), n.end(), '_', ' ');
            char cnt[32]; std::snprintf(cnt, sizeof cnt, "  (%d/%d)", gWarpSel + 1, (int)gWarpRooms.size());
            return "Ir a sala: < " + n + " >" + cnt;
        }
        case C_PERF: return "Mostrar rendimiento: " + onoff(gShowPerf);
        case C_FOG: { const char* t[5] = {"Original", "Una pasada", "Ligeras", "Sólidas", "Mínimas"}; return std::string("Barreras de jefe: < ") + t[gMods.fog] + " >"; }
        case C_ORBES: return std::string("Orbes de jefe: < ") + (gMods.orbes ? "Agrupados" : "Original") + " >";
        case C_HOJAS: { const char* t[3] = {"Original", "Menos", "Mínimas"}; return std::string("Hojas al golpear: < ") + t[gMods.hojas] + " >"; }
        // 03-12 (pedido del usuario): probar fuentes al momento, la original se ve borrosa en la Vita. Se guarda en mods.ini
        case C_FONT: return std::string("Fuente: < ") + kFontNames[gMods.font % 5] + " >";
        case C_TSIZE: return "Tamaño del texto: < " + std::to_string(gMods.tsize) + " % >";
        case C_LOGROS: return gLogroResetArm ? "¿Seguro? X otra vez borra los " + std::to_string(logrosHechos()) + " logros"
                                             : "Reiniciar logros (" + std::to_string(logrosHechos()) + " de " + std::to_string(logrosTotal()) + ")";
        default: return "Cerrar";
    }
}

// Iconos de botones de la Vita: el juego guarda el nombre de cada boton del mando en variables joy_*_name de
// general_control (joy_name_script: "A", "B", "X", "Y", "LB", "RB", "LT", "RT", "Start", "Select") y de ahi lo copian los
// tutoriales, la intro, los creditos y el menu de controles. Se cambian por codigos 0x11..0x1A que drawText dibuja como
// iconos (ver fn_draw.cpp). Mapeo del runner en la Vita: A = X (cruz), B = circulo, X = cuadrado, Y = triangulo,
// LB/RB = panel trasero izq/der, LT/RT = gatillos L/R.
const char* kJoyNames[10] = {"A", "B", "X", "Y", "LT", "RT", "LB", "RB", "Start", "Select"};
std::vector<int> gJoyVars; int gObjGeneral = -1;
void joyIconsInit(Game& g) {
    gObjGeneral = objByName(g, "general_control");
    for (size_t v = 0; v < g.d.varNames.size(); v++) {
        const std::string& n = g.d.varNames[v];
        if (n.size() > 9 && n.compare(0, 4, "joy_") == 0 && n.compare(n.size() - 5, 5, "_name") == 0) gJoyVars.push_back((int)v);
    }
}
void joyIconsApply(Game& g) {
    if (gObjGeneral < 0) return;
    for (Instance* in : g.instancesOf(gObjGeneral)) {
        if (!in->alive) continue;
        for (int v : gJoyVars) {
            Value* p = in->vars.get(v);
            if (!p || !p->isStr()) continue;
            const std::string& s = p->sref();
            if (gMods.icons) {
                for (int k = 0; k < 10; k++) if (s == kJoyNames[k]) { *p = Value::str(std::string(1, (char)(0x11 + k))); break; }
            } else if (s.size() == 1 && s[0] >= 0x11 && s[0] <= 0x1A) {
                *p = Value::str(kJoyNames[s[0] - 0x11]);
            }
        }
    }
}

// MODS: etiquetas bilingues (el menu tiene que entenderse antes de elegir el idioma)
std::string modLabel(int k) {
    switch (k) {
        case M_LANG: return std::string("Idioma / Language: < ") + (gMods.lang ? "Español" : "English") + " >";
        case M_FONT: return std::string("Fuente / Font: < ") + kFontNames[gMods.font % 5] + " >";
        case M_TSIZE: return std::string("Tamaño del texto / Text size: < ") + std::to_string(gMods.tsize) + " % >";
        case M_ICONS: return std::string("Botones / Buttons: < ") + (gMods.icons ? "PS Vita" : "Original (Xbox)") + " >";
        case M_TOUCH: {
            const char* t[3] = {"Apagado / Off", "Solo arriba / Top only", "Entero / Full"};
            return std::string("Panel trasero / Rear touch: < ") + t[gMods.touch] + " >";
        }
        case M_LOGROS: return "Logros: " + std::to_string(logrosHechos()) + " de " + std::to_string(logrosTotal()) + "  (pausa > Opciones > Logros)";
        case M_HUD: return std::string("HUD: < ") + std::to_string(gMods.hud) + " % >" + (gMods.hud == 100 ? " (original)" : "");
        default: return "Cerrar / Close";
    }
}
void modActivate(Game& g, int k, int dir) {
    int d = dir == 0 ? 1 : dir;
    switch (k) {
        case M_LANG: gMods.lang ^= 1; say(gMods.lang ? "Español: se aplica al volver al menú principal (Salir) o al abrir el juego" : "English: applies when you return to the main menu (Quit) or restart"); break;
        case M_FONT: gMods.font = (gMods.font + d + 5) % 5; break;
        case M_TSIZE: { int i = 0; while (i < 3 && kTsizeSteps[i] != gMods.tsize) i++; i = (i + d + 4) % 4; gMods.tsize = kTsizeSteps[i]; break; }
        case M_ICONS: gMods.icons ^= 1; break;
        case M_TOUCH: gMods.touch = (gMods.touch + d + 3) % 3; break;
        case M_HUD: { int i = 0; while (i < 4 && kHudSteps[i] != gMods.hud) i++; i = (i + d + 5) % 5; gMods.hud = kHudSteps[i]; gHudPercent = gMods.hud; break; }
        case M_LOGROS: return;   // la lista esta en el juego: pausa > Mapa/Opc. > Logros (logros.cpp)
        case M_CLOSE: if (dir == 0) { gMenuOpen = false; gBlockInput = true; } return;
    }
    (void)g; modsSave();
}

void activate(Game& g, int k, int dir) {   // dir 0 = X; -1/+1 = izquierda/derecha
    switch (k) {
        case C_GOD: gGod = !gGod; setFlagFile("godmode", gGod); say(gGod ? "Modo dios activado" : "Modo dios desactivado"); break;
        case C_MANA: gInfMana = !gInfMana; setFlagFile("infmana", gInfMana); say(gInfMana ? "Maná infinito activado" : "Maná infinito desactivado"); break;
        case C_UNLOCK:
            gUnlockChars = !gUnlockChars; setFlagFile("unlockchars", gUnlockChars);
            say(gUnlockChars ? "Personajes desbloqueados y Boss Rush en el menú principal" : "Personajes y Boss Rush: como en la partida");
            break;
        case C_PERF: gShowPerf = !gShowPerf; setFlagFile("showperf", gShowPerf); break;
        case C_FOG: gMods.fog = (gMods.fog + (dir ? dir : 1) + 5) % 5; modsSave(); break;
        case C_ORBES: gMods.orbes = 1 - gMods.orbes; modsSave(); break;
        case C_HOJAS: gMods.hojas = (gMods.hojas + (dir ? dir : 1) + 3) % 3; modsSave(); break;
        case C_FONT: gMods.font = (gMods.font + (dir ? dir : 1) + 5) % 5; modsSave(); break;   // atlas nuevo en el siguiente dibujo (altOn)
        case C_TSIZE: { int i = 0; while (i < 3 && kTsizeSteps[i] != gMods.tsize) i++; i = (i + (dir ? dir : 1) + 4) % 4; gMods.tsize = kTsizeSteps[i]; modsSave(); break; }
        case C_LOGROS:
            if (dir != 0) break;
            if (!gLogroResetArm) { gLogroResetArm = 1; break; }
            gLogroResetArm = 0; logrosReset(); say("Logros reiniciados: todos bloqueados otra vez");
            break;
        case C_LEVEL:
            if (dir != 0) break;
            if (!inGameplay(g) || gVarXp < 0 || gVarXpMax < 0) { say("Solo dentro de la partida"); break; }
            g.globals[gVarXp] = Value(g.globals[gVarXpMax].num() + 1);   // el propio juego sube el nivel en el Step del jugador
            say("Subes un nivel (máximo 20; 99 en Masterquest)");
            break;
        case C_POINTS:
            if (dir != 0) break;
            if (!inGameplay(g) || gVarPStat < 0 || gVarPSkill < 0) { say("Solo dentro de la partida"); break; }
            g.globals[gVarPStat] = Value(g.globals[gVarPStat].num() + 5);
            g.globals[gVarPSkill] = Value(g.globals[gVarPSkill].num() + 5);
            say("+5 puntos de atributo y +5 de habilidad: gástalos en el menú de pausa");
            break;
        case C_WARP:
            if (gWarpRooms.empty()) break;
            if (dir != 0) { int n = (int)gWarpRooms.size(); gWarpSel = ((gWarpSel + dir) % n + n) % n; break; }
            if (!inGameplay(g)) { say("Solo dentro de la partida"); break; }
            gWarpTarget = gWarpRooms[gWarpSel]; g.pendingRoom = gWarpTarget; gMenuOpen = false; gBlockInput = true; gPlaceOnRoom = gWarpTarget; gPlaceAt = 0;
            { std::string n = g.d.rooms[gWarpTarget].name; std::replace(n.begin(), n.end(), '_', ' ');
              say("Viajando a " + n + " (si apareces en una pared, elige otra sala)"); }
            break;
        case C_CLOSE: if (dir == 0) { gMenuOpen = false; gBlockInput = true; } break;
    }
}

// Ficha de controles: controles.png (960x544, sin las seis acciones) y controles_txt.png (400x240: una fila de 40 por accion, alineada
// a la izquierda y, en la mitad derecha, a la derecha). Van en el VPK; en PC, VS_FICHA=carpeta. Se cargan al abrir esa pantalla.
int gFichaTex[2] = {0, 0}, gFichaTipo = 0, gFichaFrame = -100; bool gFichaVer = false;   // tipo elegido: 0 mando, 1 mando alternativo
void fichaDibujar(Game& g) {
    if (gFichaFrame != g.frame) { gFichaVer = false; return; }
    overlayBegin(g);
    int W, H; overlaySize(W, H);
    const float e = W / 960.0f; const uint32_t c[4] = {0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF};
    if (gFichaVer) {
        gFichaVer = false;
        auto trozo = [&](int tex, float x, float y, float w, float h, float u, float v) {
            const float xy[8] = {x * e, y * e, (x + w) * e, y * e, (x + w) * e, (y + h) * e, x * e, (y + h) * e}, uv[8] = {u, v, u + w, v, u + w, v + h, u, v + h};
            gfx::quad(tex, xy, uv, c, 1);
        };
        trozo(gFichaTex[0], 0, 0, 960, 544, 0, 0);
        static const struct { float x, y; bool der; } kSitio[6] = {{779, 249, false}, {779, 212, false}, {779, 286, false}, {779, 175, false}, {200, 133, true}, {748, 133, false}};   // por boton; mismos sitios que ficha_controles.py
        for (int a = 0; a < 6; a++) { const auto& s = kSitio[gMods.mando[gFichaTipo][a]]; trozo(gFichaTex[1], s.der ? s.x - 196 : s.x - 4, s.y - 4, 200, 40, s.der ? 200 : 0, a * 40.0f); }
        static const char* const kTipo[2] = {"<  Mando  >", "<  Mando (alt.)  >"};   // la ficha tapa el selector del juego
        static const int kX[2] = {402, 371};   // centrados
        overlayText(g, kX[gFichaTipo] * e, 112 * e, kTipo[gFichaTipo], 0.5 * e, 0xFFFFFF, 1);
    } else overlayText(g, 24 * e, 8 * e, "\x14 Cambiar botones", 0.4 * e, 0xFFFFFF, 1);
}
// Pantalla para cambiar los botones (triangulo en la ficha de controles): cambia el tipo de mando que se esta viendo.
int gMandoSel = 0; bool gMandoEspera = false, gVerOcultos = false;   // gVerOcultos: pantalla de logros
const char* const kAccion[6] = {"Saltar", "Golpear", "Arco", "Esquivar", "Usar objeto", "Cambiar objeto"};
void mandoDibujar(Game& g, float x0, float y0, float x1, float y1) {
    overlayText(g, x0 + 20, y0 + 12, gFichaTipo ? "BOTONES: Mando (alt.)" : "BOTONES: Mando", 0.6, 0x00CCFF, 1);
    for (int k = 0; k < 8; k++) {
        const float y = y0 + 62 + k * 34;
        if (k == gMandoSel) overlayRect(x0 + 10, y - 4, x1 - 10, y + 28, 0x604020, 0.95f);
        const uint32_t col = k == gMandoSel ? 0x00E0FF : 0xFFFFFF;
        overlayText(g, x0 + 24, y, k < 6 ? kAccion[k] : k == 6 ? "Restablecer" : "Listo", 0.45, col, 1);
        if (k < 6) overlayText(g, x0 + 340, y, k == gMandoSel && gMandoEspera ? std::string("Pulsa un botón...") : std::string(1, (char)(0x11 + gMods.mando[gFichaTipo][k])), 0.45, col, 1);
    }
    overlayText(g, x0 + 20, y1 - 32, gMandoEspera ? "\x11 \x12 \x13 \x14 \x15 \x16: si ya tenía otra acción, se intercambian" : "\x11 cambiar - \x12 volver", 0.35, 0xB0B0B0, 1);
}
void mandoPulsado(uint32_t act, uint32_t pr) {
    static const uint32_t kBit[6] = {16, 32, 512, 1024, 128, 256};
    int* m = gMods.mando[gFichaTipo];
    if (gMandoEspera) {
        for (int b = 0; b < 6; b++) if (pr & kBit[b]) { std::swap(*std::find(m, m + 6, b), m[gMandoSel]); gMandoEspera = false; modsSave(); break; }
        return;
    }
    if (act & 1) gMandoSel = (gMandoSel + 7) % 8;
    if (act & 2) gMandoSel = (gMandoSel + 1) % 8;
    if ((pr & 16) && gMandoSel < 6) { gMandoEspera = true; return; }
    if ((pr & 16) && gMandoSel == 6) { const ModsCfg def; std::copy(def.mando[gFichaTipo], def.mando[gFichaTipo] + 6, m); modsSave(); }
    if ((pr & 32) || ((pr & 16) && gMandoSel == 7)) { gMenuOpen = false; gBlockInput = true; }
}
void drawOverlay(Game& g) {
    fichaDibujar(g);
    static const char* textTest = std::getenv("VS_TEXTTEST");   // prueba de texto (acentos, iconos) en PC
    bossRushModeOverlay(g);
    logrosOverlay(g);   // aviso de logro (9.10)
    if (!gMenuOpen && !gShowPerf && gMsgFrames <= 0 && !textTest) return;
    overlayBegin(g);
    int W, H; overlaySize(W, H);
    if (textTest) { overlayRect(0, 60, (float)W, 200, 0, 0.7f); overlayText(g, 20, 80, textTest, 1.0, 0xFFFFFF, 1); overlayText(g, 20, 150, textTest, 0.5, 0x00E0FF, 1); }
    if (gShowPerf) {
        char b[96]; std::snprintf(b, sizeof b, "%d fps | logica %.1f ms | dibujo %.1f ms", (int)(g.fps + 0.5), gLastStep, gLastDraw);
        overlayRect(W - 364.f, H - 28.f, W - 4.f, H - 4.f, 0, 0.6f);   // abajo a la derecha: arriba esta la vida
        overlayText(g, W - 358.0, H - 26.0, b, 0.4, 0xFFFFFF, 1);
    }
    if (gMenuOpen && gMenu == 4) { momoLogrosDibujar(g, gVerOcultos); return; }
    if (gMenuOpen) {
        float x0 = W * 0.5f - 320, y0 = H * 0.5f - 200, x1 = W * 0.5f + 320, y1 = H * 0.5f + 200;
        overlayRect(0, 0, (float)W, (float)H, 0, 0.45f);
        overlayRect(x0, y0, x1, y1, 0x201010, 0.92f);
        overlayRect(x0, y0, x1, y0 + 3, 0x00CCFF, 1);
        if (gMenu == 3) { mandoDibujar(g, x0, y0, x1, y1); return; }
        bool mods = gMenu == 2;
        if (mods && gLogroList) {
            overlayText(g, x0 + 20, y0 + 12, "LOGROS: " + std::to_string(logrosHechos()) + " de " + std::to_string(logrosTotal()), 0.6, 0x00CCFF, 1);
            for (int k = 0; k < 14; k++) {
                int i = gLogroTop + k; std::string nm; if (i >= logrosTotal()) break;
                bool have = logroInfo(i, nm);
                overlayText(g, x0 + 24, y0 + 52 + k * 22, std::string(have ? "[X] " : "[  ] ") + nm, 0.38, have ? 0x40E080 : 0x909090, 1);
            }
            overlayText(g, x0 + 20, y1 - 32, "Arriba/Abajo mover - X u O volver", 0.35, 0xB0B0B0, 1);
            return;
        }
        overlayText(g, x0 + 20, y0 + 12, mods ? "MODS" : "TRUCOS", 0.6, 0x00CCFF, 1);
        int n = mods ? M_COUNT : C_COUNT, sel = mods ? gSelMods : gSel;
        for (int k = 0, row = 0; k < n; k++) {
            if (!mods && !itemVisible(k)) continue;
            float y = y0 + 56 + (row++) * 34;
            if (k == sel) overlayRect(x0 + 10, y - 4, x1 - 10, y + 28, 0x604020, 0.95f);
            overlayText(g, x0 + 24, y, mods ? modLabel(k) : label(g, k), 0.45, k == sel ? 0x00E0FF : 0xFFFFFF, 1);
        }
        overlayText(g, x0 + 20, y1 - 32, mods ? "\x11 / Izq / Der cambiar - \x12 o SELECT cerrar   (SELECT + L + R: trucos)"
                                              : "\x11 elegir - Izq/Der cambiar (L/R de 10 en 10) - \x12 o SELECT cerrar", 0.35, 0xB0B0B0, 1);
    }
    if (gMsgFrames > 0) {
        float y = H - 46.f;
        overlayRect(0, y - 4, (float)W, y + 28, 0, 0.6f);
        overlayText(g, 16, y, gMsg, 0.42, 0xFFFFFF, 1);
    }
}
} // namespace

bool meetingSolid(Game& g, Instance* p, double x, double y) {
    static int oSolid = -2; if (oSolid == -2) oSolid = objByName(g, "oSolid");
    if (oSolid < 0) return false;
    float ox = p->x, oy = p->y; p->x = (float)x; p->y = (float)y; bool hit = false;
    Ctx c{p, p};
    g.eachTarget(oSolid, c, [&](Instance* s) { if (s != p && s->alive && g.instancesCollide(p, s)) { hit = true; return true; } return false; });
    p->x = ox; p->y = oy; return hit;
}
void placeAtEntrance(Game& g, Instance* p) {
    for (int side = 0; side < 2; side++)
        for (int dx = 40; dx <= 240; dx += 8) {   // desde 40 px: mas cerca, Kaho cae en la zona de salida y el juego la manda a la sala vecina
            double x = side == 0 ? dx : g.roomW - dx;
            // de abajo arriba: el suelo mas bajo junto al borde (la entrada a ras de suelo; la roca por encima de los techos no tiene colision)
            for (double y = g.roomH - 6; y >= 16; y -= 2)
                if (!meetingSolid(g, p, x, y) && meetingSolid(g, p, x, y + 2)) {   // libre = cabe la mascara entera de Kaho
                    p->x = p->xprev = (float)x; p->y = p->yprev = (float)y; p->hspeed = p->vspeed = 0;
                    vs::geomTouchObj(p->obj); vs::gGeomEpoch++;
                    logf("[trucos] Kaho en la entrada de %s: %.0f, %.0f\n", g.d.rooms[g.room].name.c_str(), x, y);
                    return;
                }
        }
    logf("[trucos] %s: no encuentro un suelo libre junto a los bordes; Kaho se queda donde esta\n", g.d.rooms[g.room].name.c_str());
}

void cheatsInit(Game& g) {
    gInfMana = testExists(gSaveDir, "infmana");
    gShowPerf = testExists(gSaveDir, "showperf");
    modsLoad();
    gVarMp = varByName(g, "mp"); gVarSetMp = varByName(g, "set_mp");
    gVarXp = varByName(g, "xp"); gVarXpMax = varByName(g, "xp_max");
    gVarPStat = varByName(g, "point_stat"); gVarPSkill = varByName(g, "point_skill");
    gWarpRooms.clear();
    for (size_t r = 0; r < g.d.rooms.size(); r++) {
        const std::string& n = g.d.rooms[r].name;
        if (isMenuRoom(n) || n == "quit_room" || n == "intro_1" || n.compare(0, 5, "test_") == 0) continue;
        if (g.d.rooms[r].insts.empty() && g.d.rooms[r].tiles.empty()) continue;
        gWarpRooms.push_back((int)r);
    }
    gOverlayHook = drawOverlay;
    gLogroToast = say;   // aviso de logro desbloqueado
    joyIconsInit(g);
    gPreDrawHook = joyIconsApply;
    bossRushModeInit(g);
}

void logroScreenStep(Game& g); bool logroScreenInput(Game& g, uint32_t b, uint32_t pr);   // logros.cpp
void cheatsStep(Game& g) {
    joyIconsApply(g);
    logroScreenStep(g);
    bossRushModeStep(g);
    {   // Correccion del port (9.2, 23-11): al bajar del tren el jugador se quedaba en depth 9 (detras de los edificios).
        // tram_travel_script pone depth 0 y pide el cambio de sala, pero en ese mismo frame el End Step del jugador ve
        // tram.go > 0 y lo vuelve a poner a 9. Solo el tren usa depth 9: si no hay un tren en marcha, se devuelve a 0.
        static int objTram = -2, varGo = -1;
        if (objTram == -2) { objTram = objByName(g, "tram"); varGo = varByName(g, "go"); }
        if (Instance* p = player(g)) if (p->depth == 9) {
            bool riding = false;
            if (objTram >= 0 && varGo >= 0) for (Instance* t : g.instancesOf(objTram)) { const Value* v = t->vars.get(varGo); if (v && v->num() > 0) riding = true; }
            if (!riding) p->depth = 0;
        }
    }
    if (gInfMana && gVarMp >= 0 && gVarSetMp >= 0)
        if (Instance* p = player(g)) p->vars[gVarMp] = g.globals[gVarSetMp];
    // Momodora: tras saltar de sala, Kaho a la entrada (primer suelo libre junto al borde izquierdo; si no, el derecho),
    // con las colisiones del juego (oSolid y sus hijos). Un frame despues de entrar, cuando la sala ya se ha creado.
    if (gMomoDraw && gPlaceOnRoom >= 0) {
        if (g.room != gPlaceOnRoom || g.pendingRoom >= 0) gPlaceAt = 0;
        else if (++gPlaceAt == 2) {
            gPlaceOnRoom = -1; gWarpTarget = -1;
            if (Instance* p = player(g)) placeAtEntrance(g, p);
        }
    }
    // tras saltar de sala: si el jugador queda fuera de los limites de la sala, se le pone dentro
    if (!gMomoDraw && gWarpTarget >= 0 && g.room == gWarpTarget && g.pendingRoom < 0) {
        if (Instance* p = player(g)) {
            p->x = std::max(48.0, std::min((double)p->x, (double)g.roomW - 48));
            p->y = std::max(48.0, std::min((double)p->y, (double)g.roomH - 96));
        }
        gWarpTarget = -1;
    }
    if (gMsgFrames > 0) gMsgFrames--;
}

bool cheatsInput(Game& g, uint32_t b) {
    if (gMomoDraw) b |= (g.in.gpBtn[2] ? 512 : 0) | (g.in.gpBtn[3] ? 1024 : 0);   // cuadrado y triangulo
    uint32_t pr = b & ~gPrevBtn; gPrevBtn = b;
    auto clearPad = [&]() { for (bool& x : g.in.gpBtn) x = false; for (float& a : g.in.gpAxis) a = 0; };
    if (!gMenuOpen && logroScreenInput(g, b, pr)) { clearPad(); return true; }   // pantalla de logros (opciones de la pausa)
    if (!gMenuOpen && bossRushModeInput(g, b, false)) return true;
    if (!gMenuOpen && gMomoDraw) {   // Momodora: SELECT es del juego; solo SELECT + L + R abre TRUCOS (sin MODS)
        if (gBlockInput) { if (b == 0) gBlockInput = false; else { clearPad(); return false; } }
        if ((b & 64) && (b & 128) && (b & 256) && (pr & (64 | 128 | 256))) {
            gMenu = 1; gMenuOpen = true; gRepeat = 0; if (!itemVisible(gSel)) gSel = stepSel(gSel, 1); clearPad(); return true;
        }
        if ((pr & 1024) && momoMandosOn() && g.frame - gFichaFrame <= 2) { mandoAbrir(); clearPad(); return true; }
        if (b & 64) g.in.gpBtn[6] = g.in.gpBtn[7] = false;   // con SELECT, L y R son para TRUCOS: ni arco ni esquivar
        return false;
    }
    if (!gMenuOpen) {
        if (gBlockInput) { if (b == 0) gBlockInput = false; else { clearPad(); return false; } }
        // SELECT: al soltarlo abre MODS; si mientras se mantiene se pulsan L y R, abre TRUCOS
        if (pr & 64) { gSelectHeld = true; gSelectUsed = false; gSelectLR = false; }
        if (gSelectHeld) {
            if ((b & 64) && (b & 128) && (b & 256) && !gSelectUsed) {
                gSelectUsed = true; gMenu = 1; gLogroResetArm = 0; gMenuOpen = true; gRepeat = 0; clearPad(); return true;
            }
            if (b & (128 | 256)) gSelectLR = true;   // tocar L o R con SELECT nunca abre MODS al soltar
            if (!(b & 64)) {
                gSelectHeld = false;
                if (!gSelectUsed && !gSelectLR) { gMenu = 2; gMenuOpen = true; gRepeat = 0; clearPad(); return true; }
            }
            clearPad();   // mientras se mantiene SELECT el juego no recibe el mando (SELECT no tiene uso en el juego)
            return false;
        }
        return false;
    }
    clearPad();
    if (gMsgFrames > 0) gMsgFrames--;
    uint32_t dirs = b & 15, act = pr;   // repeticion al mantener una direccion
    if (dirs) { if (++gRepeat > 24 && gRepeat % 4 == 0) act |= dirs; } else gRepeat = 0;
    if (gMenu == 3) { mandoPulsado(act, pr); return true; }
    if (gMenu == 4) { if (pr & 16) gVerOcultos = !gVerOcultos; if (pr & 32) { gMenuOpen = false; gBlockInput = true; } return true; }
    if (gMenu == 2 && gLogroList) {   // lista de logros: arriba/abajo, X u O vuelve a MODS
        int n = logrosTotal();
        if (act & 1) gLogroTop = std::max(0, gLogroTop - 1);
        if (act & 2) gLogroTop = std::min(std::max(0, n - 14), gLogroTop + 1);
        if (pr & (16 | 32)) gLogroList = false;
        if (pr & 64) { gLogroList = false; gMenuOpen = false; gBlockInput = true; }
        return true;
    }
    if (gMenu == 2) {
        if (act & 1) gSelMods = (gSelMods + M_COUNT - 1) % M_COUNT;
        if (act & 2) gSelMods = (gSelMods + 1) % M_COUNT;
        if (pr & 4) modActivate(g, gSelMods, -1);
        if (pr & 8) modActivate(g, gSelMods, +1);
        if (gMenuOpen && (pr & 16)) modActivate(g, gSelMods, 0);
        if (gMenuOpen && (pr & (32 | 64))) { gMenuOpen = false; gBlockInput = true; }
        return true;
    }
    if (act & 3) gLogroResetArm = 0;   // al moverse se cancela la confirmacion
    if (!itemVisible(gSel)) gSel = stepSel(gSel, 1);
    if (act & 1) gSel = stepSel(gSel, -1);
    if (act & 2) gSel = stepSel(gSel, +1);
    if (act & 4) activate(g, gSel, -1);
    if (act & 8) activate(g, gSel, +1);
    if (gSel == C_WARP && !gWarpRooms.empty()) {
        int n = (int)gWarpRooms.size();
        if (pr & 128) gWarpSel = ((gWarpSel - 10) % n + n) % n;
        if (pr & 256) gWarpSel = (gWarpSel + 10) % n;
    }
    if (gMenuOpen && (pr & 16)) activate(g, gSel, 0);
    if (gMenuOpen && (pr & (32 | 64))) { gMenuOpen = false; gBlockInput = true; }
    return true;   // el frame en que se cierra tampoco avanza
}

void momoLogrosAbrir() { gMenu = 4; gMenuOpen = true; gRepeat = 0; gVerOcultos = false; }
void mandoAbrir() { gFichaTipo = momoTipo() == 3; gMenu = 3; gMenuOpen = true; gRepeat = 0; gMandoSel = 0; gMandoEspera = false; }
bool fichaControles(int tipo) {
    static bool mirado = false;
    if (!mirado) {
        mirado = true;
#ifdef __vita__
        const std::string ruta = "app0:";
#else
        const char* dir = std::getenv("VS_FICHA"); const std::string ruta = dir ? std::string(dir) + "/" : "";
#endif
        if (!ruta.empty()) for (int k = 0; k < 2; k++) { int w = 0, h = 0; gFichaTex[k] = gfx::loadDynamic(ruta + (k ? "controles_txt.png" : "controles.png"), w, h); if (gFichaTex[k] == -1) gFichaTex[k] = 0; }
        logf("[mandos] ficha de controles: %s%c", gFichaTex[0] && gFichaTex[1] ? "la de la Vita" : "la del juego", 10);
    }
    gFichaTipo = tipo == 2;
    if (gMomoG && momoMandosOn()) gFichaFrame = gMomoG->frame;
    return gFichaVer = gFichaTex[0] && gFichaTex[1];
}
// Sin ficha propia, el juego dibuja A saltar, X golpear, Y usar, LB cambiar y "RB arco, B esquivar" (tipo 1) o "RB esquivar, B arco"
// (tipo 2): mientras la dibuja, cada icono es el boton de esa accion. tipo 0 = dejarlos como estaban.
void fichaIconos(int tipo) {
    if (!gMomoG || !momoMandosOn() || gBotones.size() < 10) return;
    const int* m = gMods.mando[tipo == 2];
    auto f = gBotones;
    if (tipo) {
        const struct { int foto, accion; } kF[6] = {{1, A_SALTAR}, {2, A_GOLPEAR}, {3, A_USAR}, {5, A_CAMBIAR}, {7, tipo == 1 ? A_ARCO : A_ESQUIVAR}, {4, tipo == 1 ? A_ESQUIVAR : A_ARCO}};
        for (auto& k : kF) f[k.foto] = gBotones[kBotonSony[m[k.accion]]];
    }
    for (size_t i = 0; i < gMomoG->d.sprites.size(); i++) if ((gMomoG->d.sprites[i].name == "s360_1Keys" || gMomoG->d.sprites[i].name == "s360_2Keys") && gMomoG->sprites[i].frames.size() == f.size()) gMomoG->sprites[i].frames = f;
}

void modsGuardar() { modsSave(); }   // trucos_aqua.cpp: letra e idioma
} // namespace vs
