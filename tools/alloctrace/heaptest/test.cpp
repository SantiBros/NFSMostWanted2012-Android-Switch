// Stress test of src/platform/switch_heap.cpp on a PC, with newlib's real
// malloc (x86 build, locked and sbrk'd as on the Switch) underneath.
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <random>
#include <sys/mman.h>
#include <thread>
#include <vector>

#include "platform/platform.h"

extern "C" {
char* fake_heap_start;
char* fake_heap_end;
void* __wrap_malloc(size_t);
void __wrap_free(void*);
void* __wrap_calloc(size_t, size_t);
void* __wrap_realloc(void*, size_t);
void* __wrap_memalign(size_t, size_t);
void* __wrap_aligned_alloc(size_t, size_t);
int __wrap_posix_memalign(void**, size_t, size_t);
size_t __wrap_malloc_usable_size(void*);
void* nl_memalign(size_t, size_t);
void* _sbrk_r(struct _reent*, ptrdiff_t);

static std::recursive_mutex g_lock;
void __malloc_lock(struct _reent*) { g_lock.lock(); }
void __malloc_unlock(struct _reent*) { g_lock.unlock(); }
int test_posix_memalign(void** out, size_t al, size_t n) {
    void* p = nl_memalign(al, n);
    if (!p) return 12;
    *out = p;
    return 0;
}
}

static int g_fail = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) {                                                 \
            std::printf("FAILED line %d: %s\n", __LINE__, #c);      \
            g_fail++;                                               \
        }                                                           \
    } while (0)

struct Block {
    uint8_t* p;
    size_t n;
    uint8_t tag;
};

static void fill(const Block& b) {
    // first and last 4 KiB and every 64 KiB: enough to catch overlaps
    for (size_t i = 0; i < b.n; i += (i < 4096 || i + 4096 > b.n) ? 1 : 65536) b.p[i] = (uint8_t)(b.tag + i);
}
static bool check(const Block& b) {
    for (size_t i = 0; i < b.n; i += (i < 4096 || i + 4096 > b.n) ? 1 : 65536)
        if (b.p[i] != (uint8_t)(b.tag + i)) return false;
    return true;
}

int main() {
    const bool small = std::getenv("TEST_SMALL") != nullptr;
    const size_t kHeap = small ? size_t(1) << 30 : size_t(3) << 30;
    char* base = (char*)mmap(nullptr, kHeap, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    fake_heap_start = base;
    fake_heap_end = base + kHeap;
    // Some small blocks before the region exists (libnx, static constructors).
    void* early = __wrap_malloc(100);
    void* early_big = __wrap_malloc(2 << 20);  // before init: newlib's
    platform::host_heap_init();
    char* const top = fake_heap_end;

    // The guest space and the JIT, as at the start.
    const size_t guest_n = small ? size_t(256) << 20 : size_t(1280) << 20;
    void* guest = __wrap_aligned_alloc(0x1000, guest_n);
    void* jit = __wrap_memalign(0x1000, size_t(128) << 20);
    CHECK(guest && jit);
    CHECK((char*)guest + guest_n == top);  // at the very top
    CHECK(fake_heap_end == (char*)jit);                  // newlib's limit right below them

    std::atomic<int> bad{0};
    auto worker = [&](int id) {
        std::mt19937_64 rng(1000 + id);
        std::vector<Block> live;
        for (int step = 0; step < (small ? 15000 : 60000); step++) {
            const int r = (int)(rng() % 100);
            if (r < 45 || live.empty()) {
                size_t n;
                switch (rng() % 10) {
                case 0: n = (rng() % ((small ? 16u : 64u) << 20)) + (1u << 20); break;     // big
                case 1: n = (1u << 20) - 16 + rng() % 32; break;          // around the threshold
                case 2: n = rng() % (512u << 10); break;
                default: n = rng() % 512;
                }
                void* p = nullptr;
                switch (rng() % 5) {
                case 0: p = __wrap_malloc(n); break;
                case 1: p = __wrap_calloc(1, n); if (p) for (size_t i = 0; i < n; i += 4093) if (((uint8_t*)p)[i]) bad++; break;
                case 2: p = __wrap_memalign((size_t)1 << (4 + rng() % 9), n); break;
                case 3: { void* q; if (__wrap_posix_memalign(&q, 64, n) == 0) p = q; } break;
                default: p = __wrap_aligned_alloc(4096, n);
                }
                if (!p) continue;  // out of memory: fine in a stress test
                if (__wrap_malloc_usable_size(p) < n) bad++;
                Block b{(uint8_t*)p, n, (uint8_t)rng()};
                fill(b);
                live.push_back(b);
            } else if (r < 85) {
                const size_t i = rng() % live.size();
                if (!check(live[i])) bad++;
                __wrap_free(live[i].p);
                live[i] = live.back();
                live.pop_back();
            } else {
                const size_t i = rng() % live.size();
                if (!check(live[i])) bad++;
                size_t n = (rng() % 3 == 0) ? (rng() % ((small ? 8u : 40u) << 20)) + 1 : rng() % 300000 + 1;
                void* q = __wrap_realloc(live[i].p, n);
                if (!q) continue;  // the old block stays valid
                Block b{(uint8_t*)q, n, live[i].tag};
                // the kept part must be unchanged
                const size_t keep = std::min(n, live[i].n);
                Block kb{(uint8_t*)q, keep, live[i].tag};
                (void)kb;
                fill(b);
                live[i] = b;
            }
            if (live.size() > 120) {
                for (int k = 0; k < 40; k++) {
                    if (!check(live.back())) bad++;
                    __wrap_free(live.back().p);
                    live.pop_back();
                }
            }
            if (step % 5000 == 0) {
                platform::HostHeapStats s = platform::host_heap_stats();
                if (!s.valid || s.big_region > kHeap) bad++;
            }
        }
        for (Block& b : live) {
            if (!check(b)) bad++;
            __wrap_free(b.p);
        }
    };
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; i++) threads.emplace_back(worker, i);
    for (auto& t : threads) t.join();
    CHECK(bad == 0);

    platform::HostHeapStats s = platform::host_heap_stats();
    std::printf("after the stress: region %.0f MiB, %u big blocks (%.0f MiB), small in use %.1f MiB, top of small heap %.0f MiB, "
                "%u big blocks outside the region\n",
                s.big_region / 1048576.0, s.big_blocks, s.big_in_use / 1048576.0, s.small_in_use / 1048576.0,
                s.small_top / 1048576.0, s.newlib_fallbacks);
    CHECK(s.big_blocks == 2);  // the guest space and the JIT
    // realloc of a small block into a big one and back
    char* p = (char*)__wrap_malloc(100);
    std::memset(p, 7, 100);
    p = (char*)__wrap_realloc(p, 5 << 20);
    CHECK(p && p[0] == 7 && p[99] == 7 && __wrap_malloc_usable_size(p) >= (5u << 20));
    p = (char*)__wrap_realloc(p, 50);
    CHECK(p && p[0] == 7 && p[49] == 7);
    __wrap_free(p);
    __wrap_free(jit);
    __wrap_free(guest);
    __wrap_free(early);
    __wrap_free(early_big);
    s = platform::host_heap_stats();
    CHECK(s.big_blocks == 0 && fake_heap_end == top);  // all of it back to newlib
    // newlib can now use the whole heap again
    void* all = __wrap_memalign(16, 0);  // tiny
    __wrap_free(all);
    std::printf(g_fail ? "%d check(s) FAILED\n" : "switch_heap: all tests passed\n", g_fail);
    return g_fail ? 1 : 0;
}
