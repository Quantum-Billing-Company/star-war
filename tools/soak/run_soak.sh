#!/usr/bin/env bash
# Long run of the Android game on an emulator (or a phone over adb): installs the
# APK, starts the game in soak mode (it switches between the menu and two-player
# games by itself with the camera on), then every minute records the app's memory
# and the body tracker's speed. Writes soak.csv and soak-logcat.txt.
#   tools/soak/run_soak.sh app.apk [minutes]
set -u
APK="$1"
MIN="${2:-20}"
PKG=com.quantumbilling.wing
adb wait-for-device
adb install -r -g "$APK"
adb shell pm grant $PKG android.permission.CAMERA || true
adb logcat -c
adb shell am start -n $PKG/.WingActivity --ez soak true
sleep 20
echo "minute,total_pss_kb,java_heap_kb,native_heap_kb,graphics_kb,tracker_fps,tracker_ms" > soak.csv
for m in $(seq 1 "$MIN"); do
  sleep 60
  mi=$(adb shell dumpsys meminfo $PKG)
  total=$(echo "$mi" | awk '/TOTAL PSS:/ {print $3; exit} /^ *TOTAL / {print $2; exit}')
  java=$(echo "$mi" | awk '/Java Heap:/ {print $3; exit}')
  native=$(echo "$mi" | awk '/Native Heap:/ {print $3; exit}')
  gfx=$(echo "$mi" | awk '/Graphics:/ {print $2; exit}')
  line=$(adb logcat -d -s wing:I | grep "tracker " | tail -1)
  fps=$(echo "$line" | sed -n 's/.*tracker \([0-9.]*\) fps.*/\1/p')
  ms=$(echo "$line" | sed -n 's/.* \([0-9.]*\) ms per frame.*/\1/p')
  echo "$m,${total:-},${java:-},${native:-},${gfx:-},${fps:-},${ms:-}" | tee -a soak.csv
  if ! adb shell pidof $PKG >/dev/null; then echo "the game stopped"; break; fi
done
adb logcat -d -s wing:* > soak-logcat.txt
adb shell dumpsys meminfo $PKG > soak-meminfo-end.txt || true
