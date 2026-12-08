#include "gfx.h"
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <unordered_map>
#include <zlib.h>
#include <vector>

#ifdef __vita__
#include <vitaGL.h>
#include <psp2/gxm.h>
#else
#include <SDL_opengl.h>
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_FUNC_REVERSE_SUBTRACT
#define GL_FUNC_REVERSE_SUBTRACT 0x800B
#endif
#ifndef GL_FUNC_ADD
#define GL_FUNC_ADD 0x8006
#endif
#ifndef GL_MAX
#define GL_MAX 0x8008
#endif
#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#endif
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#endif

#include "../third_party/stb_image.h"   // implementacion en stbimpl.cpp
#include "sysmutex.h"
#include "lz4lite.h"
#include <deque>
#include <pthread.h>

#if !defined(__vita__)
typedef void (*PFN_BlendEquation)(GLenum);
static PFN_BlendEquation pglBlendEquation = nullptr;
typedef void (*PFN_GenFB)(GLsizei, GLuint*); typedef void (*PFN_BindFB)(GLenum, GLuint); typedef void (*PFN_FBTex)(GLenum, GLenum, GLenum, GLuint, GLint);
typedef GLenum (*PFN_CheckFB)(GLenum); typedef void (*PFN_DelFB)(GLsizei, const GLuint*);
static PFN_GenFB pglGenFramebuffers; static PFN_BindFB pglBindFramebuffer; static PFN_FBTex pglFramebufferTexture2D;
static PFN_CheckFB pglCheckFramebufferStatus; static PFN_DelFB pglDeleteFramebuffers;
typedef GLuint (*PFN_CreateShader)(GLenum); typedef void (*PFN_ShaderSource)(GLuint, GLsizei, const char* const*, const GLint*);
typedef void (*PFN_U1)(GLuint); typedef void (*PFN_GetIv)(GLuint, GLenum, GLint*); typedef void (*PFN_GetLog)(GLuint, GLsizei, GLsizei*, char*);
typedef GLuint (*PFN_CreateProgram)(); typedef void (*PFN_Attach)(GLuint, GLuint); typedef void (*PFN_BindAttr)(GLuint, GLuint, const char*);
typedef GLint (*PFN_GetUL)(GLuint, const char*); typedef GLint (*PFN_GetAL)(GLuint, const char*); typedef void (*PFN_Uf)(GLint, GLsizei, const GLfloat*); typedef void (*PFN_U1i)(GLint, GLint);
typedef void (*PFN_UM4)(GLint, GLsizei, GLboolean, const GLfloat*); typedef void (*PFN_VAP)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
static PFN_CreateShader pglCreateShader; static PFN_ShaderSource pglShaderSource; static PFN_U1 pglCompileShader, pglLinkProgram, pglUseProgram, pglEnableVertexAttribArray, pglDisableVertexAttribArray;
static PFN_GetIv pglGetShaderiv, pglGetProgramiv; static PFN_GetLog pglGetShaderInfoLog, pglGetProgramInfoLog; static PFN_CreateProgram pglCreateProgram;
static PFN_Attach pglAttachShader; static PFN_BindAttr pglBindAttribLocation; static PFN_GetUL pglGetUniformLocation; static PFN_GetAL pglGetAttribLocation;
#define glGetAttribLocation pglGetAttribLocation
static PFN_Uf pglUniform1fv, pglUniform2fv, pglUniform3fv, pglUniform4fv; static PFN_U1i pglUniform1i; static PFN_UM4 pglUniformMatrix4fv; static PFN_VAP pglVertexAttribPointer;
#define glCreateShader pglCreateShader
#define glShaderSource pglShaderSource
#define glCompileShader pglCompileShader
#define glLinkProgram pglLinkProgram
#define glUseProgram pglUseProgram
#define glEnableVertexAttribArray pglEnableVertexAttribArray
#define glDisableVertexAttribArray pglDisableVertexAttribArray
#define glGetShaderiv pglGetShaderiv
#define glGetProgramiv pglGetProgramiv
#define glGetShaderInfoLog pglGetShaderInfoLog
#define glGetProgramInfoLog pglGetProgramInfoLog
#define glCreateProgram pglCreateProgram
#define glAttachShader pglAttachShader
#define glBindAttribLocation pglBindAttribLocation
#define glGetUniformLocation pglGetUniformLocation
#define glUniform1fv pglUniform1fv
#define glUniform2fv pglUniform2fv
#define glUniform3fv pglUniform3fv
#define glUniform4fv pglUniform4fv
#define glUniform1i pglUniform1i
#define glUniformMatrix4fv pglUniformMatrix4fv
#define glVertexAttribPointer pglVertexAttribPointer
#define glGenFramebuffers pglGenFramebuffers
#define glBindFramebuffer pglBindFramebuffer
#define glFramebufferTexture2D pglFramebufferTexture2D
#define glCheckFramebufferStatus pglCheckFramebufferStatus
#define glDeleteFramebuffers pglDeleteFramebuffers
#include <SDL.h>
#endif

namespace gfx {

struct Tex {
    GLuint id = 0; int w = 1, h = 1; size_t bytes = 0; uint64_t lastUse = 0; bool loaded = false; bool failed = false;
    uint64_t retryAt = 0; // si no hubo memoria de GPU, no reintentar hasta este frame
    bool pending = false; // pedida al hilo cargador
    int filt = -1, wrap = -1; // estado GL actual de la textura (evita glTexParameteri redundantes)
    bool linear = false;      // siempre con filtro lineal (atlas de la fuente del sistema)
    int div = 1;              // superficie: pixeles reales = tamano / div (capa de luces de Aquatic)
    GLuint fbo = 0;           // Momodora: superficie (render a textura); se muestrea invertida en vertical
};
struct Vtx { float x, y, u, v; uint8_t r, g, b, a; };

static std::string gTexDir;
static size_t gBudget = 0, gBytes = 0;
static int gMaxTex = 4096;   // lado maximo de textura que se usa (min(GL_MAX_TEXTURE_SIZE, 4096))
static std::vector<Tex> gPages;
static std::unordered_map<int, Tex> gDyn;
static int gNextDyn = -1000;
static GLuint gWhite = 0;
static uint64_t gFrame = 0;
static int gPixW = 960, gPixH = 544, gLogW = 960, gLogH = 544;
// Momodora: destino de dibujo (pantalla o superficie). gTW/gTH pixeles, gTLW/gTLH coordenadas logicas.
static int gTW = 960, gTH = 544, gTLW = 960, gTLH = 544; static int gTarget = 0;   // 0 = pantalla, si no handle de superficie
struct CamState { bool set = false; double a[9]; };
static CamState gCam;   // ultima camara puesta en el destino actual
static bool gMask[4] = {true, true, true, true};   // draw_set_colour_write_enable
// Momodora: shaders de GameMaker (GLSL). Programa activo (0 = funcion fija) y ubicaciones de sus uniformes del motor.
struct Prog { GLuint id = 0; GLint aPos = 0, aCol = 1, aTex = 2; GLint wvp = -1, mats = -1, base = -1, alpha = -1, fogp = -1, fogv = -1, light = -1; };
static float gMVP[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};   // proyeccion * vista (columnas)
static std::vector<Prog> gProgs; static int gProg = -1;
struct TgtSave { int target, tw, th, tlw, tlh; CamState cam; GLint scissor; };
static std::vector<TgtSave> gTgtStack;
static std::vector<Vtx> gBatch;
static int gBatchTex = -2;
static bool gLinear = false, gRepeat = false;
static int gBlendSrc = GL_SRC_ALPHA, gBlendDst = GL_ONE_MINUS_SRC_ALPHA, gBlendEq = 0;
static void applyBlend();

#if !defined(__vita__)
typedef void (*PFN_CompTex)(GLenum, GLint, GLenum, GLsizei, GLsizei, GLint, GLsizei, const void*);
static PFN_CompTex pglCompressedTexImage2D = nullptr;
#define glCompressedTexImage2D pglCompressedTexImage2D
#endif
static Perf gPerf;
static std::vector<std::pair<uint64_t, std::vector<unsigned char>>> gUploadKeep; // datos subidos aun "en vuelo"
// Vita: una pagina subida a mitad de un frame (entrada a sala: se carga lo visible mientras se dibuja) a veces quedaba
// vacia en la GPU (retratos de Wyatt y Vladyn en la seleccion de personaje, pagina 59). Subirla otra vez entre frames
// la arregla siempre (comprobado). Se vuelve a subir al empezar el frame siguiente, con el bufer que ya se guarda.
static bool gInFrame = false;
static std::unordered_map<int, long> gTexVerts;   // diagnostico: vertices por textura en el frame anotado
Perf& perf() { return gPerf; }
static size_t gpuFree();
int gpuFreeMB() {
#ifdef __vita__
    return (int)(gpuFree() >> 20);
#else
    return -1;
#endif
}
// el log del runner (vs::logf) vive en runtime.cpp; gfx no depende de el: se usa un puntero que fija el runtime
void (*gLogHook)(const char*) = nullptr;
static std::string gPendingLog;   // mensajes de init() anteriores al registro
void flushLog() { if (gLogHook && !gPendingLog.empty()) { gLogHook(gPendingLog.c_str()); gPendingLog.clear(); } }
static void gfxLog(const char* fmt, ...) {
    char b[512]; va_list ap; va_start(ap, fmt); std::vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    if (gLogHook) gLogHook(b);
    else { std::fputs(b, stdout); gPendingLog += b; }   // antes de que el runtime abra el registro: se guarda y se vuelca luego
}

static double nowMs() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

static void texParams(GLuint id) {
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

// Archivo .vdx (generado por tools/build_vsdata.py): "VDX3" (o "VDX2"), w, h (textura, multiplos de 4), ancho/alto
// reales, formato GL (DXT1/DXT5), tamano DXT, tamano comprimido (0 = sin comprimir), datos. Los bloques S3TC se suben
// tal cual: sin decodificar PNG y 4-8x menos memoria. VDX3 usa RLE por bloques (descompresion ~memcpy); VDX2 usa
// zlib, que en la Vita costaba 200-300 ms por pagina de 2048x2048.
static bool unrle(const unsigned char* src, size_t srcLen, unsigned char* dst, size_t dstLen, size_t bs) {
    const unsigned char* end = src + srcLen; size_t o = 0;
    while (src + 4 <= end) {
        uint32_t tok; std::memcpy(&tok, src, 4); src += 4;
        size_t n = tok & 0x7fffffff;
        if (tok & 0x80000000u) {
            if (src + bs > end || o + n * bs > dstLen) return false;
            for (size_t k = 0; k < n; k++, o += bs) std::memcpy(dst + o, src, bs);
            src += bs;
        } else {
            if (src + n * bs > end || o + n * bs > dstLen) return false;
            std::memcpy(dst + o, src, n * bs); src += n * bs; o += n * bs;
        }
    }
    return o == dstLen;
}

static void evictBytes(size_t want, const Tex* keep);
#ifdef __vita__
// vitaGL sube las paginas DXT cuadradas con una copia asincrona (sceGxmTransferCopy) desde un bufer temporal; con muchas paginas
// en una carga quedaban vacias o con los bloques desordenados. Aqui se espera a esa copia y se escriben los bloques con la CPU.
static inline uint32_t spread(uint32_t v) { v = (v | v << 8) & 0xff00ff; v = (v | v << 4) & 0xf0f0f0f; v = (v | v << 2) & 0x33333333; return (v | v << 1) & 0x55555555; }
static void fixDxt(const unsigned char* src, uint32_t w, uint32_t h, uint32_t fmt, bool log, const char* name) {
    int tf = sceGxmTransferFinish();
    if (w != h || (w & (w - 1)) || w > 2048) return;   // las demas las ordena vitaGL con la CPU
    uint64_t* dst = (uint64_t*)vglGetTexDataPointer(GL_TEXTURE_2D);
    if (!dst) { gfxLog("[gfx] %s: sin puntero de textura\n", name); return; }
    const uint64_t* s = (const uint64_t*)src; uint32_t nb = w / 4, q = fmt == 0x83F0 || fmt == 0x83F1 ? 1 : 2;
    if (log) {   // cuantos bloques habia dejado bien vitaGL, segun los dos ordenes posibles (x o y en el bit bajo)
        int n = 0, yl = 0, xl = 0;
        for (uint32_t y = 0; y < nb; y += 5) for (uint32_t x = 0; x < nb; x += 7) {
            uint64_t v = s[(y * nb + x) * q + q - 1]; n++;
            yl += dst[(spread(x) << 1 | spread(y)) * q + q - 1] == v; xl += dst[(spread(y) << 1 | spread(x)) * q + q - 1] == v;
        }
        gfxLog("[dxt] %s: finish %x, %d bloques mirados, iguales y-bajo %d, x-bajo %d\n", name, tf, n, yl, xl);
    }
    double t0 = nowMs();
    // escritura en orden de destino: la memoria de la GPU no tiene cache y asi se agrupan las escrituras
    auto un = [](uint32_t v) { v &= 0x55555555; v = (v | v >> 1) & 0x33333333; v = (v | v >> 2) & 0xf0f0f0f; v = (v | v >> 4) & 0xff00ff; return (v | v >> 8) & 0xffff; };
    for (uint32_t k = 0, N = nb * nb; k < N; k++) {
        const uint64_t* b = s + (un(k) * nb + un(k >> 1)) * q;
        *dst++ = b[0]; if (q == 2) *dst++ = b[1];
    }
    __sync_synchronize();
    if (log) gfxLog("[dxt] %s: escrita en %.1f ms\n", name, nowMs() - t0);
}
#endif
// Memoria de GPU: antes se subia sin mirar y, al agotarse, vitaGL dejaba la textura vacia (sprites invisibles).
static size_t gpuFree() {
#ifdef __vita__
    return vglMemFree(VGL_MEM_ALL);
#else
    return (size_t)1 << 40;
#endif
}
#ifdef __vita__
// vitaGL llena toda la VRAM antes de usar la RAM: con muchas paginas quedaba menos de 1 MB (sospechosa de los GPUCRASH). Mientras se sube
// una pagina se le niega la VRAM si dejaria menos de este margen, y vitaGL pasa el mismo a la RAM. Si la RAM anda justa, como antes.
static constexpr size_t kVramMargen = 12u * 1024 * 1024, kRamMinima = 8u * 1024 * 1024;
static bool gSubiendoPagina = false; static int gPaginasRam = 0;
extern "C" void* __real_vgl_memalign(size_t align, size_t size, int type);
extern "C" void* __wrap_vgl_memalign(size_t align, size_t size, int type) {
    if (gSubiendoPagina && type == VGL_MEM_VRAM && vglMemFree(VGL_MEM_VRAM) < size + kVramMargen && vglMemFree(VGL_MEM_RAM) > size + kRamMinima) {
        if (!gPaginasRam++) gfxLog("[gfx] margen de VRAM: las paginas siguientes van a la RAM%c", 10);
        return nullptr;
    }
    return __real_vgl_memalign(align, size, type);
}
#endif
static constexpr size_t kGpuReserve = 24u * 1024 * 1024; // para buffers de vertices, framebuffers, fuentes...
// deja sitio para 'need' bytes expulsando paginas viejas (vitaGL libera de forma diferida: se cuenta lo expulsado)
static void makeRoom(size_t need, const Tex* keep) {
    size_t f = gpuFree();
    if (f >= need + kGpuReserve) return;
    evictBytes(need + kGpuReserve - f, keep);
}
static GLenum gLastGlError = GL_NO_ERROR;   // ultimo error de GL visto en una subida (diagnostico)
bool gUploadDebug = false;                  // save/drawdebug: anota cada subida de pagina
static bool uploadFailed() {
    GLenum e = glGetError(), last = GL_NO_ERROR;
    while (e != GL_NO_ERROR) { last = e; e = glGetError(); }
    gLastGlError = last;
    return last == GL_OUT_OF_MEMORY;
}

// Lectura + descompresion de un .vdx (sin GL: se usa tambien desde el hilo cargador). Devuelve false si no existe o
// esta danado. Bufer PROPIO por textura, liberado unos frames despues de subirlo: vitaGL puede copiar los datos de
// forma diferida, y al reutilizar un unico bufer la pagina siguiente sobrescribia a la anterior antes de llegar a la
// GPU (en la Vita salian trozos de otra textura: sprites "invisibles" o cambiados).
// Lectura de la tarjeta: cabecera + datos tal cual estan en el archivo (comprimidos o no)
static bool readVdxRaw(const std::string& path, uint32_t hdr[8], std::vector<unsigned char>& payload, double& readMs) {
    double t0 = nowMs();
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::setvbuf(f, nullptr, _IONBF, 0); // lectura directa en bloques grandes (sin el buffer pequeno de newlib)
    if (std::fread(hdr, 4, 8, f) != 8) { std::fclose(f); return false; }
    bool known = !std::memcmp(hdr, "VDX4", 4) || !std::memcmp(hdr, "VDX3", 4) || !std::memcmp(hdr, "VDX2", 4);
    if (!known) { std::fclose(f); return false; }
    size_t n = hdr[7] ? hdr[7] : hdr[6];
    if (!hdr[7]) payload.reserve(n + lz4lite::kSlack);
    payload.resize(n);
    bool ok = std::fread(payload.data(), 1, n, f) == n;
    std::fclose(f);
    readMs += nowMs() - t0;
    return ok;
}

// Descompresion a bloques DXT (sin E/S: en el hilo descompresor, en paralelo con la lectura de la pagina siguiente)
static bool decodeVdx(const uint32_t hdr[8], std::vector<unsigned char>& payload, std::vector<unsigned char>& buf, double& inflMs) {
    if (!hdr[7]) { buf = std::move(payload); return buf.size() == hdr[6]; }
    double t1 = nowMs();
    bool ok;
    buf.reserve(hdr[6] + lz4lite::kSlack);   // VDX4: margen para las copias de 8 bytes, sin realojar
    buf.resize(hdr[6]);
    if (!std::memcmp(hdr, "VDX4", 4)) {   // VDX4: LZ4 (lz4lite.h), ~45 % menos bytes que VDX3
        buf.resize(hdr[6] + lz4lite::kSlack);
        ok = lz4lite::decompressFast(payload.data(), payload.size(), buf.data(), hdr[6]);
        buf.resize(hdr[6]);
    } else if (!std::memcmp(hdr, "VDX3", 4)) {
        size_t bs = hdr[5] == 0x83F0 || hdr[5] == 0x83F1 ? 8 : 16; // DXT1 : DXT5
        ok = unrle(payload.data(), payload.size(), buf.data(), buf.size(), bs);
    } else {
        uLongf len = (uLongf)buf.size();
        ok = uncompress(buf.data(), &len, payload.data(), (uLong)payload.size()) == Z_OK && len == buf.size();
    }
    inflMs += nowMs() - t1;
    std::vector<unsigned char>().swap(payload);
    return ok;
}

static bool readVdx(const std::string& path, uint32_t hdr[8], std::vector<unsigned char>& buf, double& readMs, double& inflMs) {
    std::vector<unsigned char> payload;
    return readVdxRaw(path, hdr, payload, readMs) && decodeVdx(hdr, payload, buf, inflMs);
}

// sube a GL un .vdx ya leido (hilo principal)
static bool uploadVdx(const std::string& path, const uint32_t hdr[8], std::vector<unsigned char>& buf, Tex& t, int& realW, int& realH) {
#if !defined(__vita__)
    if (!glCompressedTexImage2D) return false;
#endif
    double t2 = nowMs();
    makeRoom(buf.size(), &t);
    uploadFailed(); // limpiar errores previos
    size_t freeBefore = gUploadDebug ? gpuFree() : 0;
#ifdef __vita__
    size_t vb = gUploadDebug ? vglMemFree(VGL_MEM_VRAM) : 0, rb = gUploadDebug ? vglMemFree(VGL_MEM_RAM) : 0, pb = gUploadDebug ? vglMemFree(VGL_MEM_PHYCONT) : 0;
#else
    size_t vb = 0, rb = 0, pb = 0;
#endif
    GLuint id; glGenTextures(1, &id); texParams(id);
#ifdef __vita__
    gSubiendoPagina = true;
#endif
    glCompressedTexImage2D(GL_TEXTURE_2D, 0, (GLenum)hdr[5], (GLsizei)hdr[1], (GLsizei)hdr[2], 0, (GLsizei)hdr[6], buf.data());
#ifdef __vita__
    gSubiendoPagina = false;
#endif
#ifdef __vita__
    // vitaGL copia las texturas DXT a un bufer intermedio y las pasa a la GPU de forma asincrona: sin esperar, algunas
    // paginas quedaban vacias (retratos de Wyatt y Vladyn en la seleccion de personaje, pagina 59), segun el momento.
    // Esperar a la GPU tras cada subida lo evita; solo hay subidas al cambiar de sala o al ver algo nuevo.
#endif
    bool failed = uploadFailed();
#ifdef __vita__
    if (!failed) fixDxt(buf.data(), hdr[1], hdr[2], hdr[5], gUploadDebug, path.c_str());
#endif
    gPerf.uploadMs += nowMs() - t2;
    if (gUploadDebug) {
#ifdef __vita__
        size_t va = vglMemFree(VGL_MEM_VRAM), ra = vglMemFree(VGL_MEM_RAM), pa = vglMemFree(VGL_MEM_PHYCONT);
#else
        size_t va = 0, ra = 0, pa = 0;
#endif
        gfxLog("[gfx] subida %s: id %u, %ux%u fmt %x, %u KB, error GL %x, libre %u -> %u KB (VRAM -%d, RAM -%d, phycont -%d KB), frame %llu\n", path.c_str(), id, hdr[1], hdr[2], hdr[5],
               (unsigned)(buf.size() >> 10), (unsigned)gLastGlError, (unsigned)(freeBefore >> 10), (unsigned)(gpuFree() >> 10),
               (int)(((long long)vb - (long long)va) >> 10), (int)(((long long)rb - (long long)ra) >> 10), (int)(((long long)pb - (long long)pa) >> 10), (unsigned long long)gFrame);
    }
    if (failed) {
        glDeleteTextures(1, &id); gPerf.uploadFails++;
        gfxLog("[gfx] sin memoria de GPU para %s (%u KB, libre %u KB)\n", path.c_str(), (unsigned)(buf.size() >> 10), (unsigned)(gpuFree() >> 10));
        t.loaded = false; t.retryAt = gFrame + 30;
        return false;
    }
    t.id = id; t.w = (int)hdr[1]; t.h = (int)hdr[2]; t.bytes = buf.size(); t.loaded = true; t.filt = GL_NEAREST; t.wrap = GL_CLAMP_TO_EDGE;
    gUploadKeep.push_back({gFrame, std::move(buf)});
    realW = (int)hdr[3]; realH = (int)hdr[4];
    return true;
}

static bool loadVdx(const std::string& path, Tex& t, int& realW, int& realH) {
    uint32_t hdr[8]; std::vector<unsigned char> buf;
    if (!readVdx(path, hdr, buf, gPerf.readMs, gPerf.inflateMs)) return false;
    return uploadVdx(path, hdr, buf, t, realW, realH);
}

// ---------------------------------------------------------------- hilo cargador de paginas
// Leer una pagina de 2048x2048 de la tarjeta cuesta 70-90 ms en la Vita: hecho en el hilo principal eran tirones de
// 5 frames cada vez que aparecia un sprite nuevo. El hilo (nucleo 2) lee y descomprime; el principal solo sube a GL.
// Mientras la pagina no esta lista, lo que la usa no se dibuja (un par de frames).
struct LoadRes { int tex; uint32_t hdr[8]; std::vector<unsigned char> buf, payload; bool ok; double readMs, inflMs; };
static vs::SysMutex* gLMx = nullptr;
static vs::SysSema* gLSema = nullptr;
static std::deque<int> gLJobs;          // paginas pedidas (con gLMx)
static std::vector<LoadRes> gLDone;     // leidas, pendientes de subir (con gLMx)
static int gLBusy = -1;                 // pagina que el hilo esta leyendo ahora (con gLMx)
// Lectura y descompresion en hilos distintos (nucleo 2 lee, nucleo 3 descomprime): mientras se descomprime una pagina
// ya se esta leyendo la siguiente. En la Vita descomprimir una pagina VDX4 cuesta ~34 ms y leerla ~90 ms.
static std::deque<LoadRes> gDecQ;       // leidas, pendientes de descomprimir (con gLMx)
static int gDecBusy = -1;               // pagina que se esta descomprimiendo (con gLMx)
static vs::SysSema* gDecSema = nullptr;
static bool gDecThread = false;
static bool gAsync = false;
static bool gSyncDraw = false;
static size_t gPendBytes = 0;          // bytes de paginas pedidas aun no subidas          // primer frame de una sala: lo visible se carga ya (sin parpadeo)

static std::string pagePath(int tex) { char p[512]; std::snprintf(p, sizeof p, "%s/%d.vdx", gTexDir.c_str(), tex); return p; }

static void* loaderMain(void*) {
    vs::pinThisThread(0x40000 /* nucleo 2 */, 0x80000 /* nucleo 3 */);
    for (;;) {
        gLSema->wait();
        int tex;
        { vs::SysLock lk(*gLMx); if (gLJobs.empty()) continue; tex = gLJobs.front(); gLJobs.pop_front(); gLBusy = tex; }
        LoadRes r; r.tex = tex; r.readMs = r.inflMs = 0;
        r.ok = readVdxRaw(pagePath(tex), r.hdr, r.payload, r.readMs);
        if (gDecThread && r.ok) { { vs::SysLock lk(*gLMx); gDecQ.push_back(std::move(r)); gLBusy = -1; } gDecSema->post(); continue; }
        if (r.ok) r.ok = decodeVdx(r.hdr, r.payload, r.buf, r.inflMs);
        { vs::SysLock lk(*gLMx); gLDone.push_back(std::move(r)); gLBusy = -1; }
    }
    return nullptr;
}

static void* decoderMain(void*) {
    vs::pinThisThread(0x80000 /* nucleo 3 */, 0x20000 /* nucleo 1 */);
    for (;;) {
        gDecSema->wait();
        LoadRes r;
        { vs::SysLock lk(*gLMx); if (gDecQ.empty()) continue; r = std::move(gDecQ.front()); gDecQ.pop_front(); gDecBusy = r.tex; }
        r.ok = decodeVdx(r.hdr, r.payload, r.buf, r.inflMs);
        { vs::SysLock lk(*gLMx); gLDone.push_back(std::move(r)); gDecBusy = -1; }
    }
    return nullptr;
}

static void startLoader() {
    if (std::getenv("VS_SYNCTEX")) { gfxLog("[gfx] VS_SYNCTEX: carga de texturas en el hilo principal\n"); return; }
    gLMx = new vs::SysMutex(); gLSema = new vs::SysSema(); gDecSema = new vs::SysSema();
    pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, 128 * 1024);
    // Descompresion en un hilo aparte: DESACTIVADA. Medido en la Vita (outer_slum_7 en frio): leer y descomprimir a la vez
    // en dos nucleos compite por la memoria (lectura 740 -> 1100 ms, descompresion 300 -> 400 ms, espera 1108 -> 1169 ms).
    constexpr bool kDecodeThread = false;
    pthread_t th2; gDecThread = kDecodeThread && pthread_create(&th2, &at, decoderMain, nullptr) == 0;
    if (gDecThread) pthread_detach(th2);
    pthread_t th; gAsync = pthread_create(&th, &at, loaderMain, nullptr) == 0;
    pthread_attr_destroy(&at);
    if (gAsync) pthread_detach(th);
    gfxLog("[gfx] cargador de texturas en segundo plano: %s (descompresion en otro hilo: %s)\n", gAsync ? "activo" : "NO", gDecThread ? "si" : "no");
}

static GLuint upload(const unsigned char* rgba, int w, int h) {
    GLuint id; glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return id;
}

void init(const std::string& texDir, size_t budget) {
    gTexDir = texDir; gBudget = budget;
    unsigned char w[4] = {255, 255, 255, 255};
    gWhite = upload(w, 1, 1);
    glDisable(GL_LIGHTING); glDisable(GL_CULL_FACE); glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND); glEnable(GL_TEXTURE_2D);
    applyBlend();   // GL empieza con (ONE, ZERO): que coincida con el estado guardado (setBlend no toca GL si no cambia)
    glEnableClientState(GL_VERTEX_ARRAY); glEnableClientState(GL_TEXTURE_COORD_ARRAY); glEnableClientState(GL_COLOR_ARRAY);
#if !defined(__vita__)
    pglBlendEquation = (PFN_BlendEquation)SDL_GL_GetProcAddress("glBlendEquation");
    pglGenFramebuffers = (PFN_GenFB)SDL_GL_GetProcAddress("glGenFramebuffers"); pglBindFramebuffer = (PFN_BindFB)SDL_GL_GetProcAddress("glBindFramebuffer");
    pglFramebufferTexture2D = (PFN_FBTex)SDL_GL_GetProcAddress("glFramebufferTexture2D"); pglCheckFramebufferStatus = (PFN_CheckFB)SDL_GL_GetProcAddress("glCheckFramebufferStatus");
    pglDeleteFramebuffers = (PFN_DelFB)SDL_GL_GetProcAddress("glDeleteFramebuffers");
#define GLP(T, n) p##n = (T)SDL_GL_GetProcAddress(#n)
    GLP(PFN_CreateShader, glCreateShader); GLP(PFN_ShaderSource, glShaderSource); GLP(PFN_U1, glCompileShader); GLP(PFN_U1, glLinkProgram);
    GLP(PFN_U1, glUseProgram); GLP(PFN_U1, glEnableVertexAttribArray); GLP(PFN_U1, glDisableVertexAttribArray); GLP(PFN_GetIv, glGetShaderiv);
    GLP(PFN_GetIv, glGetProgramiv); GLP(PFN_GetLog, glGetShaderInfoLog); GLP(PFN_GetLog, glGetProgramInfoLog); GLP(PFN_CreateProgram, glCreateProgram);
    GLP(PFN_Attach, glAttachShader); GLP(PFN_BindAttr, glBindAttribLocation); GLP(PFN_GetUL, glGetUniformLocation); GLP(PFN_GetAL, glGetAttribLocation); GLP(PFN_Uf, glUniform1fv);
    GLP(PFN_Uf, glUniform2fv); GLP(PFN_Uf, glUniform3fv); GLP(PFN_Uf, glUniform4fv); GLP(PFN_U1i, glUniform1i); GLP(PFN_UM4, glUniformMatrix4fv);
    GLP(PFN_VAP, glVertexAttribPointer);
#undef GLP
    pglCompressedTexImage2D = (PFN_CompTex)SDL_GL_GetProcAddress("glCompressedTexImage2D");
#endif
    gBatch.reserve(6 * 4096);
    { GLint mt = 0; glGetIntegerv(GL_MAX_TEXTURE_SIZE, &mt); gMaxTex = mt > 0 ? std::min(4096, (int)mt) : 4096;
      gfxLog("[gfx] GL_MAX_TEXTURE_SIZE %d (se usa %d)\n", (int)mt, gMaxTex); }
    startLoader();
}

void setPageSize(int page, int w, int h) {
    if (page >= (int)gPages.size()) gPages.resize(page + 1);
    gPages[page].w = w; gPages[page].h = h;
}

// LRU: nunca expulsa paginas usadas en este frame o el anterior, ni la que se acaba de cargar (antes la recien
// cargada podia expulsarse a si misma al pasar el limite y se recargaba en cada draw -> 1 fps en dialogos).
// expulsa paginas no usadas en este frame (las mas antiguas primero) hasta liberar 'want' bytes
static void evictBytes(size_t want, const Tex* keep) {
    size_t freed = 0;
    while (freed < want) {
        Tex* oldest = nullptr;
        for (auto& t : gPages) if (t.loaded && &t != keep && t.lastUse < gFrame && (!oldest || t.lastUse < oldest->lastUse)) oldest = &t;
        if (!oldest) break;
        glDeleteTextures(1, &oldest->id); oldest->id = 0; oldest->loaded = false; oldest->filt = oldest->wrap = -1;
        gBytes -= oldest->bytes; freed += oldest->bytes;
        gPerf.evictions++;
    }
}

static void evict(const Tex* keep) {
    while (gBytes > gBudget) {
        Tex* oldest = nullptr;
        for (auto& t : gPages) if (t.loaded && &t != keep && t.lastUse + 1 < gFrame && (!oldest || t.lastUse < oldest->lastUse)) oldest = &t;
        if (!oldest) break;
        glDeleteTextures(1, &oldest->id); oldest->id = 0; oldest->loaded = false; oldest->filt = oldest->wrap = -1; gBytes -= oldest->bytes;
        gPerf.evictions++;
    }
}

static void loadPage(int tex, Tex& t) {
    double t0 = nowMs();
    char path[512];
    int rw, rh;
    std::snprintf(path, sizeof path, "%s/%d.vdx", gTexDir.c_str(), tex);
    if (!loadVdx(path, t, rw, rh)) {
        if (t.retryAt > gFrame) return;   // falta de memoria de GPU: se reintentara mas tarde
        std::snprintf(path, sizeof path, "%s/%d.png", gTexDir.c_str(), tex);
        int cw, ch, comp;
        unsigned char* px = stbi_load(path, &cw, &ch, &comp, 4);
        if (!px) { gfxLog("[gfx] no se pudo cargar %s\n", path); t.failed = true; return; }
        t.id = upload(px, cw, ch); t.w = cw; t.h = ch; t.bytes = (size_t)cw * ch * 4; t.loaded = true;
        t.filt = GL_NEAREST; t.wrap = GL_CLAMP_TO_EDGE;
        stbi_image_free(px);
    }
    gBytes += t.bytes;
    t.lastUse = gFrame;
    evict(&t);
    gPerf.loads++; gPerf.loadMs += nowMs() - t0;
}

// sube una pagina leida por el hilo cargador
static void finishLoad(LoadRes& r) {
    if (r.tex < 0 || r.tex >= (int)gPages.size()) return;
    Tex& t = gPages[r.tex];
    if (t.pending) { t.pending = false; gPendBytes -= std::min(gPendBytes, (size_t)t.w * t.h); }
    if (t.loaded || t.failed) return;
    double t0 = nowMs();
    gPerf.readMs += r.readMs; gPerf.inflateMs += r.inflMs;   // tiempo del hilo cargador (no del principal)
    int rw, rh;
    if (!r.ok || !uploadVdx(pagePath(r.tex), r.hdr, r.buf, t, rw, rh)) {
        if (t.retryAt <= gFrame) loadPage(r.tex, t);   // sin .vdx: PNG en el hilo principal (solo datos antiguos)
        return;
    }
    gBytes += t.bytes;
    t.lastUse = gFrame;
    evict(&t);
    gPerf.loads++; gPerf.asyncLoads++; gPerf.loadMs += nowMs() - t0;
}

// recoge las paginas que el hilo ya leyo
static void pump() {
    if (!gAsync) return;
    std::vector<LoadRes> done;
    { vs::SysLock lk(*gLMx); done.swap(gLDone); }
    for (auto& r : done) finishLoad(r);
}

// urgent: se necesita para dibujar ahora (va delante de las precargas)
static void request(int tex, Tex& t, bool urgent = false) {
    if (t.pending) {
        if (!urgent) return;
        vs::SysLock lk(*gLMx);
        for (auto it = gLJobs.begin(); it != gLJobs.end(); ++it)
            if (*it == tex) { if (it != gLJobs.begin()) { gLJobs.erase(it); gLJobs.push_front(tex); } break; }
        return;
    }
    t.pending = true; gPendBytes += (size_t)t.w * t.h;
    { vs::SysLock lk(*gLMx); if (urgent) gLJobs.push_front(tex); else gLJobs.push_back(tex); }
    gLSema->post();
}

// Carga ya (lo visible al entrar en una sala). La pagina pasa al principio de la cola del hilo cargador y se espera:
// leerla aqui a la vez que el hilo lee otras hacia competir a los dos por la tarjeta (~245 ms por pagina en la Vita,
// frente a 70-90 ms leyendo de una en una).
static void loadNow(int tex, Tex& t) {
    {
        vs::SysLock lk(*gLMx);
        if (t.pending) { for (auto it = gLJobs.begin(); it != gLJobs.end(); ++it) if (*it == tex) { gLJobs.erase(it); break; } }
        else { t.pending = true; gPendBytes += (size_t)t.w * t.h; }
        bool read = gLBusy == tex || gDecBusy == tex;   // ya la esta leyendo/descomprimiendo, o falta subirla
        for (auto& r : gLDone) read |= r.tex == tex;
        for (auto& r : gDecQ) read |= r.tex == tex;
        if (!read) gLJobs.push_front(tex);
    }
    gLSema->post();
    double t0 = nowMs();
    while (t.pending && nowMs() - t0 < 3000) { vs::sysSleepMs(1); pump(); }
    gPerf.waitMs += nowMs() - t0;
    if (t.loaded) return;
    if (t.pending) { t.pending = false; gPendBytes -= std::min(gPendBytes, (size_t)t.w * t.h); }
    if (!t.failed && t.retryAt <= gFrame) loadPage(tex, t);
}

static Tex* find(int tex) {
    if (tex >= 0) {
        if (tex >= (int)gPages.size()) gPages.resize(tex + 1);
        Tex* t = &gPages[tex];
        if (!t->loaded && !t->failed && t->retryAt <= gFrame) {
            // dibujando en una superficie, la pagina se carga ya: lo que se dibuja ahi perdura y se lee despues (Momodora lee la
            // paleta de cada personaje con surface_getpixel en el primer frame; omitir el dibujo dejaba todas las paletas a 0)
            if (gAsync && !gSyncDraw && !gTarget) { request(tex, *t, true); gPerf.missing++; }
            else if (gAsync) loadNow(tex, *t);
            else loadPage(tex, *t);
        }
        return t->loaded ? t : nullptr;
    }
    auto it = gDyn.find(tex);
    return it == gDyn.end() ? nullptr : &it->second;
}

// 0 = la pagina aun no esta (no dibujar: antes se dibujaba con la textura blanca -> rectangulos blancos)
static GLuint resolve(int tex, int& w, int& h) {
    if (tex == -1) { w = h = 1; return gWhite; }
    Tex* t = find(tex);
    if (!t) { w = h = 1; return 0; }
    t->lastUse = gFrame; w = t->w; h = t->h;
    return t->id;
}

// Pide la pagina al hilo cargador (cambio de room, objetos creados): para cuando se vea, ya estara.
// No se pide si se pasaria del 85% del presupuesto o falta memoria de GPU: no se expulsa nada por adelantado.
void preload(int tex) {
    if (tex < 0) return;
    if (tex >= (int)gPages.size()) {   // las paginas reales se registran con setPageSize
        static bool warned = false;
        if (!warned) { warned = true; gfxLog("[gfx] preload: pagina %d fuera de rango (%d paginas)\n", tex, (int)gPages.size()); }
        return;
    }
    Tex& t = gPages[tex];
    if (t.loaded) { t.lastUse = gFrame; return; }
    if (t.failed || t.pending || t.retryAt > gFrame) return;
    size_t need = (size_t)t.w * t.h;
    // vglMemFree recorre todo el monton de vitaGL: llamado por cada tile al precargar las salas vecinas costaba 200-360 ms
    // de golpe (visto en el recorrido de la Vita). Se mide una vez por frame; gPendBytes ya descuenta lo pedido despues.
    static uint64_t freeFrame = ~0ull; static size_t freeCached = 0;
    if (freeFrame != gFrame) { freeFrame = gFrame; freeCached = gpuFree(); }
    if (freeCached < need + gPendBytes + 2 * kGpuReserve) return;
    if (gBytes + gPendBytes + need > gBudget / 100 * 85) return;
    if (gAsync) request(tex, t);
    else if (gSyncDraw) loadPage(tex, t);   // sin hilo: solo al cambiar de sala (como antes), nunca en mitad del juego
}

// Juego con pocas paginas (Momodora: 10, 20 MB): se piden todas al hilo cargador y se quedan. Leer una en mitad de una
// pelea paraba el dibujo 30-100 ms en la Vita (loadNow: se dibujaba en una superficie). Si no caben de sobra, no hace nada.
void preloadAll() {
    size_t total = 0;
    for (auto& t : gPages) total += (size_t)t.w * t.h;
    if (total > gBudget / 2) return;
    for (size_t k = 0; k < gPages.size(); k++) if (gPages[k].w > 0) preload((int)k);
}

void roomStart() { gSyncDraw = true; }

// diagnostico: descarga una pagina (se volvera a cargar al dibujarla)
void debugEvict(int tex) {
    if (tex < 0 || tex >= (int)gPages.size()) return;
    Tex& t = gPages[tex];
    if (!t.loaded) return;
    flush(); glDeleteTextures(1, &t.id); gBytes -= std::min(gBytes, t.bytes); t.loaded = false; t.id = 0;
    gfxLog("[gfx] pagina %d descargada a mano (diagnostico)\n", tex);
}

int pageState(int tex) {
    if (tex < 0 || tex >= (int)gPages.size()) return 0;
    const Tex& t = gPages[tex];
    return t.loaded ? 1 : t.failed ? -1 : t.retryAt > gFrame ? -2 : 0;
}

bool texSize(int tex, int& w, int& h) {
    if (tex >= 0 && tex < (int)gPages.size()) { w = gPages[tex].w; h = gPages[tex].h; return true; }
    auto it = gDyn.find(tex);
    if (it != gDyn.end()) { w = it->second.w; h = it->second.h; return true; }
    w = h = 1; return false;
}

int loadDynamic(const std::string& path, int& w, int& h) {
    double t0 = nowMs();
    Tex t;
    if (!loadVdx(path + ".vdx", t, w, h)) {
        int comp; unsigned char* px = stbi_load(path.c_str(), &w, &h, &comp, 4);
        if (!px) return -1;
        t.id = upload(px, w, h); t.w = w; t.h = h; t.bytes = (size_t)w * h * 4; t.loaded = true;
        t.filt = GL_NEAREST; t.wrap = GL_CLAMP_TO_EDGE;
        stbi_image_free(px);
    }
    gPerf.loads++; gPerf.loadMs += nowMs() - t0;
    int handle = gNextDyn--;
    gDyn[handle] = t;
    return handle;
}

// Tira de animacion mas ancha que el maximo de la GPU (anim_kudir 6220 px, fx_life_blade 4235 px; la Vita admite
// 4096): se parte en trozos de frames enteros, cada uno su textura RGBA. handles[k] = textura del frame k, offs[k] = x
// del frame dentro de ella. Devuelve false si no hace falta partirla (o no se puede leer el PNG).

int maxTextureSize() { return gMaxTex; }
int createDynamic(const unsigned char* rgba, int w, int h, bool linear) {
    Tex t; t.id = upload(rgba, w, h); t.w = w; t.h = h; t.bytes = (size_t)w * h * 4; t.loaded = true; t.linear = linear;
    if (!t.id) return -1;
    int handle = gNextDyn--;
    gDyn[handle] = t;
    return handle;
}
bool loadDynamicStrip(const std::string& path, int frames, std::vector<int>& handles, std::vector<int>& offs, int& w, int& h, int& chunkW) {
    int comp;
    if (!stbi_info(path.c_str(), &w, &h, &comp) || w <= gMaxTex || frames < 2) return false;
    int fw = w / frames, per = std::max(1, gMaxTex / std::max(1, fw));
    if (fw > gMaxTex) return false;
    double t0 = nowMs();
    unsigned char* px = stbi_load(path.c_str(), &w, &h, &comp, 4);
    if (!px) return false;
    handles.assign(frames, -1); offs.assign(frames, 0);
    chunkW = per * fw;
    std::vector<unsigned char> sub;
    for (int f0 = 0; f0 < frames; f0 += per) {
        int n = std::min(per, frames - f0), cw = n * fw;
        sub.resize((size_t)cw * h * 4);
        for (int y = 0; y < h; y++) std::memcpy(&sub[(size_t)y * cw * 4], px + ((size_t)y * w + (size_t)f0 * fw) * 4, (size_t)cw * 4);
        Tex t; t.id = upload(sub.data(), cw, h); t.w = cw; t.h = h; t.bytes = (size_t)cw * h * 4; t.loaded = true;
        t.filt = GL_NEAREST; t.wrap = GL_CLAMP_TO_EDGE;
        int handle = gNextDyn--;
        gDyn[handle] = t;
        for (int k = 0; k < n; k++) { handles[f0 + k] = handle; offs[f0 + k] = k * fw; }
    }
    stbi_image_free(px);
    gPerf.loads++; gPerf.loadMs += nowMs() - t0;
    gfxLog("[gfx] tira %s (%dx%d, %d frames) partida en trozos de %d px (maximo GPU %d)\n", path.c_str(), w, h, frames, chunkW, gMaxTex);
    return true;
}

void freeDynamic(int handle) {
    auto it = gDyn.find(handle);
    if (it == gDyn.end()) return;
    flush();
    glDeleteTextures(1, &it->second.id);
    gDyn.erase(it);
}

void stats(int& n, size_t& bytes) { n = 0; for (auto& t : gPages) n += t.loaded; bytes = gBytes; }

void setScreen(int pw, int ph, int lw, int lh) { gPixW = pw; gPixH = ph; gLogW = lw; gLogH = lh; if (!gTarget) { gTW = pw; gTH = ph; gTLW = lw; gTLH = lh; } }

// Modo descarte (dibujo a 30 fps cuando la logica no llega): el frame ejecuta toda la logica y los eventos Draw
// (42 de 166 cambian variables: saltarlos rompia el 1:1), pero no se manda nada a la GPU ni se espera a la pantalla.
// Las texturas se siguen buscando y marcando como usadas, para que el siguiente frame real no tenga que esperarlas.
static bool gDiscard = false;

void setDiscard(bool d) { gDiscard = d; }
bool discarding() { return gDiscard; }

void beginFrame() {
    gFrame++;
    // los datos de texturas subidas hace mas de 4 frames ya estan en la GPU
    while (!gUploadKeep.empty() && gUploadKeep.front().first + 4 < gFrame) gUploadKeep.erase(gUploadKeep.begin());
    pump();
    gInFrame = true;
    if (gTarget) { if (glBindFramebuffer) glBindFramebuffer(GL_FRAMEBUFFER, 0); gTarget = 0; }
    gTgtStack.clear();
    glColorMask(1, 1, 1, 1); gMask[0] = gMask[1] = gMask[2] = gMask[3] = true;
    if (gProg != -1) { gProg = -1; if (glUseProgram) glUseProgram(0); }
    gTW = gPixW; gTH = gPixH; gTLW = gLogW; gTLH = gLogH; gCam.set = false;
    if (gDiscard) return;
    glViewport(0, 0, gPixW, gPixH);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
}

void clear(uint32_t c) {
    flush();
    if (gDiscard) return;
    glClearColor((c & 255) / 255.f, ((c >> 8) & 255) / 255.f, ((c >> 16) & 255) / 255.f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
}

bool cameraRect(double r[4]) {
    const double* a = gCam.a;
    if (!gCam.set || a[8] != 0 || !(a[2] > 0) || !(a[3] > 0)) return false;
    r[0] = a[0]; r[1] = a[1]; r[2] = a[0] + a[2]; r[3] = a[1] + a[3]; return true;
}
void setCamera(double vx, double vy, double vw, double vh, double px, double py, double pw, double ph, double angle) {
    flush();
    gCam.set = true; double aa[9] = {vx, vy, vw, vh, px, py, pw, ph, angle}; std::memcpy(gCam.a, aa, sizeof aa);
    double sx = (double)gTW / gTLW, sy = (double)gTH / gTLH;
    int x0 = (int)std::lround(px * sx), y0 = (int)std::lround(py * sy);
    int x1 = (int)std::lround((px + pw) * sx), y1 = (int)std::lround((py + ph) * sy);
    glViewport(x0, gTH - y1, x1 - x0, y1 - y0);
    glEnable(GL_SCISSOR_TEST);
    glScissor(x0, gTH - y1, x1 - x0, y1 - y0);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    glOrtho(vx, vx + vw, vy + vh, vy, -1, 1);
    {   // la misma matriz para los shaders: ortho(l, r, b, t) con giro opcional alrededor del centro de la vista
        double l = vx, r = vx + vw, b = vy + vh, t = vy;
        double P[16] = {2 / (r - l), 0, 0, 0, 0, 2 / (t - b), 0, 0, 0, 0, -1, 0, -(r + l) / (r - l), -(t + b) / (t - b), 0, 1};
        double M[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        if (angle != 0) { double a = angle * M_PI / 180, c = std::cos(a), sn = std::sin(a), cx = vx + vw / 2, cy = vy + vh / 2;
            M[0] = c; M[1] = sn; M[4] = -sn; M[5] = c; M[12] = cx - c * cx + sn * cy; M[13] = cy - sn * cx - c * cy; }
        for (int cc = 0; cc < 4; cc++) for (int rr = 0; rr < 4; rr++) { double sum = 0; for (int k = 0; k < 4; k++) sum += P[k * 4 + rr] * M[cc * 4 + k]; gMVP[cc * 4 + rr] = (float)sum; }
    }
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    if (angle != 0) {
        glTranslatef((float)(vx + vw / 2), (float)(vy + vh / 2), 0);
        glRotatef((float)angle, 0, 0, 1);
        glTranslatef((float)-(vx + vw / 2), (float)-(vy + vh / 2), 0);
    }
}

static void applyBlend() {
    glBlendFunc(gBlendSrc, gBlendDst);
#ifdef __vita__
    glBlendEquation(gBlendEq == 2 ? GL_MAX : gBlendEq == 3 ? GL_FUNC_REVERSE_SUBTRACT : GL_FUNC_ADD);
#else
    if (pglBlendEquation) pglBlendEquation(gBlendEq == 2 ? GL_MAX : gBlendEq == 3 ? GL_FUNC_REVERSE_SUBTRACT : GL_FUNC_ADD);
#endif
}

// el estado de mezcla solo se toca aqui (setBlend/setBlendExt/copyForSelfDraw, siempre por applyBlend): si no cambia, ni se vacia el
// lote ni se llama a GL (los Draw del juego ponen draw_set_blend_mode(1) y (0) por instancia; en la Vita eran ~26 us por llamada)
// Perezoso (VS_SINESTADOPEREZOSO: como antes): se guarda el estado pedido y solo se aplica (vaciando el lote) cuando de verdad se va a
// dibujar algo con el (syncState, desde bindBatch y quadReplay). Asi "mezcla 0 -> 1" sin dibujos entre medias no corta el lote:
// las particulas que ponen draw_set_blend_mode(1)/(0) y texture_set_interpolation por instancia van en un solo lote.
static int gWantEq = 0, gWantSrc = GL_SRC_ALPHA, gWantDst = GL_ONE_MINUS_SRC_ALPHA; static bool gWantLinear = false, gWantRepeat = false, gStateDirty = false;
static const bool gStateEager = std::getenv("VS_SINESTADOPEREZOSO") != nullptr;
static void syncState() {
    if (!gStateDirty) return;
    gStateDirty = false;
    bool bl = gWantEq != gBlendEq || gWantSrc != gBlendSrc || gWantDst != gBlendDst;
    if (!bl && gWantLinear == gLinear && gWantRepeat == gRepeat) return;
    flush();
    if (bl) { gBlendEq = gWantEq; gBlendSrc = gWantSrc; gBlendDst = gWantDst; applyBlend(); }
    gLinear = gWantLinear; gRepeat = gWantRepeat;
}
static void markState() {
    gStateDirty = gWantEq != gBlendEq || gWantSrc != gBlendSrc || gWantDst != gBlendDst || gWantLinear != gLinear || gWantRepeat != gRepeat;
    if (gStateEager) syncState();
}
bool sinEfecto(float alpha) {
    return alpha < 0.0019f && gProg < 0 && gWantEq == 0 && gWantSrc == GL_SRC_ALPHA && (gWantDst == GL_ONE || gWantDst == GL_ONE_MINUS_SRC_ALPHA);   // 0,0019 < 0,5/255: alfa 0 en el vertice
}
static void setBlendState(int eq, GLenum src, GLenum dst) { gWantEq = eq; gWantSrc = (int)src; gWantDst = (int)dst; markState(); }
void setBlend(int mode) {
    switch (mode) {
        case 1: setBlendState(0, GL_SRC_ALPHA, GL_ONE); break;                  // bm_add
        case 2: setBlendState(0, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_COLOR); break;  // bm_max (GMS1)
        case 3: setBlendState(0, GL_ZERO, GL_ONE_MINUS_SRC_COLOR); break;       // bm_subtract
        default: setBlendState(0, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); break;
    }
}

static GLenum gmBlend(int b) {
    switch (b) {
        case 1: return GL_ZERO; case 2: return GL_ONE; case 3: return GL_SRC_COLOR; case 4: return GL_ONE_MINUS_SRC_COLOR;
        case 5: return GL_SRC_ALPHA; case 6: return GL_ONE_MINUS_SRC_ALPHA; case 7: return GL_DST_ALPHA; case 8: return GL_ONE_MINUS_DST_ALPHA;
        case 9: return GL_DST_COLOR; case 10: return GL_ONE_MINUS_DST_COLOR; case 11: return GL_SRC_ALPHA_SATURATE;
        default: return GL_ONE;
    }
}

void setBlendExt(int s, int d) { setBlendState(0, gmBlend(s), gmBlend(d)); }
void setFilter(bool linear) { gWantLinear = linear; markState(); }
void setRepeat(bool r) { gWantRepeat = r; markState(); }

uint64_t gVertsTotal = 0, gDrawsTotal = 0;   // vertices y lotes enviados (perfilador de dibujo)
void flush();
void finishGpu() { flush(); glFinish(); }
bool gGfxCheck = false;   // diagnostico (save/gfxcheck o VS_GFXCHECK): avisa de vertices, matrices o uniformes no finitos o enormes
static int gGfxAvisos = 0;
static void gfxCheckBatch() {
    if (gGfxAvisos >= 40) return;
    for (int k = 0; k < 16; k++) if (!std::isfinite(gMVP[k])) { gGfxAvisos++; gfxLog("[gfxraro] matriz no finita (frame %d)\n", (int)gFrame); break; }
    for (size_t k = 0; k < gBatch.size(); k++) {
        const Vtx& v = gBatch[k];
        if (!std::isfinite(v.x) || !std::isfinite(v.y) || std::fabs(v.x) > 1e5f || std::fabs(v.y) > 1e5f || !std::isfinite(v.u) || !std::isfinite(v.v) || std::fabs(v.u) > 1e4f || std::fabs(v.v) > 1e4f) {
            gGfxAvisos++; gfxLog("[gfxraro] frame %d tex %d prog %d destino %d vertice %d/%d: %g,%g uv %g,%g\n", (int)gFrame, gBatchTex, gProg, gTarget, (int)k, (int)gBatch.size(), v.x, v.y, v.u, v.v);
            return;
        }
    }
}
static void flushReal(const Vtx* base, size_t n);
void flush() {
    if (gBatch.empty()) return;
    if (gDiscard) { gBatch.clear(); return; }
    gPerf.verts += (long)gBatch.size(); double t0 = nowMs(); flushReal(gBatch.data(), gBatch.size()); gBatch.clear(); gPerf.flushMs += nowMs() - t0;
}
// base: vertices en memoria del cliente, o desplazamientos dentro del VBO enlazado (quadReplay en la Vita)
static void flushReal(const Vtx* base, size_t n) {
    if (gGfxCheck && base == gBatch.data()) gfxCheckBatch();
    int w, h; GLuint id = resolve(gBatchTex, w, h);
    Tex* t = gBatchTex == -1 ? nullptr : find(gBatchTex);
    glBindTexture(GL_TEXTURE_2D, id);
    GLint f = (gLinear || (t && t->linear)) ? GL_LINEAR : GL_NEAREST;
    GLint wrap = gRepeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    if (!t || t->filt != f) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
        if (t) t->filt = f;
    }
    if (!t || t->wrap != wrap) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
        if (t) t->wrap = wrap;
    }
    gPerf.draws++; gVertsTotal += n; gDrawsTotal++;
    if (gUploadDebug && gFrame % 600 == 300) gTexVerts[gBatchTex] += (long)n;
    glVertexPointer(2, GL_FLOAT, sizeof(Vtx), &base[0].x);
    glTexCoordPointer(2, GL_FLOAT, sizeof(Vtx), &base[0].u);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vtx), &base[0].r);
    const Prog* pr = gProg >= 0 && gProg < (int)gProgs.size() && gProgs[gProg].id ? &gProgs[gProg] : nullptr;
    if (pr) {   // shader del juego: atributos in_Position/in_Colour/in_TextureCoord y matriz mundo-vista-proyeccion
        if (pr->mats >= 0) {   // gm_Matrices[0..4]: vista, proyeccion, mundo, mundo-vista, mundo-vista-proyeccion
            static const float I[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
            float all[80]; std::memcpy(all, I, 64); std::memcpy(all + 16, gMVP, 64); std::memcpy(all + 32, I, 64); std::memcpy(all + 48, I, 64); std::memcpy(all + 64, gMVP, 64);
            glUniformMatrix4fv(pr->mats, 5, GL_FALSE, all);
        } else if (pr->wvp >= 0) glUniformMatrix4fv(pr->wvp, 1, GL_FALSE, gMVP);
        if (pr->base >= 0) glUniform1i(pr->base, 0);
        if (pr->alpha >= 0) glUniform1i(pr->alpha, 0);
        if (pr->fogp >= 0) glUniform1i(pr->fogp, 0);
        if (pr->fogv >= 0) glUniform1i(pr->fogv, 0);
        if (pr->light >= 0) glUniform1i(pr->light, 0);
        if (pr->aPos >= 0) { glEnableVertexAttribArray(pr->aPos); glVertexAttribPointer(pr->aPos, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), &base[0].x); }
        // color en float: vitaGL no respeta la normalizacion de GL_UNSIGNED_BYTE (los colores salian saturados)
        static std::vector<float> fc; fc.resize(n * 4);
        for (size_t k = 0; k < n; k++) { const Vtx& v = base[k]; fc[k * 4] = v.r / 255.f; fc[k * 4 + 1] = v.g / 255.f; fc[k * 4 + 2] = v.b / 255.f; fc[k * 4 + 3] = v.a / 255.f; }
        if (pr->aCol >= 0) { glEnableVertexAttribArray(pr->aCol); glVertexAttribPointer(pr->aCol, 4, GL_FLOAT, GL_FALSE, 4 * sizeof(float), fc.data()); }
        if (pr->aTex >= 0) { glEnableVertexAttribArray(pr->aTex); glVertexAttribPointer(pr->aTex, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), &base[0].u); }
    }
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)n);
    if (pr) { if (pr->aCol > 0) glDisableVertexAttribArray(pr->aCol); if (pr->aTex > 0) glDisableVertexAttribArray(pr->aTex); if (pr->aPos > 0) glDisableVertexAttribArray(pr->aPos); }
}

static inline Vtx mk(float x, float y, float u, float v, uint32_t c, float a) {
    a = std::max(0.f, std::min(1.f, a));
    return Vtx{x, y, u, v, (uint8_t)(c & 255), (uint8_t)((c >> 8) & 255), (uint8_t)((c >> 16) & 255), (uint8_t)std::lround(a * 255)};
}

static void bindBatch(int tex, int verts) {
    syncState();
    if (tex != gBatchTex || gBatch.size() + verts > 6 * 4096) { flush(); gBatchTex = tex; }
}

static HudState gHud;
HudState hudGet() { return gHud; }
void hudSet(const HudState& st) { gHud = st; }
void hudLock(bool on) { gHud.lock = on; }
void hudAnchor(float x, float y) {
    if (!gHud.on || gHud.lock) return;
    gHud.ax = x < gHud.l + gHud.w * 0.4f ? gHud.l : x > gHud.l + gHud.w * 0.6f ? gHud.l + gHud.w : gHud.l + gHud.w * 0.5f;
    gHud.ay = y < gHud.t + gHud.h * 0.75f ? gHud.t : gHud.t + gHud.h;   // casi todo el HUD esta arriba: abajo solo el ultimo cuarto
}
// copia escalada de los vertices (n puntos) si el HUD esta encogido; devuelve el puntero a usar
static const float* hudXf(const float* xy, int n, float* out) {
    if (!gHud.on) return xy;
    float mn = xy[0], mx = xy[0], my = xy[1], My = xy[1];
    for (int k = 1; k < n; k++) { mn = std::min(mn, xy[k * 2]); mx = std::max(mx, xy[k * 2]); my = std::min(my, xy[k * 2 + 1]); My = std::max(My, xy[k * 2 + 1]); }
    if (mx - mn > gHud.w * 0.6f && My - my > gHud.h * 0.6f) return xy;   // velo de pantalla completa (ancho Y alto): tal cual
    if (!gHud.lock) hudAnchor((mn + mx) * 0.5f, (my + My) * 0.5f);   // sprites, carteles, rectangulos: ancla segun su centro
    for (int k = 0; k < n; k++) { out[k * 2] = gHud.ax + (xy[k * 2] - gHud.ax) * gHud.s; out[k * 2 + 1] = gHud.ay + (xy[k * 2 + 1] - gHud.ay) * gHud.s; }
    return out;
}

static int copyForSelfDraw(int h);
bool gNoSelfCopy = false;   // diagnostico (save/sincopia): dibujar una superficie sobre si misma sin copia previa
static std::vector<QuadRec>* gQuadRec = nullptr; static unsigned long gRecGen = 0; static bool gRecOnly = false;
void quadRecord(std::vector<QuadRec>* r, bool soloGrabar) { gQuadRec = r; gRecOnly = r && soloGrabar; gRecGen++; }
// Dibujar una superficie sobre si misma en su sitio (cada pixel sobre si mismo), sin tinte, alfa 1, sin shader y con mezcla normal
// (c*a + c*(1-a) = c) o maxima: no cambia nada. El HUD de Momodora (oMain_Draw_77) lo hace cada frame con la superficie de la
// pantalla; en la Vita costaba una copia completa y dos cambios de escena. VS_SINAUTOCOPIANULA: como antes.
static bool selfDrawNoop(const float xy[8], const float uv[8], const uint32_t c[4], float alpha) {
    static const bool off = std::getenv("VS_SINAUTOCOPIANULA") != nullptr;
    if (off || gProg >= 0 || gHud.on || !(alpha >= 1.f)) return false;
    if (!(gWantEq == 2 || (gWantEq == 0 && gWantSrc == GL_SRC_ALPHA && gWantDst == GL_ONE_MINUS_SRC_ALPHA))) return false;
    for (int k = 0; k < 4; k++) if ((c[k] & 0xFFFFFF) != 0xFFFFFF) return false;
    for (int k = 0; k < 8; k++) if (xy[k] != uv[k]) return false;
    const double id[9] = {0, 0, (double)gTW, (double)gTH, 0, 0, (double)gTW, (double)gTH, 0};
    if (!gCam.set || gTW != gTLW || gTH != gTLH) return false;
    for (int k = 0; k < 9; k++) if (gCam.a[k] != id[k]) return false;
    static int nl = 0; if (nl++ < 3) gfxLog("[gfx] dibujo de la superficie %d sobre si misma sin efecto: omitido%c", gTarget, 10);
    return true;
}
void quad(int tex, const float xy0[8], const float uvPix[8], const uint32_t c[4], float alpha) {
    // Momodora: dibujar una superficie sobre si misma. En la GPU por baldosas de la Vita la superficie no se escribe en memoria
    // hasta cerrar la escena: leerla a mitad devolvia el frame anterior y el efecto se acumulaba (overlay saturado).
    if (tex <= -1000 && tex == gTarget && !gNoSelfCopy) {
        if (selfDrawNoop(xy0, uvPix, c, alpha)) return;
        tex = copyForSelfDraw(tex);
    }
    int w, h; bool okRes = resolve(tex, w, h) != 0;
    static const bool dbgPx = std::getenv("VS_DEPURAR_PIXEL") != nullptr; static int nDbg = 0;
    if (dbgPx && gTarget && nDbg < 30) { nDbg++; gfxLog("[pixel] quad tex %d resuelta %d descarta %d destino %d xy %.1f,%.1f uv %.1f,%.1f alfa %.2f c %06x\n", tex, okRes, (int)gDiscard, gTarget, xy0[0], xy0[1], uvPix[0], uvPix[1], alpha, c[0]); }
    if (!okRes) return;
    if (gDiscard) return;
    float hx[8]; const float* xy = hudXf(xy0, 4, hx);
    if (!gRecOnly) bindBatch(tex, 6);
    float iw = 1.f / w, ih = 1.f / h;
    Tex* st = tex <= -1000 ? find(tex) : nullptr; bool flip = st && st->fbo;
    // alfa a byte una sola vez (como mk: lround de a*255 con a en [0,1]; x + 0.5 en double es exacto para x >= 0)
    float a = std::max(0.f, std::min(1.f, alpha)); uint8_t ab = (uint8_t)(long)((double)(a * 255) + 0.5);
    Vtx v[4];
    for (int k = 0; k < 4; k++) {
        uint32_t ck = c[k]; float vv = uvPix[k * 2 + 1] * ih;
        v[k] = Vtx{xy[k * 2], xy[k * 2 + 1], uvPix[k * 2] * iw, flip ? 1.f - vv : vv, (uint8_t)(ck & 255), (uint8_t)((ck >> 8) & 255), (uint8_t)((ck >> 16) & 255), ab};
    }
    if (gRecOnly) { QuadRec& q = gQuadRec->emplace_back(); q.tex = tex; std::memcpy(q.v, v, sizeof q.v); return; }
    size_t n0 = gBatch.size(); gBatch.resize(n0 + 6); Vtx* o = &gBatch[n0];
    o[0] = v[0]; o[1] = v[1]; o[2] = v[2]; o[3] = v[0]; o[4] = v[2]; o[5] = v[3];
    if (gQuadRec) { QuadRec q; q.tex = tex; std::memcpy(q.v, v, sizeof q.v); gQuadRec->push_back(q); }
}
static_assert(sizeof(Vtx) * 4 == sizeof(QuadRec::v), "QuadRec");
Vert* quadsAbrir(int tex, int n, float& iw, float& ih) {
    static_assert(sizeof(Vtx) == sizeof(Vert), "Vert");
    int w, h; if (gQuadRec || tex <= -1000 || gHud.on || gDiscard || !resolve(tex, w, h)) return nullptr;
    iw = 1.f / w; ih = 1.f / h;
    bindBatch(tex, n * 6); size_t n0 = gBatch.size(); gBatch.resize(n0 + n * 6); return (Vert*)&gBatch[n0];
}
void quadsCerrar(int sobran) { gBatch.resize(gBatch.size() - sobran * 6); }
bool quadsRecord(int tex, const float* xy, int n, const float uvPix[8], uint32_t c, float alpha) {
    if (!gRecOnly || !gQuadRec || tex <= -1000 || gHud.on) return false;
    int w, h; if (!resolve(tex, w, h)) return true;   // como quad(): nada
    if (gDiscard) return true;
    float iw = 1.f / w, ih = 1.f / h;
    // como mk(): alfa a byte una vez (lround de a*255 con a en [0,1]; x + 0.5 en double es exacto para x >= 0)
    float a = std::max(0.f, std::min(1.f, alpha)); uint8_t ab = (uint8_t)(long)((double)(a * 255) + 0.5);
    uint8_t cr = (uint8_t)(c & 255), cg = (uint8_t)((c >> 8) & 255), cb = (uint8_t)((c >> 16) & 255);
    Vtx t[4];
    for (int k = 0; k < 4; k++) t[k] = Vtx{0, 0, uvPix[k * 2] * iw, uvPix[k * 2 + 1] * ih, cr, cg, cb, ab};
    size_t n0 = gQuadRec->size(); gQuadRec->resize(n0 + n);   // los n de golpe
    for (int q = 0; q < n; q++) {
        QuadRec& r = (*gQuadRec)[n0 + q]; r.tex = tex; Vtx* v = (Vtx*)r.v;
        for (int k = 0; k < 4; k++) { v[k] = t[k]; v[k].x = xy[q * 8 + k * 2]; v[k].y = xy[q * 8 + k * 2 + 1]; }
    }
    return true;
}
bool quadReplayable(const std::vector<QuadRec>& r) { for (const auto& q : r) if (q.tex <= -1000) return false; return true; }
// Repeticion de lo grabado (las barreras): si todo es una textura y no hay shader del juego, se expande una vez por grabacion
// y se dibuja de una vez; en la Vita desde un VBO subido una vez (sin copiar los vertices en cada repeticion). VS_SINVBOFOG: lote normal.
void quadReplay(const std::vector<QuadRec>& r) {
    if (gDiscard || r.empty()) return;
    static const bool sinVbo = std::getenv("VS_SINVBOFOG") != nullptr;
    bool una = !sinVbo && gProg < 0 && r.size() * 6 <= 6 * 65536;
    for (size_t k = 1; una && k < r.size(); k++) una = r[k].tex == r[0].tex;
    if (una) {
        static std::vector<Vtx> ex; static unsigned long exGen = ~0ul; static const QuadRec* exPtr = nullptr; static size_t exN = 0;
        bool nuevo = exGen != gRecGen || exPtr != r.data() || exN != r.size();
        if (nuevo) {
            ex.resize(r.size() * 6);
            for (size_t k = 0; k < r.size(); k++) { const Vtx* v = (const Vtx*)r[k].v; Vtx* o = &ex[k * 6];
                o[0] = v[0]; o[1] = v[1]; o[2] = v[2]; o[3] = v[0]; o[4] = v[2]; o[5] = v[3]; }
            exGen = gRecGen; exPtr = r.data(); exN = r.size();
        }
        syncState(); flush(); gBatchTex = r[0].tex;
        double t0 = nowMs(); gPerf.verts += (long)ex.size();
#ifdef __vita__
        static GLuint vbo = 0; if (!vbo) glGenBuffers(1, &vbo);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        if (nuevo) glBufferData(GL_ARRAY_BUFFER, (GLsizei)(ex.size() * sizeof(Vtx)), ex.data(), GL_DYNAMIC_DRAW);
        flushReal((const Vtx*)nullptr, ex.size());
        glBindBuffer(GL_ARRAY_BUFFER, 0);
#else
        // en PC dibujar desde ex directamente salia mal con el driver (barreras ausentes, cuadros sueltos): por el lote
        gBatch.insert(gBatch.end(), ex.begin(), ex.end()); flushReal(gBatch.data(), gBatch.size()); gBatch.clear();
#endif
        gPerf.flushMs += nowMs() - t0;
        return;
    }
    for (const auto& q : r) {
        bindBatch(q.tex, 6);
        const Vtx* v = (const Vtx*)q.v;
        gBatch.push_back(v[0]); gBatch.push_back(v[1]); gBatch.push_back(v[2]);
        gBatch.push_back(v[0]); gBatch.push_back(v[2]); gBatch.push_back(v[3]);
    }
}

void tris(int tex, int n, const float* xy0, const float* uv, const uint32_t* c, const float* a) {
    int w, h; if (!resolve(tex, w, h)) return;
    if (gDiscard) return;
    static std::vector<float> hx; if (gHud.on) hx.resize(n * 2);
    const float* xy = gHud.on ? hudXf(xy0, n, hx.data()) : xy0;
    bindBatch(tex, n);
    float iw = 1.f / w, ih = 1.f / h;
    for (int k = 0; k < n; k++) gBatch.push_back(mk(xy[k * 2], xy[k * 2 + 1], uv ? uv[k * 2] * iw : 0, uv ? uv[k * 2 + 1] * ih : 0, c[k], a[k]));
}

void line(float x1, float y1, float x2, float y2, uint32_t c1, uint32_t c2, float alpha, float width) {
    float dx = x2 - x1, dy = y2 - y1, len = std::sqrt(dx * dx + dy * dy);
    if (len <= 0) return;
    float nx = -dy / len * width * 0.5f, ny = dx / len * width * 0.5f;
    float xy[8] = {x1 + nx, y1 + ny, x2 + nx, y2 + ny, x2 - nx, y2 - ny, x1 - nx, y1 - ny};
    float uv[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    uint32_t c[4] = {c1, c2, c2, c1};
    quad(-1, xy, uv, c, alpha);
}

// ---------------------------------------------------------------- Momodora: superficies (render a textura)
// vitaGL (Vita) se cuelga tras crear unos 47 framebuffers en toda la sesion, aunque se borren (medido con save/surfstress:
// creando y borrando superficies 320x240 se para en el 48; en el recorrido, en rmChurch07 al crear la superficie 66).
// Por eso los framebuffers NUNCA se borran: una superficie liberada se guarda entera (hasta 8, para reutilizarla tal cual si
// se pide otra del mismo tamano) y, si no, su framebuffer se queda sin textura para engancharle la de la proxima superficie.
struct FreeSurf { int w, h, div; GLuint id, fbo; };
int gSurfDiv = 1;   // para la proxima superficie: se guarda mas pequena y se ve con filtro lineal
static int ladoReal(int n, int dv) { return dv > 1 ? ((n + dv - 1) / dv + 31) & ~31 : n; }   // reducida: lados multiplos de 32, como las baldosas de la GPU de la Vita
static std::vector<FreeSurf> gFreeSurf;   // superficies liberadas completas (textura + framebuffer)
static std::vector<GLuint> gBareFbo;      // framebuffers sin textura
static const size_t kFreeSurfMax = 8;
int gFbosCreated = 0;   // framebuffers creados de verdad (diagnostico)
bool gNoSurfPool = false;   // diagnostico (save/surfstress): crear y borrar de verdad, como antes
static void clearBound() {   // limpia a 0 el framebuffer enlazado, sin tijera ni mascara de color
    GLint sc = glIsEnabled(GL_SCISSOR_TEST); glDisable(GL_SCISSOR_TEST);
    glColorMask(1, 1, 1, 1);
    glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT);
    glColorMask(gMask[0], gMask[1], gMask[2], gMask[3]);
    if (sc) glEnable(GL_SCISSOR_TEST);
}
static void rebindCurrent() { Tex* cur = gTarget ? find(gTarget) : nullptr; glBindFramebuffer(GL_FRAMEBUFFER, cur ? cur->fbo : 0); }
int surfaceCreate(int w, int h) {
    if (!glGenFramebuffers || w <= 0 || h <= 0) return -1;
    flush();
    const int dv = std::max(1, gSurfDiv), rw = ladoReal(w, dv), rh = ladoReal(h, dv);
    Tex t; t.w = w; t.h = h; t.div = dv; t.linear = dv > 1; t.loaded = true; t.bytes = (size_t)rw * rh * 4; t.filt = GL_NEAREST; t.wrap = GL_CLAMP_TO_EDGE;
    if (!gNoSurfPool) for (size_t k = 0; k < gFreeSurf.size(); k++) if (gFreeSurf[k].w == w && gFreeSurf[k].h == h && gFreeSurf[k].div == dv) {
        t.id = gFreeSurf[k].id; t.fbo = gFreeSurf[k].fbo; gFreeSurf.erase(gFreeSurf.begin() + k);
        glBindTexture(GL_TEXTURE_2D, t.id); texParams(t.id);
        glBindFramebuffer(GL_FRAMEBUFFER, t.fbo); clearBound(); rebindCurrent();   // como una nueva: vacia
        int handle = gNextDyn--; gDyn[handle] = t; return handle;
    }
    glGenTextures(1, &t.id); glBindTexture(GL_TEXTURE_2D, t.id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, rw, rh, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    texParams(t.id);
    if (!gNoSurfPool && gBareFbo.empty() && !gFreeSurf.empty()) {   // sin framebuffers libres: el de la superficie guardada mas antigua
        glDeleteTextures(1, &gFreeSurf.front().id); gBareFbo.push_back(gFreeSurf.front().fbo); gFreeSurf.erase(gFreeSurf.begin());
    }
    if (!gNoSurfPool && !gBareFbo.empty()) { t.fbo = gBareFbo.back(); gBareFbo.pop_back(); }
    else { glGenFramebuffers(1, &t.fbo); gFbosCreated++; }
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.id, 0);
    GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (dv > 1) gfxLog("[gfx] capa de luces %dx%d guardada a %dx%d%c", w, h, rw, rh, 10);
    clearBound();
    rebindCurrent();
    if (st != GL_FRAMEBUFFER_COMPLETE) {
        gfxLog("[gfx] superficie %dx%d incompleta (%x)\n", w, h, st); glDeleteTextures(1, &t.id);
        if (gNoSurfPool) glDeleteFramebuffers(1, &t.fbo); else gBareFbo.push_back(t.fbo);
        return -1;
    }
    int handle = gNextDyn--; gDyn[handle] = t; return handle;
}
bool surfaceExists(int h) { auto it = gDyn.find(h); return it != gDyn.end() && it->second.fbo; }
bool surfaceSize(int h, int& w, int& hh) { auto it = gDyn.find(h); if (it == gDyn.end() || !it->second.fbo) return false; w = it->second.w; hh = it->second.h; return true; }
void surfaceFree(int h) {
    auto it = gDyn.find(h); if (it == gDyn.end() || !it->second.fbo) return;
    flush();
    if (gNoSurfPool) { glDeleteFramebuffers(1, &it->second.fbo); glDeleteTextures(1, &it->second.id); gDyn.erase(it); return; }
    gFreeSurf.push_back({it->second.w, it->second.h, it->second.div, it->second.id, it->second.fbo});
    if (gFreeSurf.size() > kFreeSurfMax) {   // la mas antigua suelta su textura (memoria) y guarda solo el framebuffer
        glDeleteTextures(1, &gFreeSurf.front().id); gBareFbo.push_back(gFreeSurf.front().fbo); gFreeSurf.erase(gFreeSurf.begin());
    }
    gDyn.erase(it);
}
bool surfaceSetTarget(int h) {
    auto it = gDyn.find(h); if (it == gDyn.end() || !it->second.fbo) return false;
    flush();
    GLint sc = glIsEnabled(GL_SCISSOR_TEST);
    gTgtStack.push_back({gTarget, gTW, gTH, gTLW, gTLH, gCam, sc});
    gTarget = h; gTLW = it->second.w; gTLH = it->second.h; { const int dv = it->second.div; gTW = ladoReal(gTLW, dv); gTH = ladoReal(gTLH, dv); }
    glBindFramebuffer(GL_FRAMEBUFFER, it->second.fbo);
    setCamera(0, 0, gTLW, gTLH, 0, 0, gTLW, gTLH, 0);   // GMS: proyeccion al tamano de la superficie, sin vistas
    return true;
}
void surfaceResetTarget() {
    if (gTgtStack.empty()) return;
    flush();
    TgtSave s = gTgtStack.back(); gTgtStack.pop_back();
    gTarget = s.target; gTW = s.tw; gTH = s.th; gTLW = s.tlw; gTLH = s.tlh;
    Tex* cur = gTarget ? find(gTarget) : nullptr;
    glBindFramebuffer(GL_FRAMEBUFFER, cur ? cur->fbo : 0);
    if (s.cam.set) setCamera(s.cam.a[0], s.cam.a[1], s.cam.a[2], s.cam.a[3], s.cam.a[4], s.cam.a[5], s.cam.a[6], s.cam.a[7], s.cam.a[8]);
    else { gCam.set = false; glViewport(0, 0, gTW, gTH);
           glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, gTLW, gTLH, 0, -1, 1); glMatrixMode(GL_MODELVIEW); glLoadIdentity(); }
    if (!s.scissor) glDisable(GL_SCISSOR_TEST);
}
int surfaceTarget() { return gTarget; }
static int gTmpSurf = 0, gTmpW = 0, gTmpH = 0;
static void colorMaskAll() { glColorMask(1, 1, 1, 1); }
static int copyForSelfDraw(int h) {
    Tex* src = find(h); if (!src) return h;
    int w = src->w, hh = src->h;
    if (!gTmpSurf || gTmpW != w || gTmpH != hh) { { static int nr = 0; if (nr++ < 50) gfxLog("[gfx] copia propia: superficie temporal %dx%d (antes %dx%d)%c", w, hh, gTmpW, gTmpH, 10); } if (gTmpSurf) surfaceFree(gTmpSurf); gTmpSurf = surfaceCreate(w, hh); gTmpW = w; gTmpH = hh; if (gTmpSurf == -1) { gTmpSurf = 0; return h; } }
    syncState();   // estado perezoso: el pedido ya aplicado, y la copia lo fija tambien como pedido (quad() sincroniza)
    int prog = gProg; GLenum bs = gBlendSrc, bd = gBlendDst; int be = gBlendEq; bool m[4] = {gMask[0], gMask[1], gMask[2], gMask[3]};
    shaderSet(-1);
    surfaceSetTarget(gTmpSurf);   // cambiar de destino cierra la escena de la superficie de origen
    colorMaskAll(); gBlendEq = gWantEq = 0; gBlendSrc = gWantSrc = GL_ONE; gBlendDst = gWantDst = GL_ZERO; applyBlend(); gStateDirty = false;
    float xy[8] = {0, 0, (float)w, 0, (float)w, (float)hh, 0, (float)hh}, uv[8] = {0, 0, (float)w, 0, (float)w, (float)hh, 0, (float)hh};
    uint32_t c[4] = {0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF};
    quad(h, xy, uv, c, 1); flush();
    surfaceResetTarget();
    gBlendEq = gWantEq = be; gBlendSrc = gWantSrc = bs; gBlendDst = gWantDst = bd; applyBlend(); gStateDirty = false;
    glColorMask(m[0], m[1], m[2], m[3]);
    shaderSet(prog);
    return gTmpSurf;
}
// ---------------------------------------------------------------- Momodora: shaders
// Cache de shaders compilados (Vita): compilar GLSL en vitaGL cuesta ~0,5 s por shader (los 9 de Momodora daban un paron de
// ~5 s al entrar en la primera sala). La primera vez se guarda el GXP (vglGetShaderBinary) junto a los fuentes, con el hash del
// codigo en el nombre; despues se carga con glShaderBinary. Si el codigo cambia, el hash cambia y se vuelve a compilar.
std::string gShaderCacheDir;
static GLuint compileOne(GLenum type, const std::string& src, std::string& log) {
#ifdef __vita__
    std::string cpath;
    if (!gShaderCacheDir.empty()) {
        uint64_t h = 1469598103934665603ull ^ (uint64_t)type; for (unsigned char ch : src) h = (h ^ ch) * 1099511628211ull;
        char nb[64]; std::snprintf(nb, sizeof nb, "/cache_%016llx.gxp", (unsigned long long)h); cpath = gShaderCacheDir + nb;
        if (FILE* f = std::fopen(cpath.c_str(), "rb")) {
            std::vector<char> bin; char buf[4096]; size_t n; while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) bin.insert(bin.end(), buf, buf + n);
            std::fclose(f);
            if (!bin.empty()) { GLuint s = glCreateShader(type); glShaderBinary(1, &s, 0, bin.data(), (GLsizei)bin.size()); return s; }
        }
    }
#endif
    GLuint s = glCreateShader(type); const char* p = src.c_str(); glShaderSource(s, 1, &p, nullptr); glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char b[2048]; GLsizei n = 0; glGetShaderInfoLog(s, sizeof b, &n, b); log += std::string(b, n); return 0; }
#ifdef __vita__
    if (!cpath.empty()) {
        static std::vector<char> bin(512 * 1024); GLsizei len = 0;
        vglGetShaderBinary(s, (GLsizei)bin.size(), &len, bin.data());
        if (len > 0) if (FILE* f = std::fopen(cpath.c_str(), "wb")) { std::fwrite(bin.data(), 1, (size_t)len, f); std::fclose(f); }
    }
#endif
    return s;
}
int shaderCreate(const std::string& vs, const std::string& fs, std::string& log) {
    if (!glCreateShader) { log = "sin GL 2.0"; return -1; }
    GLuint v = compileOne(GL_VERTEX_SHADER, vs, log), f = compileOne(GL_FRAGMENT_SHADER, fs, log);
    if (!v || !f) return -1;
    GLuint p = glCreateProgram(); glAttachShader(p, v); glAttachShader(p, f);
    glBindAttribLocation(p, 0, "in_Position"); glBindAttribLocation(p, 1, "in_Colour"); glBindAttribLocation(p, 2, "in_TextureCoord");
    glLinkProgram(p);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { char b[2048]; GLsizei n = 0; glGetProgramInfoLog(p, sizeof b, &n, b); log += std::string(b, n); return -1; }
    Prog pr; pr.id = p;
    pr.aPos = glGetAttribLocation(p, "in_Position"); pr.aCol = glGetAttribLocation(p, "in_Colour"); pr.aTex = glGetAttribLocation(p, "in_TextureCoord");
    pr.mats = glGetUniformLocation(p, "gm_Matrices"); if (pr.mats < 0) pr.mats = glGetUniformLocation(p, "gm_Matrices[0]");
    pr.wvp = glGetUniformLocation(p, "gm_Matrices[4]"); pr.base = glGetUniformLocation(p, "gm_BaseTexture");
    gfxLog("[gfx] shader %d: atributos %d %d %d, gm_Matrices %d, [4] %d, gm_BaseTexture %d\n", (int)gProgs.size(), pr.aPos, pr.aCol, pr.aTex, pr.mats, pr.wvp, pr.base);
    pr.alpha = glGetUniformLocation(p, "gm_AlphaTestEnabled"); pr.fogp = glGetUniformLocation(p, "gm_PS_FogEnabled");
    pr.fogv = glGetUniformLocation(p, "gm_VS_FogEnabled"); pr.light = glGetUniformLocation(p, "gm_LightingEnabled");
    gProgs.push_back(pr); return (int)gProgs.size() - 1;
}
void shaderSet(int idx) {
    if (idx == gProg) return;
    flush(); gProg = idx;
    glUseProgram(idx >= 0 && idx < (int)gProgs.size() ? gProgs[idx].id : 0);
}
int shaderCurrent() { return gProg; }
int shaderUniform(int idx, const std::string& name) {
    if (idx < 0 || idx >= (int)gProgs.size() || !gProgs[idx].id) return -1;
    // cache por programa: la ubicacion no cambia mientras exista el programa (pal_swap_set la pide ~40 veces por instancia y frame)
    static std::vector<std::unordered_map<std::string, int>> cache;
    if (cache.size() < gProgs.size()) cache.resize(gProgs.size());
    auto& c = cache[idx]; auto it = c.find(name);
    if (it != c.end()) return it->second;
    int loc = glGetUniformLocation(gProgs[idx].id, name.c_str());
    c.emplace(name, loc); return loc;
}
void shaderUniformF(int loc, const float* v, int n) {
    if (loc < 0 || gProg < 0) return;
    // el valor de un uniforme es estado del programa: si ya tiene ese valor, ni se vacia el lote ni se llama a GL (pal_swap_set
    // fija ~40 uniformes por instancia y frame, casi siempre los mismos: sin esto cada uno cortaba el lote de sprites)
    {
        struct U { float v[4]; int n; };
        static std::vector<std::unordered_map<int, U>> last;
        if ((int)last.size() <= gProg) last.resize(gProg + 1);
        U& u = last[gProg][loc]; int m = std::max(0, std::min(4, n));
        if (u.n == m + 1 && !std::memcmp(u.v, v, sizeof(float) * m)) return;
        u.n = m + 1; std::memcpy(u.v, v, sizeof(float) * m);
    }
    flush();
    if (gGfxCheck && gGfxAvisos < 40) for (int k = 0; k < n; k++) if (!std::isfinite(v[k]) || std::fabs(v[k]) > 1e6f) { gGfxAvisos++; gfxLog("[gfxraro] uniforme %d prog %d = %g (frame %d)\n", loc, gProg, v[k], (int)gFrame); break; }
    if (n == 1) glUniform1fv(loc, 1, v); else if (n == 2) glUniform2fv(loc, 1, v); else if (n == 3) glUniform3fv(loc, 1, v); else glUniform4fv(loc, 1, v);
}
void colorMask(bool r, bool g, bool b, bool a) { flush(); glColorMask(r, g, b, a); gMask[0] = r; gMask[1] = g; gMask[2] = b; gMask[3] = a; }
void clearAlpha(uint32_t c, float a) {
    flush();
    if (gDiscard) return;
    glClearColor((c & 255) / 255.f, ((c >> 8) & 255) / 255.f, ((c >> 16) & 255) / 255.f, a);
    glClear(GL_COLOR_BUFFER_BIT);
}
uint32_t surfaceGetPixel(int h, int x, int y) {
    auto it = gDyn.find(h); if (it == gDyn.end() || !it->second.fbo) return 0;
    if (x < 0 || y < 0 || x >= it->second.w || y >= it->second.h) return 0;
    flush();
    unsigned char px[4] = {0, 0, 0, 0};
    glBindFramebuffer(GL_FRAMEBUFFER, it->second.fbo);
    glReadPixels(x, it->second.h - 1 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    Tex* cur = gTarget ? find(gTarget) : nullptr;
    glBindFramebuffer(GL_FRAMEBUFFER, cur ? cur->fbo : 0);
    { static const bool dbgPx = std::getenv("VS_DEPURAR_PIXEL") != nullptr; static int nDbg = 0; if (dbgPx && nDbg < 12) { nDbg++; gfxLog("[pixel] leer %d,%d de %d -> %02x %02x %02x %02x\n", x, y, h, px[0], px[1], px[2], px[3]); } }
    return (uint32_t)px[0] | ((uint32_t)px[1] << 8) | ((uint32_t)px[2] << 16);
}

void endFrame() {
    flush();
    if (!gTexVerts.empty()) {
        std::string l; for (auto& k : gTexVerts) { Tex* t = k.first >= 0 ? find(k.first) : nullptr; char b[48]; std::snprintf(b, sizeof b, " %d:%ld(id%u)", k.first, k.second, t ? t->id : 0u); l += b; if (l.size() > 420) break; }
        gfxLog("[texframe] %llu:%s\n", (unsigned long long)gFrame, l.c_str()); gTexVerts.clear();
    }
    gInFrame = false;
    gSyncDraw = false;
    glDisable(GL_SCISSOR_TEST);
}

} // namespace gfx

// Relleno: vita-elf-create.exe (vitasdk) se cae con 0xC0000374 con ciertas distribuciones de direcciones del binario
// (no depende del codigo). Si vuelve a fallar al convertir a vsvita.velf, cambia el tamano de este array.
#ifdef VS_HAVE_AOT
extern "C" __attribute__((used)) const char vs_pad_probe[16384] = {1};
#else   // la version sin AOT tiene otra disposicion: este tamano evita la caida de vita-elf-create (20-11; 24-11: 24576, luego 28672; 02-12: 32768)
extern "C" __attribute__((used)) const char vs_pad_probe[32768] = {1};
#endif
