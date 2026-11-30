#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
BIN_PATH="$PROJECT_DIR/build-arm64/parabrick3d"
APP_DIR="/mnt/SDCARD/Apps/ParaBrick3D"

if [[ ! -f "$BIN_PATH" ]]; then
    echo "[deploy_trimui] Binary not found, building first..."
    "$SCRIPT_DIR/build_trimui.sh"
fi

echo "[deploy_trimui] Pushing binary and launcher to $APP_DIR..."
adb shell "mkdir -p $APP_DIR"
adb push "$BIN_PATH" "$APP_DIR/parabrick3d"
adb shell "chmod +x $APP_DIR/parabrick3d"

adb shell "cat << 'EOF' > $APP_DIR/launch.sh
#!/bin/sh
cd \"\$(dirname \"\$0\")\"
export LD_LIBRARY_PATH=/usr/trimui/lib:\$LD_LIBRARY_PATH
export SDL_GAMECONTROLLERCONFIG_FILE=/usr/trimui/gamecontrollerdb.txt
exec ./parabrick3d
EOF
chmod +x $APP_DIR/launch.sh"

adb shell "cat << 'EOF' > $APP_DIR/config.json
{
  \"label\": \"ParaBrick 3D\",
  \"icon\": \"\",
  \"iconsel\": \"\",
  \"launch\": \"launch.sh\",
  \"description\": \"ParaBrick 3D - Recursive 3D Sokoban Engine\"
}
EOF"

echo "[deploy_trimui] Running headless smoke test on TrimUI..."
adb shell "LD_LIBRARY_PATH=/usr/trimui/lib $APP_DIR/parabrick3d --headless-smoke"
echo "[deploy_trimui] Deployed to $APP_DIR!"
