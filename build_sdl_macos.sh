#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")"

if ! command -v brew >/dev/null 2>&1; then
  echo "未找到 Homebrew。请先安装 Homebrew，然后运行：brew install sdl2 sdl2_ttf"
  exit 1
fi

missing=()
if ! brew --prefix sdl2 >/dev/null 2>&1 || [ ! -d "$(brew --prefix sdl2 2>/dev/null)" ]; then
  missing+=("sdl2")
fi
if ! brew --prefix sdl2_ttf >/dev/null 2>&1 || [ ! -d "$(brew --prefix sdl2_ttf 2>/dev/null)" ]; then
  missing+=("sdl2_ttf")
fi

if [ "${#missing[@]}" -gt 0 ]; then
  echo "缺少 SDL 依赖：${missing[*]}"
  echo "请运行：brew install sdl2 sdl2_ttf"
  exit 1
fi

SDL2_PREFIX="$(brew --prefix sdl2)"
SDL2_TTF_PREFIX="$(brew --prefix sdl2_ttf)"
OUT="${1:-build/PigCountryKillSDL}"

mkdir -p "$(dirname "$OUT")"

clang++ -std=c++17 -O2 -Wall -Wextra \
  main_sdl.cpp \
  game_engine.cpp ai_engine.cpp characters.cpp team_battle.cpp \
  betting_system.cpp betting_round.cpp commentary.cpp settlement.cpp \
  -I"$SDL2_PREFIX/include/SDL2" \
  -I"$SDL2_TTF_PREFIX/include/SDL2" \
  -D_THREAD_SAFE \
  -L"$SDL2_PREFIX/lib" \
  -L"$SDL2_TTF_PREFIX/lib" \
  -Wl,-rpath,"$SDL2_PREFIX/lib" \
  -Wl,-rpath,"$SDL2_TTF_PREFIX/lib" \
  -lSDL2 -lSDL2_ttf \
  -o "$OUT"

echo "编译成功：$OUT"
echo "运行：./$OUT"
