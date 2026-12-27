#!/bin/sh
# Linux'ta mingw-w64 ile derleme (Windows'ta MSYS2 g++ ile de aynı komutlar, önek olmadan)
set -e
x86_64-w64-mingw32-windres kaynak.rc -O coff -o kaynak.o
x86_64-w64-mingw32-g++ -std=c++17 -O2 -Wall -municode -mwindows -static -s "SES+.cpp" kaynak.o -o "SES+.exe" \
  -lmsimg32 -lole32 -luuid -lshell32 -ladvapi32 -lgdi32 -luser32 -lgdiplus -lshlwapi
rm kaynak.o
