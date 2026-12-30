#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
BIN_PATH="$PROJECT_DIR/build-arm64/parabrick3d"
# Use /mnt/SDCARD/Apps/ParaBrick3D if an SD card is mounted; otherwise install into /mnt/UDISK/Apps/ParaBrick3D
if [[ "$(adb shell 'grep -qs " /mnt/SDCARD " /proc/mounts && echo YES || echo NO' | tr -d '\r\n')" == "YES" ]]; then
    APP_DIR="/mnt/SDCARD/Apps/ParaBrick3D"
else
    APP_DIR="/mnt/UDISK/Apps/ParaBrick3D"
fi

for source in "$SCRIPT_DIR/build_trimui.sh" "$PROJECT_DIR"/src/*/*.{cpp,hpp}; do
    if [[ ! -f "$BIN_PATH" || "$source" -nt "$BIN_PATH" ]]; then
        echo "[deploy_trimui] Binary missing or outdated, building first..."
        "$SCRIPT_DIR/build_trimui.sh"
        break
    fi
done

echo "[deploy_trimui] Pushing binary and launcher to $APP_DIR..."
adb shell "mkdir -p $APP_DIR/assets/levels $APP_DIR/assets/fonts $APP_DIR/assets/models"
adb push "$PROJECT_DIR"/assets/models/*.{obj,mtl} "$APP_DIR/assets/models/"
adb push "$PROJECT_DIR"/assets/levels/*.json "$APP_DIR/assets/levels/"
adb push "$PROJECT_DIR/assets/fonts/hud_font.bin" "$APP_DIR/assets/fonts/"
adb push "$BIN_PATH" "$APP_DIR/parabrick3d"
adb shell "chmod +x $APP_DIR/parabrick3d"

adb shell "cat << 'EOF' > $APP_DIR/launch.sh
#!/bin/sh
progdir=\`dirname \"\$0\"\`
cd \"\$progdir\"
export LD_LIBRARY_PATH=/usr/trimui/lib:\$LD_LIBRARY_PATH
export SDL_GAMECONTROLLERCONFIG_FILE=/usr/trimui/gamecontrollerdb.txt
echo 1 > /tmp/stay_awake
./parabrick3d
rm -f /tmp/stay_awake
EOF
chmod +x $APP_DIR/launch.sh"

adb shell "cat << 'EOF' > $APP_DIR/config.json
{
  \"label\": \"ParaBrick 3D\",
  \"label.ch.lang\": \"ParaBrick 3D\",
  \"icon\": \"\",
  \"icontop\": \"\",
  \"launch\": \"launch.sh\",
  \"description\": \"ParaBrick 3D - 3D 递归推箱引擎\",
  \"description.ch.lang\": \"ParaBrick 3D - 3D 递归推箱引擎\"
}
EOF"

echo "[deploy_trimui] Running headless smoke test on TrimUI..."
adb shell "cd $APP_DIR && LD_LIBRARY_PATH=/usr/trimui/lib ./parabrick3d --headless-smoke"
echo "[deploy_trimui] Deployed to $APP_DIR!"
