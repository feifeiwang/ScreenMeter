#!/bin/sh
set -eu
TARGET=x86-windows.win7-gnu
python -m ziglang cc -target $TARGET -Os -Wall -Wextra -Wno-unused-parameter -ffreestanding -fno-stack-protector -c meter.c -o meter.obj
python -m ziglang build-exe -target $TARGET -fentry=start --subsystem windows -fstrip -O ReleaseSmall -luser32 -lgdi32 -lkernel32 -femit-bin=ScreenMeter.exe meter.obj app.rc
