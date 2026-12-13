// Tests for src/core/big_heap.h (the Switch's region for big blocks, issue #1).
// Build and run on a PC:
//   g++ -O2 -std=c++17 -I src tools/tests/big_heap_test.cpp -o /tmp/big_heap_test && /tmp/big_heap_test
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <random>
#include <vector>

#include "core/big_heap.h"

namespace {
int g_failures = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) {                                                      \
            std::printf("FAILED line %d: %s\n", __LINE__, #c);           \
            g_failures++;                                                \
        }                                                                \
    } while (0)

// A pretend newlib below the region: it uses memory up to g_brk.
uintptr_t g_brk = 0, g_limit = 0;
bool lower(uintptr_t a) {
    if (g_brk > a) return false;
    g_limit = a;
    return true;
}
void raise_to(uintptr_t a) { g_limit = a; }

constexpr uintptr_t kBase = 0x10000000, kTop = kBase + (uintptr_t(3) << 30);  // a 3 GiB heap
big_heap::Heap g_heap;  // big: static

void reset(uintptr_t brk) {
    g_brk = brk;
    g_limit = kTop;
    g_heap.init(kTop, lower, raise_to);
}

// Every block inside [bottom, top), page-aligned, no two overlapping, the
// small heap's limit at the bottom of the region.
void check_blocks(const std::map<uintptr_t, size_t>& live) {
    uintptr_t prev_end = 0;
    for (auto& [a, n] : live) {
        CHECK(a % 0x1000 == 0);
        CHECK(a >= g_heap.bottom() && a + n <= g_heap.top());
        CHECK(a >= prev_end);
        CHECK(g_heap.size_of((void*)a) >= n);
        prev_end = a + n;
    }
    CHECK(g_limit == g_heap.bottom());
    CHECK(g_limit >= g_brk);
}

void test_basic() {
    reset(kBase + (64 << 20));
    void* a = g_heap.alloc(58 << 20, 16);
    void* b = g_heap.alloc(64 << 20, 0x1000);
    CHECK(a && b);
    CHECK((uintptr_t)a + (58 << 20) == kTop);  // the first block at the very top
    CHECK((uintptr_t)b + (64 << 20) == (uintptr_t)a);
    CHECK(g_limit == (uintptr_t)b);
    CHECK(g_heap.free(b));
    CHECK(g_limit == (uintptr_t)a);  // the lowest block freed: its memory goes back down
    CHECK(g_heap.free(a));
    CHECK(g_limit == kTop && g_heap.bottom() == kTop);
    CHECK(!g_heap.free(a));  // twice: refused
    CHECK(!g_heap.free((void*)(kTop - 0x1000)));
    // Alignment bigger than a page.
    void* c = g_heap.alloc(3 << 20, 1 << 21);
    CHECK(c && (uintptr_t)c % (1 << 21) == 0);
    g_heap.free(c);
    CHECK(g_heap.alloc(10, 0x3000) == nullptr);  // not a power of two
}

void test_no_room_below() {
    reset(kTop - (100 << 20));          // newlib already uses all but 100 MiB
    CHECK(g_heap.alloc(64 << 20, 16));  // fits
    CHECK(!g_heap.alloc(64 << 20, 16)); // doesn't: would go into newlib's memory
    CHECK(g_heap.stats().failures == 1);
    CHECK(g_limit >= g_brk);
}

// A gap left by freed blocks is reused before the region grows, and freed
// neighbours join up.
void test_reuse_and_join() {
    reset(kBase + (64 << 20));
    void* x = g_heap.alloc(8 << 20, 16);
    void* m1 = g_heap.alloc(58 << 20, 16);
    void* m2 = g_heap.alloc(64 << 20, 16);
    void* y = g_heap.alloc(8 << 20, 16);  // keeps the region from shrinking
    const uintptr_t bottom = g_heap.bottom();
    g_heap.free(m1);
    g_heap.free(m2);
    CHECK(g_heap.stats().largest_free == uintptr_t(122) << 20);
    // A race's textures fill the gap from its top, then go again.
    std::vector<void*> race;
    for (int i = 0; i < 15; i++) race.push_back(g_heap.alloc((5 << 20) + (1 << 18), 16));
    CHECK(g_heap.bottom() == bottom);
    for (void* p : race) g_heap.free(p);
    CHECK(g_heap.stats().largest_free == uintptr_t(122) << 20);
    // Back to the map: both fit where they were.
    void* n1 = g_heap.alloc(58 << 20, 16);
    void* n2 = g_heap.alloc(64 << 20, 16);
    CHECK(n1 && n2 && g_heap.bottom() == bottom);
    g_heap.free(x), g_heap.free(n1), g_heap.free(n2), g_heap.free(y);
    CHECK(g_heap.bottom() == kTop && g_heap.stats().blocks == 0);
}

// Best fit: a small block goes into the smallest gap that holds it, not into
// the big one.
void test_best_fit() {
    reset(kBase);
    void* a = g_heap.alloc(4 << 20, 16);
    void* hole_small = g_heap.alloc(2 << 20, 16);
    void* b = g_heap.alloc(4 << 20, 16);
    void* hole_big = g_heap.alloc(64 << 20, 16);
    void* c = g_heap.alloc(4 << 20, 16);
    g_heap.free(hole_small);
    g_heap.free(hole_big);
    void* p = g_heap.alloc(1 << 20, 16);
    CHECK((uintptr_t)p >= (uintptr_t)b + (4 << 20) && (uintptr_t)p < (uintptr_t)a);  // in the 2 MiB gap
    CHECK(g_heap.stats().largest_free == uintptr_t(64) << 20);
    g_heap.free(p), g_heap.free(a), g_heap.free(b), g_heap.free(c);
    CHECK(g_heap.bottom() == kTop);
}

// Random work, with the small heap growing and shrinking below.
void test_random() {
    std::mt19937_64 rng(12345);
    reset(kBase + (32 << 20));
    std::map<uintptr_t, size_t> live;
    std::vector<uintptr_t> order;
    for (int step = 0; step < 200000; step++) {
        const int r = (int)(rng() % 100);
        if (r < 50 || live.empty()) {
            size_t n = (rng() % 4 == 0) ? (size_t)(rng() % (70u << 20)) + (1u << 20) : (size_t)(rng() % (6u << 20)) + (1u << 20);
            const size_t align = (rng() % 8 == 0) ? (size_t(1) << (12 + rng() % 10)) : 16;
            void* p = g_heap.alloc(n, align);
            if (p) {
                CHECK((uintptr_t)p % std::max<size_t>(align, 0x1000) == 0);
                CHECK(!live.count((uintptr_t)p));
                live[(uintptr_t)p] = n;
                order.push_back((uintptr_t)p);
            }
        } else if (r < 95) {
            const size_t i = rng() % order.size();
            const uintptr_t a = order[i];
            order[i] = order.back();
            order.pop_back();
            CHECK(g_heap.free((void*)a));
            live.erase(a);
        } else {
            // newlib grows (when it can) or shrinks
            if (rng() % 2) {
                const uintptr_t want = g_brk + (rng() % (64u << 20));
                if (want <= g_limit) g_brk = want;
            } else if (g_brk > kBase + (1 << 20)) {
                g_brk -= std::min<uintptr_t>(g_brk - kBase, rng() % (64u << 20));
            }
        }
        if (step % 997 == 0) check_blocks(live);
        if (live.size() > 300) {  // keep it around the size of the real one
            for (int k = 0; k < 100; k++) {
                const uintptr_t a = order.back();
                order.pop_back();
                g_heap.free((void*)a);
                live.erase(a);
            }
        }
    }
    check_blocks(live);
    uint64_t sum = 0;
    for (auto& [a, n] : live) sum += (n + 0xFFF) & ~uint64_t(0xFFF);
    CHECK(g_heap.stats().in_use == sum);
    CHECK(g_heap.stats().blocks == live.size());
    for (auto& [a, n] : live) g_heap.free((void*)a);
    CHECK(g_heap.bottom() == kTop && g_heap.stats().blocks == 0 && g_limit == kTop);
}
}  // namespace

int main() {
    test_basic();
    test_no_room_below();
    test_reuse_and_join();
    test_best_fit();
    test_random();
    std::printf(g_failures ? "%d check(s) FAILED\n" : "big_heap: all tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
