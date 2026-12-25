#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

# 仅用于独占的 CI runner。两套镜像复用同一批静态测试程序。
set -euo pipefail
export ANDROID_AVD_HOME="$RUNNER_TEMP/caors-avd"
mkdir -p "$ANDROID_AVD_HOME"
adb="$ANDROID_HOME/platform-tools/adb"
"$adb" start-server

run_image() (
  local tag=$1 page=$2 port=$3
  local serial="emulator-$port" name="caors-$page"
  local log="$RUNNER_TEMP/$name.log"
  avdmanager create avd -n "$name" -k "system-images;android-35;$tag;x86_64" <<< no
  "$ANDROID_HOME/emulator/emulator" -avd "$name" -port "$port" -no-window -no-audio \
    -no-snapshot -no-boot-anim -no-metrics -gpu software -accel on >"$log" 2>&1 &
  local pid=$!
  cleanup() {
    local status=$?
    if (( status != 0 )); then tail -100 "$log"; fi
    timeout 10 "$adb" -s "$serial" emu kill || kill "$pid" 2>/dev/null || true
    wait "$pid" || true
    avdmanager delete avd -n "$name"
  }
  trap cleanup EXIT
  for ((i = 0; i < 90; ++i)); do
    kill -0 "$pid"
    if [[ $(timeout 5 "$adb" -s "$serial" shell getprop sys.boot_completed 2>/dev/null) == 1 ]]; then
      python3 scripts/android_tests.py build/android/emulator --adb "$adb" \
        --serial "$serial" --page-size "$page"
      return
    fi
    sleep 4
  done
  echo "等待 $name 启动超时" >&2
  exit 1
)

run_image default 4096 5554
run_image google_apis_ps16k 16384 5556
