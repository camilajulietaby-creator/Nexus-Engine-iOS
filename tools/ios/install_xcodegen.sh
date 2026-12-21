#!/usr/bin/env bash
# Instala xcodegen con reintentos (Homebrew en runners Intel no tiene bottle y compila
# desde fuente vía Swift Package Manager; el `git clone` de una dependencia a veces falla
# por una red inestable, no por el código). Si brew falla varias veces, baja el binario
# prearmado directo del release de GitHub, sin pasar por brew/SPM.
set -euo pipefail

if command -v xcodegen >/dev/null 2>&1; then
  echo "xcodegen ya está instalado: $(xcodegen --version)"
  exit 0
fi

echo "--- Intentando brew install xcodegen (hasta 3 intentos) ---"
for i in 1 2 3; do
  if brew install xcodegen; then
    echo "xcodegen instalado via Homebrew (intento $i)"
    xcodegen --version
    exit 0
  fi
  echo "brew install xcodegen falló (intento $i/3), reintentando en 10s..."
  sleep 10
done

echo "--- brew falló 3 veces, bajando el binario prearmado del release de GitHub ---"
TAG=$(curl -fsSL https://api.github.com/repos/yonaskolb/XcodeGen/releases/latest | python3 -c "import json,sys; print(json.load(sys.stdin)['tag_name'])")
echo "Última versión de XcodeGen: $TAG"

ASSET_URL=$(curl -fsSL "https://api.github.com/repos/yonaskolb/XcodeGen/releases/tags/$TAG" \
  | python3 -c "
import json,sys
d = json.load(sys.stdin)
candidates = [a['browser_download_url'] for a in d['assets'] if 'artifactbundle' in a['name'].lower() or a['name'].lower().endswith('.zip')]
print(candidates[0] if candidates else '')
")

if [ -z "$ASSET_URL" ]; then
  echo "::error::No se encontró un asset descargable en el release $TAG de XcodeGen"
  exit 1
fi

echo "Descargando: $ASSET_URL"
curl -fsSL -o /tmp/xcodegen.zip "$ASSET_URL"
mkdir -p /tmp/xcodegen_extracted
unzip -q /tmp/xcodegen.zip -d /tmp/xcodegen_extracted

BIN_PATH=$(find /tmp/xcodegen_extracted -type f -name "xcodegen" -perm -u+x 2>/dev/null | head -1)
if [ -z "$BIN_PATH" ]; then
  BIN_PATH=$(find /tmp/xcodegen_extracted -type f -name "xcodegen" | head -1)
fi
if [ -z "$BIN_PATH" ]; then
  echo "::error::No se encontró el ejecutable 'xcodegen' dentro de $ASSET_URL"
  find /tmp/xcodegen_extracted -maxdepth 4
  exit 1
fi

chmod +x "$BIN_PATH"
sudo cp "$BIN_PATH" /usr/local/bin/xcodegen || cp "$BIN_PATH" /usr/local/bin/xcodegen
xcodegen --version
echo "xcodegen instalado desde el release de GitHub (fallback, sin Homebrew)"
