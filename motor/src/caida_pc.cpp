#if defined(_WIN32) && !defined(__vita__)
// caidas en PC: direccion y pila aproximada, para addr2line
#include <windows.h>
#include <cstdio>
static LONG WINAPI caida(EXCEPTION_POINTERS* e) {
    uintptr_t b = (uintptr_t)GetModuleHandleA(nullptr); uintptr_t* sp = (uintptr_t*)e->ContextRecord->Rsp;
    std::printf("[caida] codigo %lx rip +%llx dato %llx pila", e->ExceptionRecord->ExceptionCode, (unsigned long long)(e->ContextRecord->Rip - b), (unsigned long long)(e->ExceptionRecord->NumberParameters > 1 ? e->ExceptionRecord->ExceptionInformation[1] : 0));
    for (int k = 0, n = 0; k < 600 && n < 40; k++) { uintptr_t v = sp[k] - b; if (v > 0x1000 && v < 0x2000000) { std::printf(" %llx", (unsigned long long)v); n++; } }
    std::printf(" \n"); std::fflush(stdout); return EXCEPTION_EXECUTE_HANDLER;
}
static int gCaida = (SetUnhandledExceptionFilter(caida), 0);
#endif
