#!/usr/bin/env bash
set -euo pipefail

rm -rf build_win64
mkdir -p build_win64
cp -r resources build_win64/resources
cp -r keg build_win64/keg
mkdir -p build_win64/keg/win64
cp -r winautocopy/libwinpthread-1.dll build_win64

CXX="x86_64-w64-mingw32-g++"
CC="x86_64-w64-mingw32-gcc"
CXXFLAGS="-std=c++17 -O2 -Iinclude -Iwin64/include"
OBJ_DIR="build_win64/keg/win64"

$CXX $CXXFLAGS -c src/main.cpp -o "$OBJ_DIR/mn.o"
$CXX $CXXFLAGS -c src/console.cpp -o "$OBJ_DIR/csl.o"

# put your scripts here
EXTRA_OBJS=()
for cpp in src/intro.cpp src/pause_menu.cpp; do
  if [ -f "$cpp" ]; then
    obj="$OBJ_DIR/$(basename "${cpp%.cpp}.o")"
    $CXX $CXXFLAGS -c "$cpp" -o "$obj"
    EXTRA_OBJS+=("$obj")
  fi
done

GLAD_OBJ=""
if [ -f "src/glad.c" ]; then
  GLAD_OBJ="$OBJ_DIR/glad.o"
  $CC -O2 -Iinclude -Iwin64/include -c src/glad.c -o "$GLAD_OBJ"
elif [ -f "include/glad/glad.c" ]; then
  GLAD_OBJ="$OBJ_DIR/glad.o"
  $CC -O2 -Iinclude -Iwin64/include -c include/glad/glad.c -o "$GLAD_OBJ"
fi

$CXX \
  "$OBJ_DIR/mn.o" \
  "$OBJ_DIR/csl.o" \
  "${EXTRA_OBJS[@]}" \
  ${GLAD_OBJ:+"$GLAD_OBJ"} \
  -Lwin64/lib \
  -static-libgcc -static-libstdc++ \
  -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic \
  -lglfw3 -lopengl32 -lgdi32 -luser32 -lshell32 \
  -o build_win64/klocked.exe

wine build_win64/klocked.exe
