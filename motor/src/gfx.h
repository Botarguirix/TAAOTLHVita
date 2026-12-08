// Renderer 2D: GL de funcion fija con arrays de cliente (desktop GL via SDL2 en PC, vitaGL en Vita).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace gfx {

void init(const std::string& texDir, size_t budgetBytes);
void setScreen(int pixelW, int pixelH, int logicalW, int logicalH);
void beginFrame();
void clear(uint32_t bgrColor);
// view (mundo) -> port (coordenadas logicas de ventana)
bool sinEfecto(float alpha);       // con la mezcla actual (normal o aditiva, sin shader) ese alfa no cambia nada
bool cameraRect(double r[4]);   // lo que ve la camara (x0, y0, x1, y1); false si no hay camara o esta girada
void setCamera(double vx, double vy, double vw, double vh, double px, double py, double pw, double ph, double angle);
void setBlend(int mode);            // bm_normal 0, bm_add 1, bm_max 2, bm_subtract 3
void setBlendExt(int src, int dst); // bm_zero 1 .. bm_src_alpha_sat 11 (GMS)
void setFilter(bool linear);
void setRepeat(bool repeat);
// tex: >= 0 pagina, <= -1000 dinamica, -1 blanco. uv en pixeles de textura.
void quad(int tex, const float xy[8], const float uvPix[8], const uint32_t bgr[4], float alpha);
// grabacion de quads (atajos que dibujan lo mismo varias veces en un frame): con un vector puesto, quad() anota la textura
// y los vertices que manda al lote; quadReplay los vuelve a mandar tal cual. Devuelve false si no se puede repetir
// (alguna textura dinamica: superficies). Solo dentro del mismo frame (las texturas de las paginas ya estan resueltas).
struct QuadRec { int tex; uint8_t v[80]; };
void quadRecord(std::vector<QuadRec>* r, bool soloGrabar = false);   // soloGrabar: no dibuja (luego quadReplay)
bool quadReplayable(const std::vector<QuadRec>& r);
void quadReplay(const std::vector<QuadRec>& r);
// n quads con los mismos uv, color y alfa directo a la grabacion (solo en quadRecord(.., true), sin HUD ni superficies);
// false = no aplica (usar quad). Mismos vertices que quad().
// Particulas: escribir quads (6 vertices cada uno, como quad()) directamente en el lote. quadsAbrir reserva sitio para n y da
// 1/ancho y 1/alto de la pagina (nullptr: no se puede); quadsCerrar devuelve lo que sobro.
struct Vert { float x, y, u, v; uint32_t c; };   // c: 0xAABBGGRR
Vert* quadsAbrir(int tex, int n, float& iw, float& ih);
void quadsCerrar(int sobran);
bool quadsRecord(int tex, const float* xy, int n, const float uvPix[8], uint32_t c, float alpha);
void tris(int tex, int n, const float* xy, const float* uvPix, const uint32_t* bgr, const float* alpha);
void line(float x1, float y1, float x2, float y2, uint32_t c1, uint32_t c2, float alpha, float width);
void flush();
void finishGpu();   // flush + glFinish (diagnostico save/gpudebug)
extern bool gNoSelfCopy;   // diagnostico: save/sincopia
extern bool gGfxCheck;   // diagnostico: save/gfxcheck
extern bool gNoSurfPool;
extern int gFbosCreated;   // diagnostico: save/surfstress
void endFrame();
// Momodora: superficies (render a textura). Handle de textura dinamica (<= -1000) dibujable con quad().
int surfaceCreate(int w, int h);
void surfaceFree(int h);
bool surfaceExists(int h);
bool surfaceSize(int h, int& w, int& hh);
bool surfaceSetTarget(int h);
void surfaceResetTarget();
int surfaceTarget();
// Momodora: shaders de GameMaker (GLSL de escritorio en PC). -1 = sin shader (funcion fija).
int shaderCreate(const std::string& vs, const std::string& fs, std::string& log);
void shaderSet(int idx);
int shaderCurrent();
int shaderUniform(int idx, const std::string& name);
void shaderUniformF(int loc, const float* v, int n);
void colorMask(bool r, bool g, bool b, bool a);   // draw_set_colour_write_enable
void clearAlpha(uint32_t bgr, float a);
uint32_t surfaceGetPixel(int h, int x, int y);
// Escala del HUD (9.4): mientras esta activa, lo que se dibuja se encoge hacia una esquina o el centro de la vista.
// hudAnchor elige el ancla por llamada de dibujo (segun su punto de origen); hudLock la fija durante un texto entero.
// Los quads que cubren mas del 60 % de la vista a lo ancho y a lo alto (velos de pantalla completa) no se escalan.
struct HudState { bool on = false; float s = 1, l = 0, t = 0, w = 1, h = 1, ax = 0, ay = 0; bool lock = false; };
HudState hudGet();
void hudSet(const HudState& st);
void hudAnchor(float x, float y);
void hudLock(bool on);

bool texSize(int tex, int& w, int& h);
int pageState(int tex);   // diagnostico: 1 cargada, 0 no, -1 fallida, -2 esperando reintento
int loadDynamic(const std::string& path, int& w, int& h); // -1 si falla
void freeDynamic(int handle);
int createDynamic(const unsigned char* rgba, int w, int h, bool linear);   // textura RGBA propia del runner
int maxTextureSize();
bool loadDynamicStrip(const std::string& path, int frames, std::vector<int>& handles, std::vector<int>& offs, int& w, int& h, int& chunkW);
void setPageSize(int page, int w, int h);
void stats(int& pagesLoaded, size_t& bytes);
extern uint64_t gVertsTotal, gDrawsTotal;
extern std::string gShaderCacheDir;   // Vita: carpeta donde guardar los shaders compilados (vacia = sin cache)
void preload(int page);              // pide la pagina al hilo cargador (cambio de room, objetos nuevos)
void preloadAll();   // todas las paginas, si ocupan menos de la mitad del presupuesto
void roomStart();                    // el siguiente frame carga ya lo visible (entrada a sala sin parpadeo)

struct Perf { int loads = 0, evictions = 0, draws = 0, uploadFails = 0, asyncLoads = 0, missing = 0; double waitMs = 0, loadMs = 0, readMs = 0, inflateMs = 0, uploadMs = 0, swapMs = 0, flushMs = 0, fogMs = 0; long verts = 0; int gpuFreeMB = -1; };
Perf& perf();                        // contadores acumulados; el llamador los resetea
int gpuFreeMB();                     // memoria libre de vitaGL en MB (PC: -1)
void setDiscard(bool d);   // frame sin GPU: logica y eventos Draw si, dibujo no (ver gfx.cpp)
bool discarding();
extern bool gUploadDebug;   // anota cada subida de pagina (save/drawdebug)
void debugEvict(int tex);   // diagnostico: descarga una pagina
void flushLog();   // vuelca los mensajes guardados antes de tener gLogHook
extern void (*gLogHook)(const char*); // destino de los avisos de gfx (el runtime lo apunta a logf)

} // namespace gfx
