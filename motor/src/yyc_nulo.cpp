// En este juego la logica es bytecode: no hay puente nativo. Sustituye a yyc.cpp con funciones vacias.
#include "runtime.h"
#include "yyc.h"
#include <chrono>
namespace vs {
std::string gYycExe; bool gYycPerf = false; double gYycLentoUs = 0; bool gYycSinAtajos = false, gYycSinGolpes = false;
bool yycOn() { return false; }
bool yycInit(Game&, std::string&) { return true; }
Value yycCall(Game&, int, Ctx&, Value*, int) { return Value(); }
void yycAttach(Game&, Instance*) {}
void yycDetach(Game&, Instance*) {}
void yycReport() {}
void yycDumpState(int) {}
uint64_t yycHashSlots(uint64_t h, const Instance*) { return h; }
void yycPerfFrame(int) {}
bool yycGlobalGet(int, double&) { return false; }
bool yycGlobalSet(int, double) { return false; }
int (*gPasoLote(int))(Instance*) { return nullptr; }
double momoNowUs() { return (double)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
}
