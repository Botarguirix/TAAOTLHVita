// Extractor de CAB (Microsoft Cabinet) con compresion LZX, escrito a partir de la especificacion publica del formato
// (MS-CAB y MS-PATCH/LZXD). Solo lo necesario para el .exe de Steam de Aquatic: una carpeta, sin CAB encadenados.
#include "cab.h"
#include <cstdio>
#include <algorithm>
#include <cstring>
#include <vector>

namespace vs {
namespace {

struct Bloque { uint64_t pos; uint32_t comp, descomp; };

// entrada: los datos de todos los CFDATA seguidos, leidos bloque a bloque
struct Entrada {
    FILE* f = nullptr; const std::vector<Bloque>* bl = nullptr; size_t sig = 0;
    std::vector<uint8_t> buf; size_t p = 0; bool fin = false;
    int byte() {
        while (p >= buf.size()) {
            if (sig >= bl->size()) { fin = true; return 0; }
            const Bloque& b = (*bl)[sig++];
            buf.resize(b.comp); p = 0;
            if (std::fseek(f, (long)b.pos, SEEK_SET) != 0 || std::fread(buf.data(), 1, b.comp, f) != b.comp) { fin = true; buf.clear(); return 0; }
        }
        return buf[p++];
    }
};

// bits en palabras de 16 bits little-endian, del bit mas alto al mas bajo
struct Bits {
    Entrada* in; uint32_t b = 0; int n = 0;
    void need(int k) { while (n < k) { uint32_t lo = (uint32_t)in->byte(), hi = (uint32_t)in->byte(); b |= ((hi << 8) | lo) << (16 - n); n += 16; } }
    uint32_t peek(int k) { need(k); return b >> (32 - k); }
    void drop(int k) { b <<= k; n -= k; }
    uint32_t get(int k) { if (k == 0) return 0; uint32_t v = peek(k); drop(k); return v; }
    void reset() { b = 0; n = 0; }
};

// arbol de Huffman canonico: tabla rapida de 10 bits y, para codigos mas largos, busqueda por longitudes
struct Arbol {
    static const int TB = 10;
    int nsim = 0;
    std::vector<uint8_t> len;
    std::vector<uint16_t> tabla, orden;   // tabla: (simbolo << 5) | longitud; 0 = no hay codigo corto
    uint16_t cuenta[17] = {0};
    bool vacio = true;
    void init(int n) { nsim = n; len.assign(n, 0); tabla.assign(1 << TB, 0); }
    bool construir() {
        std::memset(cuenta, 0, sizeof cuenta);
        for (int i = 0; i < nsim; i++) cuenta[len[i]]++;
        cuenta[0] = 0;
        vacio = true; for (int l = 1; l <= 16; l++) if (cuenta[l]) vacio = false;
        std::fill(tabla.begin(), tabla.end(), 0);
        if (vacio) return true;
        int sobra = 1;
        for (int l = 1; l <= 16; l++) { sobra <<= 1; sobra -= cuenta[l]; if (sobra < 0) return false; }   // sobresuscrito
        orden.clear();
        for (int l = 1; l <= 16; l++) for (int s = 0; s < nsim; s++) if (len[s] == l) orden.push_back((uint16_t)s);
        uint32_t codigo = 0; size_t k = 0;
        for (int l = 1; l <= 16; l++) {
            for (int c = 0; c < cuenta[l]; c++, k++, codigo++) {
                if (l <= TB) {
                    uint32_t a = codigo << (TB - l), z = (codigo + 1) << (TB - l);
                    for (uint32_t t = a; t < z; t++) tabla[t] = (uint16_t)((orden[k] << 5) | l);
                }
            }
            codigo <<= 1;
        }
        return true;
    }
    int leer(Bits& bt) const {
        if (vacio) return -1;
        uint32_t v = bt.peek(16);
        uint16_t e = tabla[v >> (16 - TB)];
        if (e) { bt.drop(e & 31); return e >> 5; }
        uint32_t codigo = 0, primero = 0, indice = 0;
        for (int l = 1; l <= 16; l++) {
            codigo |= (v >> (16 - l)) & 1;
            uint32_t c = cuenta[l];
            if (codigo - primero < c) { bt.drop(l); return orden[indice + codigo - primero]; }
            indice += c; primero = (primero + c) << 1; codigo <<= 1;
        }
        return -1;
    }
};

const int kMinMatch = 2, kNumChars = 256, kLenTree = 249;

struct Lzx {
    int ventanaBits = 21; uint32_t ventana = 0, mascara = 0; std::vector<uint8_t> win;
    int nslots = 0; uint32_t base[52]; uint8_t extra[52];
    Arbol principal, longitudes, alineado, pre;
    uint32_t R0 = 1, R1 = 1, R2 = 1;
    bool cabecera = false; int32_t e8tam = 0; bool e8 = false;
    int tipo = 0; uint32_t resto = 0, largo = 0;

    bool init(int wb) {
        if (wb < 15 || wb > 21) return false;
        ventanaBits = wb; ventana = 1u << wb; mascara = ventana - 1; win.assign(ventana, 0);
        static const int slots[] = {30, 32, 34, 36, 38, 42, 50};
        nslots = slots[wb - 15];
        for (int i = 0, j = 0; i < 51; i += 2) { extra[i] = extra[i + 1] = (uint8_t)j; if (i != 0 && j < 17) j++; }
        for (int i = 0, j = 0; i < 51; i++) { base[i] = (uint32_t)j; j += 1 << extra[i]; }
        principal.init(kNumChars + nslots * 8); longitudes.init(kLenTree); alineado.init(8); pre.init(20);
        return true;
    }
    bool leerLongitudes(Bits& bt, Arbol& a, int desde, int hasta) {
        for (int i = 0; i < 20; i++) pre.len[i] = (uint8_t)bt.get(4);
        if (!pre.construir()) return false;
        for (int x = desde; x < hasta;) {
            int z = pre.leer(bt); if (z < 0) return false;
            if (z == 17) { int y = (int)bt.get(4) + 4; while (y-- && x < hasta) a.len[x++] = 0; }
            else if (z == 18) { int y = (int)bt.get(5) + 20; while (y-- && x < hasta) a.len[x++] = 0; }
            else if (z == 19) {
                int y = (int)bt.get(1) + 4; z = pre.leer(bt); if (z < 0) return false;
                int v = a.len[x] - z; if (v < 0) v += 17;
                while (y-- && x < hasta) a.len[x++] = (uint8_t)v;
            } else { int v = a.len[x] - z; if (v < 0) v += 17; a.len[x++] = (uint8_t)v; }
        }
        return true;
    }
};

struct Archivo { std::string nombre; uint64_t inicio, tam; FILE* f = nullptr; };

uint32_t le32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
uint16_t le16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }

} // namespace

bool extractCab(const std::string& exe, const std::string& outDir, const std::function<bool(const std::string&)>& want,
                const std::function<void(const char*, float)>& progress, std::string& err) {
    FILE* f = std::fopen(exe.c_str(), "rb");
    if (!f) { err = "no se puede abrir " + exe; return false; }
    struct Cierra { FILE* f; std::vector<Archivo>* a = nullptr; ~Cierra() { std::fclose(f); if (a) for (auto& x : *a) if (x.f) std::fclose(x.f); } } cierra{f};

    // el CAB va dentro del .exe: buscar la firma MSCF con una cabecera valida en los primeros 16 MB
    std::vector<uint8_t> h(1 << 20); uint64_t cab = UINT64_MAX;
    for (uint64_t pos = 0; pos < (16u << 20) && cab == UINT64_MAX; pos += h.size() - 64) {
        if (std::fseek(f, (long)pos, SEEK_SET) != 0) break;
        size_t n = std::fread(h.data(), 1, h.size(), f); if (n < 64) break;
        for (size_t i = 0; i + 36 <= n; i++)
            if (h[i] == 'M' && h[i + 1] == 'S' && h[i + 2] == 'C' && h[i + 3] == 'F' && h[i + 24] == 3 && h[i + 25] == 1) { cab = pos + i; break; }
        if (n < h.size()) break;
    }
    if (cab == UINT64_MAX) { err = "el archivo no lleva un CAB dentro (no es el .exe de Steam esperado)"; return false; }

    uint8_t c[64];
    auto leerEn = [&](uint64_t pos, void* d, size_t n) { return std::fseek(f, (long)pos, SEEK_SET) == 0 && std::fread(d, 1, n, f) == n; };
    if (!leerEn(cab, c, 36)) { err = "CAB ilegible"; return false; }
    uint32_t coffFiles = le32(c + 16); uint16_t nfold = le16(c + 26), nfiles = le16(c + 28), flags = le16(c + 30);
    if (flags & 3) { err = "CAB repartido en varios archivos: no admitido"; return false; }
    uint64_t p = cab + 36; uint16_t resCab = 0; uint8_t resFold = 0, resData = 0;
    if (flags & 4) { uint8_t r[4]; if (!leerEn(p, r, 4)) { err = "CAB ilegible"; return false; } resCab = le16(r); resFold = r[2]; resData = r[3]; p += 4 + resCab; }
    if (nfold != 1) { err = "CAB con varias carpetas: no admitido"; return false; }
    uint8_t fo[8]; if (!leerEn(p, fo, 8)) { err = "CAB ilegible"; return false; }
    uint32_t coffData = le32(fo); uint16_t ndata = le16(fo + 4), tipo = le16(fo + 6);
    if ((tipo & 15) != 3) { err = "el CAB no usa LZX"; return false; }

    // archivos
    std::vector<Archivo> archivos; cierra.a = &archivos;
    p = cab + coffFiles;
    for (int i = 0; i < nfiles; i++) {
        uint8_t e[16]; if (!leerEn(p, e, 16)) { err = "CAB ilegible (archivos)"; return false; }
        std::string nombre; p += 16;
        for (;;) { int ch = std::fgetc(f); p++; if (ch <= 0) break; nombre.push_back((char)ch); if (nombre.size() > 255) break; }
        Archivo a; a.nombre = nombre; a.tam = le32(e); a.inicio = le32(e + 4);
        if (le16(e + 8) != 0) continue;
        if (want(nombre)) archivos.push_back(a);
    }
    if (archivos.empty()) { err = "el CAB no tiene los archivos esperados"; return false; }

    // bloques CFDATA
    std::vector<Bloque> bloques; bloques.reserve(ndata);
    p = cab + coffData; uint64_t total = 0;
    for (int i = 0; i < ndata; i++) {
        uint8_t d[8]; if (!leerEn(p, d, 8)) { err = "CAB ilegible (bloques)"; return false; }
        Bloque b; b.comp = le16(d + 4); b.descomp = le16(d + 6); b.pos = p + 8 + resData;
        if (b.descomp == 0 || b.descomp > 32768) { err = "CAB con bloques raros"; return false; }
        bloques.push_back(b); p = b.pos + b.comp; total += b.descomp;
    }
    (void)resFold;
    uint64_t fin = 0; for (auto& a : archivos) if (a.inicio + a.tam > fin) fin = a.inicio + a.tam;
    if (fin > total) { err = "CAB incompleto"; return false; }

    Lzx z; if (!z.init((tipo >> 8) & 0x1f)) { err = "ventana LZX no admitida"; return false; }
    Entrada in; in.f = f; in.bl = &bloques;
    Bits bt; bt.in = &in;
    std::vector<uint8_t> marco;
    uint64_t pos = 0;   // bytes ya escritos en la ventana (posicion absoluta)
    int ultimo = -1;

    for (size_t fr = 0; fr < bloques.size() && pos < fin; fr++) {
        uint32_t tamMarco = bloques[fr].descomp;
        uint64_t inicioMarco = (uint64_t)fr * 32768, finMarco = inicioMarco + tamMarco;
        if (!z.cabecera) {
            z.cabecera = true;
            if (bt.get(1)) { uint32_t hi = bt.get(16), lo = bt.get(16); z.e8tam = (int32_t)((hi << 16) | lo); }
        }
        while (pos < finMarco) {
            if (z.resto == 0) {
                if (z.tipo == 3 && (z.largo & 1)) in.byte();   // relleno tras un bloque sin comprimir de largo impar
                z.tipo = (int)bt.get(3);
                uint32_t a = bt.get(16), b = bt.get(8);
                z.resto = z.largo = (a << 8) | b;
                if (z.tipo == 2) {
                    for (int i = 0; i < 8; i++) z.alineado.len[i] = (uint8_t)bt.get(3);
                    if (!z.alineado.construir()) { err = "LZX: arbol alineado mal formado"; return false; }
                }
                if (z.tipo == 1 || z.tipo == 2) {
                    if (!z.leerLongitudes(bt, z.principal, 0, 256) || !z.leerLongitudes(bt, z.principal, 256, z.principal.nsim) || !z.principal.construir()) { err = "LZX: arbol principal mal formado"; return false; }
                    if (z.principal.len[0xE8]) z.e8 = true;
                    if (!z.leerLongitudes(bt, z.longitudes, 0, kLenTree) || !z.longitudes.construir()) { err = "LZX: arbol de longitudes mal formado"; return false; }
                } else if (z.tipo == 3) {
                    z.e8 = true;
                    if (bt.n == 0) bt.need(16);   // relleno de 1 a 16 bits hasta la palabra siguiente
                    bt.reset();
                    uint8_t r[12]; for (int i = 0; i < 12; i++) r[i] = (uint8_t)in.byte();
                    z.R0 = le32(r); z.R1 = le32(r + 4); z.R2 = le32(r + 8);
                } else { err = "LZX: tipo de bloque desconocido"; return false; }
                if (z.resto == 0) { err = "LZX: bloque vacio"; return false; }
            }
            uint64_t hastaMarco = finMarco - pos;
            if (z.tipo == 3) {
                uint32_t n = (uint32_t)std::min<uint64_t>(z.resto, hastaMarco);
                for (uint32_t i = 0; i < n; i++) z.win[(pos++) & z.mascara] = (uint8_t)in.byte();
                z.resto -= n;
                continue;
            }
            // bloque comprimido: un simbolo (literal o copia)
            int m = z.principal.leer(bt);
            if (m < 0) { err = "LZX: codigo principal invalido"; return false; }
            if (m < kNumChars) { z.win[(pos++) & z.mascara] = (uint8_t)m; z.resto--; continue; }
            m -= kNumChars;
            uint32_t largo = (uint32_t)(m & 7);
            if (largo == 7) { int l = z.longitudes.leer(bt); if (l < 0) { err = "LZX: codigo de longitud invalido"; return false; } largo += (uint32_t)l; }
            largo += kMinMatch;
            uint32_t slot = (uint32_t)(m >> 3), off;
            if (slot > 2) {
                uint32_t ex = z.extra[slot];
                off = z.base[slot] - 2;
                if (z.tipo == 2 && ex >= 3) {
                    if (ex > 3) off += bt.get((int)ex - 3) << 3;
                    int al = z.alineado.leer(bt); if (al < 0) { err = "LZX: codigo alineado invalido"; return false; }
                    off += (uint32_t)al;
                } else if (ex > 16) { off += bt.get(16) << (ex - 16); off += bt.get((int)ex - 16); }
                else off += bt.get((int)ex);
                z.R2 = z.R1; z.R1 = z.R0; z.R0 = off;
            } else if (slot == 0) off = z.R0;
            else if (slot == 1) { off = z.R1; z.R1 = z.R0; z.R0 = off; }
            else { off = z.R2; z.R2 = z.R0; z.R0 = off; }
            if (off == 0 || off > pos || off > z.ventana) { err = "LZX: copia fuera de la ventana"; return false; }
            if (largo > z.resto) { err = "LZX: copia mas larga que el bloque"; return false; }
            for (uint32_t i = 0; i < largo; i++, pos++) z.win[pos & z.mascara] = z.win[(pos - off) & z.mascara];
            z.resto -= largo;
        }
        // fin del marco: volver a alinear la entrada a 16 bits
        if (bt.n & 15) bt.drop(bt.n & 15);
        // copia del marco (con la traduccion E8 si toca) y escritura en los archivos
        marco.resize(tamMarco);
        for (uint32_t i = 0; i < tamMarco; i++) marco[i] = z.win[(inicioMarco + i) & z.mascara];
        if (z.e8 && z.e8tam && fr < 32768 && tamMarco > 10) {
            int32_t cur = (int32_t)inicioMarco;
            for (uint32_t i = 0; i < tamMarco - 10;) {
                if (marco[i] != 0xE8) { i++; cur++; continue; }
                int32_t abs = (int32_t)le32(&marco[i + 1]);
                if (abs >= -cur && abs < z.e8tam) {
                    int32_t rel = abs >= 0 ? abs - cur : abs + z.e8tam;
                    marco[i + 1] = (uint8_t)rel; marco[i + 2] = (uint8_t)(rel >> 8); marco[i + 3] = (uint8_t)(rel >> 16); marco[i + 4] = (uint8_t)(rel >> 24);
                }
                i += 5; cur += 5;
            }
        }
        for (auto& a : archivos) {
            uint64_t a0 = std::max(a.inicio, inicioMarco), a1 = std::min(a.inicio + a.tam, finMarco);
            if (a0 >= a1) continue;
            if (!a.f) {
                std::string ruta = outDir + "/" + a.nombre;
                a.f = std::fopen(ruta.c_str(), "wb");
                if (!a.f) { err = "no se puede escribir " + ruta; return false; }
            }
            if (std::fwrite(&marco[a0 - inicioMarco], 1, (size_t)(a1 - a0), a.f) != a1 - a0) { err = "disco lleno al extraer " + a.nombre; return false; }
            if (a1 == a.inicio + a.tam) { std::fclose(a.f); a.f = (FILE*)nullptr; a.tam = 0; a.inicio = UINT64_MAX / 2; }
        }
        int pct = (int)(100.0 * (double)finMarco / (double)fin);
        if (progress && pct != ultimo) { ultimo = pct; std::string t = "Archivos del .exe: " + std::to_string(pct) + " %"; progress(t.c_str(), (float)finMarco / (float)fin); }
    }
    return true;
}

} // namespace vs
