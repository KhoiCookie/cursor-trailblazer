#!/bin/sh
# Requires MinGW-w64.
x86_64-w64-mingw32-g++ -std=c++17 -O2 -Wall -Wextra -municode -mwindows -static -s main.cpp -o CursorTrailblazer.exe -lgdi32 -lshell32 -luser32 -ladvapi32
