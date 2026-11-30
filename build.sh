#!/bin/sh
# Builds HitmanFOVFix.asi (32-bit) with clang + lld. No Windows SDK or CRT needed.
set -e
llvm-dlltool -m i386 -d kernel32.def -l kernel32.lib -k
clang --target=i686-pc-windows-msvc -O2 -msse2 -mfpmath=sse -fno-math-errno -ffreestanding \
      -fno-builtin-memset -fno-stack-protector -fno-asynchronous-unwind-tables -Wall \
      -c HitmanFOVFix.c -o HitmanFOVFix.obj
lld-link /Brepro /dll /nodefaultlib /entry:DllMain /subsystem:windows /safeseh:no /machine:x86 \
         /out:HitmanFOVFix.asi HitmanFOVFix.obj kernel32.lib
