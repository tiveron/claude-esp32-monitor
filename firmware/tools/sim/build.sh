#!/bin/sh
# Simulador da tela no PC (Linux/WSL): compila a ui.cpp com LVGL 8.4 e grava capturas em out/*.ppm.
# Uso: sh build.sh        (baixa a LVGL v8.4.0 em ./lvgl na primeira vez)
#      sh build.sh bench  mede o custo de desenhar cada animação com buffers de 20 e 40 linhas
# Mudou o lv_conf.h? Apague build/liblvgl.a para recompilar a LVGL.
set -e
cd "$(dirname "$0")"
SRC=../../claude_monitor
[ -d lvgl ] || git clone -q --depth 1 -b v8.4.0 https://github.com/lvgl/lvgl.git lvgl
mkdir -p build cfg out
cp $SRC/lv_conf.h cfg/lv_conf.h
INC="-Icfg -I. -Ilvgl -I$SRC -DLV_CONF_INCLUDE_SIMPLE"
if [ ! -f build/liblvgl.a ]; then
  for f in $(find lvgl/src -name '*.c'); do gcc -O1 -c $INC "$f" -o "build/$(echo "$f" | md5sum | cut -c1-12).o"; done
  ar rcs build/liblvgl.a build/*.o && rm -f build/*.o
fi
for f in $SRC/font_*.c; do gcc -O1 -c $INC "$f" -o "build/$(basename "$f" .c).fo"; done
g++ -O1 $INC -c $SRC/ui.cpp -o build/ui.o
g++ -O1 $INC -c $SRC/mascot.cpp -o build/mascot.o
g++ -O1 $INC -c sim.cpp -o build/sim.o
g++ -O1 $INC merge_test.cpp -o build/merge_test && ./build/merge_test
g++ build/sim.o build/ui.o build/mascot.o build/*.fo build/liblvgl.a -o build/sim
if [ "$1" = bench ]; then
  g++ -O1 $INC -c bench.cpp -o build/bench.o
  g++ build/bench.o build/ui.o build/mascot.o build/*.fo build/liblvgl.a -o build/bench
  ./build/bench 20 && ./build/bench 40
else
  ./build/sim
fi
