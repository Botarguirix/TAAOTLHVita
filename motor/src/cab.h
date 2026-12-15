// Extrae archivos del CAB de Windows que va dentro del .exe de Steam (compresion LZX).
// Asi la consola puede preparar los datos sin pasar por el PC: el usuario solo copia el .exe del juego.
#pragma once
#include <cstdint>
#include <functional>
#include <string>

namespace vs {

// exe: el .exe (o un .cab suelto). outDir: carpeta de salida (debe existir).
// want: decide que archivos se escriben, por su nombre dentro del CAB. progress: texto y fraccion 0..1.
bool extractCab(const std::string& exe, const std::string& outDir, const std::function<bool(const std::string&)>& want,
                const std::function<void(const char*, float)>& progress, std::string& err);

} // namespace vs
