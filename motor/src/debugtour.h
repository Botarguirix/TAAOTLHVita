// Modos de prueba de rendimiento: recorrido de salas, estres con enemigos y modo sin morir (ver debugtour.cpp)
#pragma once
#include <cstdint>
#include <string>

namespace vs {
class Game;
void debugTourInit(Game& g, const std::string& saveDir);
void debugTourBeforeStep(Game& g);
void debugTourAfterFrame(Game& g, double stepMs, double drawMs, double frameMs);   // frameMs = tiempo real entre frames

// Menus del runner. SELECT (soltar sin tocar L/R) abre MODS; SELECT + L + R abre TRUCOS (F3 / F2 en PC).
// Botones: bit 0 arriba, 1 abajo, 2 izquierda, 3 derecha, 4 aceptar (X), 5 volver (O), 6 SELECT, 7 L, 8 R. Devuelve
// true si el juego debe quedarse en pausa este frame; si un menu esta abierto (o se acaba de cerrar y siguen botones
// pulsados) borra la entrada del mando para el juego.
bool cheatsInput(Game& g, uint32_t buttons);

// Opciones del menu de MODS (save/mods.ini): no son trampas, son ajustes del port.
struct ModsCfg {
    int lang = 0;    // 0 ingles (original), 1 espanol
    int font = 0;    // 0 original; fuente del sistema de la Vita: 1 negrita, 2 normal, 3 estrecha, 4 con remates (9.9)
    int tsize = 100; // tamano del texto en % (9.9): 100, 90, 80, 70
    int icons = 1;   // 1 iconos de botones de la Vita, 0 nombres originales (mando de Xbox)
    int touch = 1;   // panel trasero: 0 apagado, 1 solo arriba (como Shotgun King Vita), 2 entero (mitades)
    int fog = 4;     // barreras de jefe (TRUCOS): 0 original, 1 una pasada, 2 ligeras, 3 solidas, 4 minimas (mods.ini barreras=)
    int orbes = 0;   // orbes de Moka (TRUCOS): 0 original, 1 agrupados (todas las capas normales y luego todos los brillos)
    // mandos (mod de la ficha de controles): boton de cada accion, para "Mando" y "Mando (alt.)". Acciones: saltar, golpear, arco,
    // esquivar, usar objeto, cambiar objeto. Botones: 0 cruz, 1 circulo, 2 cuadrado, 3 triangulo, 4 L, 5 R. Siempre los seis, sin repetir.
    int mando[2][6] = {{0, 2, 5, 4, 3, 1}, {0, 2, 1, 4, 3, 5}};
    int hojas = 1;   // hojas al acertar un golpe (TRUCOS): 0 original (9), 1 menos (4), 2 minimas (2)
    int hud = 50;    // tamano del HUD en % (9.4): 100 original, 50 por defecto (pedido del usuario: al menos 50 % mas pequeno)
};
extern ModsCfg gMods;
bool fichaControles(int tipo);   // el juego va a dibujar su ficha de teclado o mando: true = la sustituye la de la Vita (controles.png)
void fichaIconos(int tipo);
void momoLogrosAbrir();   // pantalla de logros (pestana de la pausa)
void mandoAbrir();   // pantalla para cambiar los botones
int momoTipoDe(double v, int& ultimo);   // lo mismo que momoTipo con otra variable
int momoTipo();   // fuerza el tipo de control a mando (2) o alternativo (3); 0 = no se toca
// Archivo de prueba en save/ con su nombre exacto o con sufijo "_xxx" antes de la extension (ver debugtour.cpp)
void keysApplyPad(Game& g);   // main_vita.cpp: botones del mando que keys.txt mantiene pulsados, tras leer el mando real
bool testFileExists(const std::string& saveDir, const std::string& base);
std::string testFilePath(const std::string& saveDir, const std::string& base);   // ruta del archivo de prueba activo (el mas nuevo con sufijo)
// Botones de hombro del panel trasero para un toque en (x, y) del panel (0..1919 x 0..1087): 1 = L1, 2 = R1, 0 = nada
int rearTouchZone(int x, int y);
}
