#!/bin/sh
# Builds the allocation tools of issue #1 on a Linux PC (see README.md).
# NEWLIB: a checkout of devkitPro's newlib (git clone https://github.com/devkitPro/newlib).
set -e
cd "$(dirname "$0")"
NEWLIB=${NEWLIB:?set NEWLIB to a checkout of https://github.com/devkitPro/newlib}
SRC=../../src
OUT=${OUT:-build}
mkdir -p "$OUT"
MALLOCR="-DNEWLIB_MALLOCR=\"$NEWLIB/newlib/libc/stdlib/_mallocr.c\" -Iinc"
# the tracer (LD_PRELOAD)
g++ -O2 -std=c++17 -shared -fPIC -o "$OUT/trace.so" trace.cpp -ldl -lpthread
# the replay: newlib's malloc on a fake Switch heap
gcc -O2 $MALLOCR -c newlib_malloc.c -o "$OUT/newlib_malloc.o"
g++ -O2 -std=c++17 -I$SRC -o "$OUT/replay" replay.cpp "$OUT/newlib_malloc.o"
# the stress test of src/platform/switch_heap.cpp on newlib's malloc
DEFS="-D__SWITCH__ -Iheaptest/shim -I$SRC -D__real_malloc=nl_malloc -D__real_free=nl_free -D__real_calloc=nl_calloc \
 -D__real_realloc=nl_realloc -D__real_memalign=nl_memalign -D__real_aligned_alloc=nl_memalign \
 -D__real_posix_memalign=test_posix_memalign -D__real_malloc_usable_size=nl_malloc_usable_size"
gcc -O2 $MALLOCR -c heaptest/newlib_malloc_locked.c -o "$OUT/newlib_malloc_locked.o"
g++ -O1 -g -std=c++17 $DEFS -c $SRC/platform/switch_heap.cpp -o "$OUT/switch_heap.o"
g++ -O1 -g -std=c++17 -I$SRC -c heaptest/test.cpp -o "$OUT/heaptest.o"
g++ -o "$OUT/heaptest" "$OUT/heaptest.o" "$OUT/switch_heap.o" "$OUT/newlib_malloc_locked.o" -lpthread
# the region's own tests
g++ -O2 -std=c++17 -I$SRC ../tests/big_heap_test.cpp -o "$OUT/big_heap_test"
echo "built in $OUT: trace.so replay heaptest big_heap_test"
