# Allocation trace and replay (issue #1)

Tools that rebuild the Switch's heap from a session on a Linux PC, to see how the port's own
memory (newlib's malloc, the GPU driver's buffers) behaves over a long session without a console.
The findings are in [docs/TECHNICAL.md](../../docs/TECHNICAL.md), "The port's own heap".

- `trace.cpp`: an `LD_PRELOAD` library that writes every `malloc`/`free` made by the port's own
  code (the `nfsmw` executable: loader, HLE, Dynarmic; the PC's GL driver is left out) to the
  file named by `ALLOCTRACE`, in order. With `NFSMW_GPU_MODEL=1` the port adds the GL calls that
  make the Switch's GPU driver allocate (texture images and uploads, renderbuffers, buffers).
- `replay.cpp`: plays a trace back through newlib's own malloc on a heap of a given size, with a
  model of Mesa's nouveau driver for the GL calls, and with what the Switch build has and the PC
  trace doesn't (guest space, JIT code memory, the window's buffers). Modes: `cur` (0.3.2:
  everything in newlib), `fix` (0.4.0: big blocks in their own region, the OBB cache in one
  block), `big` and `slab` (each half alone).
- `heaptest/`: a four-thread stress test of `src/platform/switch_heap.cpp` running on newlib's
  malloc.

## Build

```sh
git clone --depth 1 https://github.com/devkitPro/newlib /tmp/newlib
NEWLIB=/tmp/newlib ./build.sh          # everything lands in ./build
./build/heaptest && ./build/big_heap_test
```

## A session

```sh
# 0.3.2's OBB cache (every block on its own) so that "cur" replays what 0.3.2 did
NFSMW_OBB_NO_POOL=1 NFSMW_GPU_MODEL=1 ALLOCTRACE=/tmp/trace_1080.bin \
  LD_PRELOAD=$PWD/build/trace.so ../../build/nfsmw --width 1920 --height 1080
# then: heap size in MiB, mode, options
./build/replay /tmp/trace_1080.bin 3100 cur jits=10
./build/replay /tmp/trace_1080.bin 3100 fix jits=10
```

The replay prints the heap at each visit to the map (when the map's biggest atlas is made) and
every allocation that failed. Options: `guest=1280` (MiB), `jits=9` (JITs of other guest threads,
32 MiB each), `etc1=1` (8 if the driver unpacked ETC1 textures), `screen=1080|720`,
`thresh_kib=1024` (the region's threshold), `report=30` (seconds between progress lines).
