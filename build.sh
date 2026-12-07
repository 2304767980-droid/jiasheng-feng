#!/usr/bin/env bash
# build.sh —— 一键构建 libPvPEsp.so
# 依赖：Android NDK r23+（r26 已验证），cmake 3.18+，git（可选，用于拉取 Dobby）
set -euo pipefail

cd "$(dirname "$0")"

NDK="${ANDROID_NDK_HOME:-${ANDROID_NDK:-}}"
if [[ -z "$NDK" ]]; then
  for c in "$HOME/Android/Sdk/ndk"/* /opt/android-ndk* /usr/local/android-ndk*; do
    [[ -d "$c" ]] && NDK="$c" && break
  done
fi
if [[ -z "$NDK" || ! -d "$NDK" ]]; then
  echo "[!] 找不到 NDK，请设置 ANDROID_NDK_HOME 或 ANDROID_NDK"
  exit 1
fi
echo "[*] NDK = $NDK"

ABI="${ABI:-arm64-v8a}"
API="${API:-26}"
BUILD_DIR="build/${ABI}"

# ---- 可选：拉取 Dobby（强烈建议，内置 fallback hook 鲁棒性较差） ----
if [[ ! -f third_party/Dobby/CMakeLists.txt ]]; then
  echo "[*] 未发现 Dobby，尝试拉取..."
  if git clone --depth 1 https://github.com/jmpews/Dobby.git third_party/Dobby 2>/dev/null; then
    echo "[+] Dobby 就绪"
  else
    echo "[!] Dobby 拉取失败，将使用内置最小 inline hook"
  fi
else
  echo "[*] Dobby 已存在"
fi

echo "[*] 配置 CMake ..."
cmake -B "$BUILD_DIR" \
  -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI="$ABI" \
  -DANDROID_PLATFORM="android-$API" \
  -DANDROID_STL=c++_static \
  -DCMAKE_BUILD_TYPE=Release

echo "[*] 编译 ..."
cmake --build "$BUILD_DIR" -j"$(nproc 2>/dev/null || echo 4)"

SO="$BUILD_DIR/libPvPEsp.so"
if [[ -f "$SO" ]]; then
  echo ""
  echo "================ 构建成功 ================"
  ls -lh "$SO"
  file "$SO" 2>/dev/null || true
  echo ""
  echo "下一步："
  echo "  1) adb push $SO /data/local/tmp/libPvPEsp.so"
  echo "  2) adb push espc.cfg /data/local/tmp/espc.cfg"
  echo "  3) 运行 injector 注入到游戏进程"
  echo "  4) adb logcat -s PvPEsp 观察自举日志"
else
  echo "[!] 构建失败，未找到 $SO"
  exit 1
fi
