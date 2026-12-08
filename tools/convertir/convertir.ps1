# Convertidor: prepara en TU PC, desde TU copia de Steam, los datos para la PS Vita. No descarga el juego ni envia nada.
# Lo que genera sale del juego: solo para uso personal.
# Uso: doble clic en CONVERTIR.bat        |  CONVERTIR.bat "carpeta o .exe del juego"
# CONVERTIR.bat -Rapido                   |  ademas traduce el codigo del juego en el PC y compila un VPK mas rapido (pide VitaSDK)
param([string]$Juego = '', [switch]$Rapido)
$ErrorActionPreference = 'Stop'
$raiz = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$exeNombre = 'TheAquaticAdventureOfTheLastHuman.exe'
$sha = '58cbbe78412320374c8a9135806378c1f429ea1166398b8b44549cdd14d66c07'
$tmp = Join-Path $raiz 'work\convertir'; $sal = Join-Path $raiz 'work\para_la_vita'; $datos = Join-Path $sal 'data\aquatic'
function Show-Step($t) { Write-Host "`n== $t" -ForegroundColor Cyan }
function Stop-All($t) { Write-Host "`nNO SE PUDO CONTINUAR: $t" -ForegroundColor Red; exit 1 }
function Find-Tool($n) {   # junto al release, o compilada en el repositorio
    foreach ($p in @("herramientas\$n.exe", "build\herramientas\$n.exe")) { $c = Join-Path $raiz $p; if (Test-Path -LiteralPath $c) { return $c } }
    Stop-All "no esta $n.exe. Descarga el .zip del release (lo trae en la carpeta herramientas)."
}
function Find-Game {
    $libs = @()
    $st = (Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath
    if ($st) {
        $libs += $st; $v = Join-Path $st 'steamapps\libraryfolders.vdf'
        if (Test-Path -LiteralPath $v) { foreach ($m in [regex]::Matches((Get-Content -Raw -LiteralPath $v), '"path"\s+"([^"]+)"')) { $libs += $m.Groups[1].Value -replace '\\\\', '\' } }
    }
    foreach ($l in $libs) { $c = Join-Path $l "steamapps\common\The Aquatic Adventure of the Last Human\$exeNombre"; if (Test-Path -LiteralPath $c) { return $c } }
}

Show-Step '1/4 Tu copia del juego'
$conv = Find-Tool 'vsconv'
if ($Juego) { $exe = $Juego.Trim('"'); if (Test-Path -LiteralPath $exe -PathType Container) { $exe = Join-Path $exe $exeNombre } } else { $exe = Find-Game }
if (-not $exe -or -not (Test-Path -LiteralPath $exe)) { Stop-All "no encuentro el juego. Instalalo en Steam, o arrastra su carpeta encima de CONVERTIR.bat" }
Write-Host $exe
if ((Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLower() -ne $sha) { Stop-All 'no es la version admitida (Steam, App ID 401360, build 1379671). Verifica los archivos del juego en Steam.' }
Write-Host 'version correcta'

Show-Step '2/4 Extraer los archivos (no se ejecuta el juego)'
$ext = Join-Path $tmp 'juego'; New-Item -ItemType Directory -Force $ext, $datos | Out-Null
if (-not (Test-Path -LiteralPath (Join-Path $tmp 'extraido.ok'))) {
    # El .exe de Steam lleva dentro un archivo CAB de Windows
    $f = [IO.File]::OpenRead($exe)
    try {
        $b = New-Object byte[] 4194304; $n = $f.Read($b, 0, $b.Length)
        $o = [Text.Encoding]::GetEncoding(28591).GetString($b, 0, $n).IndexOf('MSCF', [StringComparison]::Ordinal)
        if ($o -lt 0) { Stop-All 'el .exe no tiene el formato esperado' }
        $queda = [BitConverter]::ToUInt32($b, $o + 8); [void]$f.Seek($o, 'Begin')
        $g = [IO.File]::Create((Join-Path $tmp 'juego.cab'))
        try { while ($queda -gt 0) { $n = $f.Read($b, 0, [int][Math]::Min($b.Length, $queda)); if ($n -le 0) { break }; $g.Write($b, 0, $n); $queda -= $n } } finally { $g.Close() }
    } finally { $f.Close() }
    & "$env:SystemRoot\System32\expand.exe" '-F:*' (Join-Path $tmp 'juego.cab') $ext | Out-Null
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath (Join-Path $ext 'data.win'))) { Stop-All 'no se pudo extraer (hace falta medio GB libre)' }
    Set-Content -LiteralPath (Join-Path $tmp 'extraido.ok') 'ok'
}
Write-Host 'correcto'

Show-Step '3/4 Convertir los datos (unos minutos)'
Push-Location -LiteralPath (Join-Path $raiz 'work')   # rutas relativas: valen aunque la carpeta tenga acentos
try { & $conv all 'convertir/juego/data.win' 'convertir/juego' 'para_la_vita/data/aquatic'; if ($LASTEXITCODE -ne 0) { Stop-All 'fallo la conversion' } } finally { Pop-Location }
New-Item -ItemType Directory -Force (Join-Path $datos 'game') | Out-Null
Copy-Item (Join-Path $ext '*.ogg') (Join-Path $datos 'game') -Force

Show-Step '4/4 El VPK'
if ($Rapido) {
    $aot = Find-Tool 'vsaot'
    if (-not $env:VITASDK) { $env:VITASDK = 'C:/vitasdk' }
    $sdk = $env:VITASDK -replace '\\', '/'
    if (-not (Test-Path "$sdk/bin/arm-vita-eabi-gcc.exe")) { Stop-All "no esta VitaSDK en $sdk (https://vitasdk.org). Sin -Rapido no hace falta." }
    $env:Path = "$sdk/bin;C:\msys64\ucrt64\bin;$env:Path"
    foreach ($h in 'cmake', 'ninja') { if (-not (Get-Command $h -ErrorAction SilentlyContinue)) { Stop-All "falta $h (paquete de MSYS2 UCRT64). Sin -Rapido no hace falta." } }
    Push-Location -LiteralPath $raiz
    try {
        New-Item -ItemType Directory -Force 'work/convertir/aot' | Out-Null
        & $aot 'work/para_la_vita/data/aquatic/vsdata/game.vsd' 'work/convertir/aot'; if ($LASTEXITCODE -ne 0) { Stop-All 'fallo la traduccion del codigo' }
        $d = ($raiz -replace '\\', '/') + '/work/convertir/aot'
        cmake -S motor -B build/rapido -G Ninja "-DCMAKE_TOOLCHAIN_FILE=$sdk/share/vita.toolchain.cmake" -DVS_PUBLICO=ON -DVS_RAPIDO=ON "-DVS_AOT_DIR=$d" | Out-Null
        if ($LASTEXITCODE -ne 0) { Stop-All 'cmake no pudo prepararlo' }
        Write-Host 'Compilando: puede tardar 15 minutos o mas'
        cmake --build build/rapido; if ($LASTEXITCODE -ne 0) { Stop-All 'fallo la compilacion' }
        Copy-Item 'build/rapido/vsvita.vpk' (Join-Path $sal 'AquaticVita.vpk') -Force
    } finally { Pop-Location }
} else {
    $v = @('AquaticVita.vpk', 'build\publico\vsvita.vpk') | ForEach-Object { Join-Path $raiz $_ } | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
    if ($v) { Copy-Item -LiteralPath $v (Join-Path $sal 'AquaticVita.vpk') -Force } else { Write-Host 'Descarga AquaticVita.vpk del release.' -ForegroundColor Yellow }
}
@('Para tu PS Vita (con VitaShell, por USB o FTP):', '1. Copia la carpeta data a la raiz de ux0: (combinar carpetas).', '2. Copia AquaticVita.vpk a la Vita e instalalo.', '3. Abre Aquatic Adventure.', '',
  'Hace falta ur0:data/libshacccg.suprx y Unsafe homebrew activado.', 'Los datos (y el VPK, si usaste -Rapido) son solo para ti: no los compartas.') | Set-Content -LiteralPath (Join-Path $sal 'LEEME.txt') -Encoding UTF8
Write-Host "`nLISTO. Todo esta en: $sal" -ForegroundColor Green
