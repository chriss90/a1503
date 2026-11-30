#!/bin/bash
# a1503 - plik uruchomieniowy.
# Podwójne kliknięcie w Finderze (lub ./a1503.command w terminalu):
#   1. używa CMake i Ninja z systemu (brew install cmake ninja sdl3); bez nich instaluje je w .venv,
#   2. buduje grę (preset "release"; bez SDL3 w systemie pobiera i kompiluje go, kilka minut),
#   3. uruchamia bin/a1503.app z danymi z folderu "Anno 1503 - History Edition".
# Argumenty są przekazywane do gry, np.:  ./a1503.command --browse ToolGfx/Startup.tex
# Samo budowanie bez uruchamiania:      ./a1503.command --build-only
set -euo pipefail

cd "$(dirname "$0")"
ROOT="$(pwd -P)"

BUILD_ONLY=0
if [[ "${1:-}" == "--build-only" ]]; then
    BUILD_ONLY=1
    shift
fi

find_tool() {
    if command -v "$1" >/dev/null 2>&1; then
        command -v "$1"
    elif [[ -x "$ROOT/.venv/bin/$1" ]]; then
        echo "$ROOT/.venv/bin/$1"
    fi
}

CMAKE="$(find_tool cmake)"
NINJA="$(find_tool ninja)"
if [[ -z "$CMAKE" || -z "$NINJA" ]]; then
    echo "Instaluję CMake i Ninja lokalnie w .venv ..."
    python3 -m venv "$ROOT/.venv"
    "$ROOT/.venv/bin/pip" install --quiet --disable-pip-version-check cmake ninja
    CMAKE="$ROOT/.venv/bin/cmake"
    NINJA="$ROOT/.venv/bin/ninja"
fi
export PATH="$(dirname "$NINJA"):$PATH"

if [[ "$(uname)" == "Darwin" ]]; then
    GAME="$ROOT/bin/a1503.app/Contents/MacOS/a1503"
else
    GAME="$ROOT/bin/a1503"
fi

BUILD_DIR="$ROOT/build/release"
CACHE="$BUILD_DIR/CMakeCache.txt"

# CMake i Ninja zapisują ścieżki bezwzględne w plikach kompilacji.
if [[ -f "$CACHE" ]] && {
    ! grep -Fxq "CMAKE_HOME_DIRECTORY:INTERNAL=$ROOT" "$CACHE" ||
    ! grep -Fxq "CMAKE_CACHEFILE_DIR:INTERNAL=$BUILD_DIR" "$CACHE"
}; then
    backup="$(mktemp -d "$ROOT/build/release.backup.XXXXXXXX")"
    mv "$BUILD_DIR" "$backup/release"
    echo "Katalog projektu się zmienił. Poprzednią kompilację zachowano w: $backup/release"
fi

# Budowanie przyrostowe: przygotuj konfigurację, gdy brakuje plików kompilacji.
if [[ ! -f "$CACHE" || ! -f "$BUILD_DIR/build.ninja" ]]; then
    "$CMAKE" --preset release -DCMAKE_MAKE_PROGRAM="$NINJA"
fi
"$CMAKE" --build --preset release

if [[ $BUILD_ONLY -eq 1 ]]; then
    echo "Zbudowano: $GAME"
    exit 0
fi

DATA="$ROOT/Anno 1503 - History Edition"
if [[ -z "${A1503_DATA:-}" && -z "${OPEN1503_DATA:-}" && -f "$DATA/ToolGfx/Startup.tex" ]]; then
    export A1503_DATA="$DATA"
fi

exec "$GAME" "$@"
