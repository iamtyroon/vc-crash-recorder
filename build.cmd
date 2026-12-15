@echo off
rem Needs Zig (https://ziglang.org). Produces a 32-bit CrashRecorder.asi.
zig cc -target x86-windows-gnu -shared -O2 -o CrashRecorder.asi src\CrashRecorder.c
