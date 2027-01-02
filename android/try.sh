#!/bin/bash
# used by .github/workflows/android.yml: installs the sample, starts it, plays with a finger, leaves and comes back
mkdir -p shots; P=com.js3rr4n0.lake
adb install -r lake.apk || exit 1
adb shell settings put secure immersive_mode_confirmations confirmed
adb logcat -c; adb shell am start -W -n $P/android.app.NativeActivity
for i in 1 2 3 4; do sleep 20; adb exec-out screencap -p > shots/start_$i.png; done
adb shell input tap 1200 540; sleep 8; adb exec-out screencap -p > shots/tap.png
adb shell input swipe 1700 500 1300 500 600; sleep 3; adb exec-out screencap -p > shots/look.png
adb shell input swipe 400 800 400 500 2500; sleep 2; adb exec-out screencap -p > shots/walk.png
adb shell input keyevent HOME; sleep 4; adb shell am start -n $P/android.app.NativeActivity; sleep 8; adb exec-out screencap -p > shots/back.png
adb shell input keyevent BACK; sleep 4; adb exec-out screencap -p > shots/menu.png
adb logcat -d | grep -iE "ember|AndroidRuntime|DEBUG  |libc  |EGL" > shots/log.txt; tail -60 shots/log.txt
adb shell pidof $P || { echo "the game is not running"; exit 1; }
