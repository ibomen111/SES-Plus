#!/bin/sh
# Önce ../derle.sh ile SES+.exe derlenmiş olmalı. Sırayla: kaldırıcı, sonra onu ve programı içine alan kurulum.
set -e
python3 -I metin_uret.py
python3 -I ortak_uret.py
LIBS="-lmsimg32 -lole32 -luuid -lshell32 -ladvapi32 -lgdi32 -luser32 -lgdiplus -lshlwapi -lwtsapi32"
FLAGS="-std=c++17 -O2 -Wall -Wno-unused-function -municode -mwindows -static -s"
x86_64-w64-mingw32-windres kaldir.rc -O coff -o kaldir.o
x86_64-w64-mingw32-g++ $FLAGS -DUNINSTALL kurulum.cpp kaldir.o -o "Uninstall SES+.exe" $LIBS
x86_64-w64-mingw32-windres setup.rc -O coff -o setup.o
x86_64-w64-mingw32-g++ $FLAGS kurulum.cpp setup.o -o "Setup SES+.exe" $LIBS
rm kaldir.o setup.o
