"""LiveArea del VPK publico: las mismas imagenes (modificadas por el usuario) que la personal. Desde la raiz."""
import subprocess, sys
sys.exit(subprocess.call([sys.executable, "tools/make_livearea_personal.py", "--publica"]))
