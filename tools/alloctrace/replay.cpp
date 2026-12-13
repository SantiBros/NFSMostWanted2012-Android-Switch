// Rebuilds the Switch's heap from a PC trace (tools/alloctrace/trace.cpp): the
// port's own allocations as they happened, plus a model of what Mesa's
// nouveau driver on the Switch takes from the same heap for the GL calls the
// game made (one memalign'd buffer per texture with its mipmaps, one per
// upload until the frame is done, per renderbuffer and per buffer), plus what
// the Switch build has that the PC one doesn't (the guest space, the JIT
// caches, the window's buffers). All of it through newlib's own malloc on a
// fixed heap, as libnx sets it up.
//
// usage: replay TRACE HEAP_MIB MODE [key=value...]
//   MODE: cur (as 0.3.2), fix (big blocks in their own region + OBB cache in one block),
//         big (big blocks only), slab (OBB cache block only)
//   keys: guest=1280 jit=128+N*32 (jits=N, default 9) etc1=1 (8: driver unpacks ETC1)
//         screen=1080|720 thresh_kib=1024 report=30 visit_mib (size of the map's atlas)
#include <sys/mman.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/big_heap.h"

extern "C" {
void* nl_malloc(size_t);
void nl_free(void*);
void* nl_memalign(size_t, size_t);
size_t nl_malloc_usable_size(void*);
void nl_setup(char*, char*);
char* nl_brk();
void nl_set_limit(char*);
char* nl_limit();
}

struct Rec {
    uint64_t p;
    uint32_t n;
    uint8_t op, tag, pad[2];
};

static big_heap::Heap g_big;
static bool lower_cb(uintptr_t a) {
    if ((uintptr_t)nl_brk() > a) return false;
    nl_set_limit((char*)a);
    return true;
}
static void raise_cb(uintptr_t a) { nl_set_limit((char*)a); }

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage\n");
        return 1;
    }
    const char* path = argv[1];
    const uint64_t heap = std::strtoull(argv[2], 0, 10) << 20;
    const std::string mode = argv[3];
    uint64_t guest_mib = 1280, jits = 9, etc1 = 1, screen = 1080, thresh_kib = 1024, report_s = 30, verbose = 0, visit_mib = 0;
    for (int i = 4; i < argc; i++) {
        std::string a = argv[i];
        auto eq = a.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = a.substr(0, eq);
        const uint64_t v = std::strtoull(a.c_str() + eq + 1, 0, 10);
        if (k == "guest") guest_mib = v;
        else if (k == "jits") jits = v;
        else if (k == "etc1") etc1 = v;
        else if (k == "screen") screen = v;
        else if (k == "thresh_kib") thresh_kib = v;
        else if (k == "report") report_s = v;
        else if (k == "verbose") verbose = v;
        else if (k == "visit_mib") visit_mib = v;
    }
    const bool use_big = mode == "fix" || mode == "big";
    const bool use_slab = mode == "fix" || mode == "slab";
    const uint64_t thresh = thresh_kib << 10;

    char* base = (char*)mmap(nullptr, heap, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (base == MAP_FAILED) return 2;
    nl_setup(base, base + heap);
    if (use_big) g_big.init((uintptr_t)(base + heap), lower_cb, raise_cb);

    uint64_t in_use = 0, gpu_in_use = 0, peak = 0, fails = 0, gpu_fails = 0;
    double t_now = 0, first_fail_s = -1;
    std::unordered_map<void*, uint64_t> sizes;
    auto do_alloc = [&](size_t n, size_t align) -> void* {
        void* p;
        if (use_big && n >= thresh) p = g_big.alloc(n, align);
        else p = align > 16 ? nl_memalign(align, n) : nl_malloc(n);
        if (p) {
            in_use += n;
            peak = std::max(peak, in_use);
            sizes[p] = n;
        }
        return p;
    };
    auto do_free = [&](void* p) {
        auto it = sizes.find(p);
        if (it != sizes.end()) {
            in_use -= it->second;
            sizes.erase(it);
        }
        if (use_big && g_big.contains(p)) g_big.free(p);
        else nl_free(p);
    };
    auto largest_newlib_gap = [&]() {
        std::vector<std::pair<uintptr_t, uintptr_t>> v;
        v.reserve(sizes.size());
        for (auto& [p, n] : sizes) {
            if (use_big && g_big.contains(p)) continue;
            const uintptr_t a = (uintptr_t)p;
            v.push_back({a - 16, a + nl_malloc_usable_size(p)});
        }
        std::sort(v.begin(), v.end());
        uintptr_t prev = (uintptr_t)base, best = 0;
        for (auto& [a, b] : v) {
            if (a > prev) best = std::max(best, a - prev);
            prev = std::max(prev, b);
        }
        return std::max(best, (uintptr_t)nl_limit() - prev);
    };
    auto report = [&](const char* tag) {
        std::printf("%s t=%6.1fs in use %5.0f MiB (GPU %4.0f) | newlib heap top %5.0f of %5.0f MiB, largest free %5.0f MiB",
                    tag, t_now, in_use / 1048576.0, gpu_in_use / 1048576.0, (nl_brk() - base) / 1048576.0,
                    (nl_limit() - base) / 1048576.0, largest_newlib_gap() / 1048576.0);
        if (use_big) {
            const big_heap::Stats bs = g_big.stats();
            std::printf(" | big blocks: region %5.0f MiB, %5.0f in use, largest gap %4.0f MiB", bs.region / 1048576.0,
                        bs.in_use / 1048576.0, bs.largest_free / 1048576.0);
        }
        std::printf("\n");
    };
    auto fail = [&](const char* what, uint64_t n) {
        fails++;
        if (first_fail_s < 0) first_fail_s = t_now;
        if (fails <= 3 || verbose) {
            std::printf("FAILED: %s of %.2f MiB\n", what, n / 1048576.0);
            report("!!");
        }
    };

    // ---- what the Switch build has and the PC trace doesn't ----
    std::vector<void*> fixed;
    auto fixed_alloc = [&](uint64_t n) {
        void* p = do_alloc(n, 0x1000);
        if (!p) {
            std::printf("startup allocation of %.0f MiB failed\n", n / 1048576.0);
            std::exit(3);
        }
        fixed.push_back(p);
    };
    fixed_alloc(8 << 20);                 // libnx nv transfer memory
    fixed_alloc(guest_mib << 20);         // the game's address space
    fixed_alloc(128 << 20);               // main thread's JIT code cache
    const uint64_t px = screen == 720 ? 1280 * 720 : 1920 * 1080;
    for (int i = 0; i < 4; i++) fixed_alloc(px * 4);  // window: 3 colour buffers + depth/stencil
    fixed_alloc(16 << 20);                // driver: pushbuffers, shader code, local memory
    char *slab_lo = nullptr, *slab_hi = nullptr;
    std::vector<void*> slab_free;
    const uint32_t kSlot = 131072;
    if (use_slab) {
        slab_lo = (char*)do_alloc(1040ull * kSlot, 0x1000);  // 1024 + 16 slots, as file_cache.cpp
        slab_hi = slab_lo + 1040ull * kSlot;
        for (int i = 1039; i >= 0; i--) slab_free.push_back(slab_lo + (size_t)i * kSlot);
    }
    std::vector<void*> jit_blocks;  // other guest threads' JITs, made as the game starts its threads
    for (uint64_t i = 0; i < jits; i++) fixed_alloc(32 << 20);

    // ---- GPU model ----
    struct Tex {
        void* bo = nullptr;
        uint64_t size = 0, level0 = 0;
        bool mips = false, min_mip = true;  // GL's default min filter uses mipmaps
    };
    std::unordered_map<uint64_t, Tex> tex;
    std::unordered_map<uint64_t, std::pair<void*, uint64_t>> rbs, bufs;
    std::vector<std::pair<void*, uint64_t>> staging;
    auto page = [](uint64_t n) { return (n + 0xFFF) & ~uint64_t(0xFFF); };
    auto gpu_alloc = [&](uint64_t n, const char* what) -> void* {
        n = page(n ? n : 1);
        void* p = do_alloc(n, 0x1000);
        if (!p) {
            gpu_fails++;
            fail(what, n);
            return nullptr;
        }
        gpu_in_use += n;
        return p;
    };
    auto gpu_free = [&](void* p, uint64_t n) {
        if (!p) return;
        gpu_in_use -= page(n ? n : 1);
        do_free(p);
    };
    auto tex_alloc = [&](Tex& t, bool mips) {
        gpu_free(t.bo, t.size);
        t.mips = mips;
        t.size = mips ? t.level0 * 4 / 3 : t.level0;
        t.bo = gpu_alloc(t.size, mips ? "texture (with mipmaps)" : "texture");
        if (!t.bo) t.size = 0;
    };

    FILE* f = std::fopen(path, "rb");
    if (!f) return 4;
    std::unordered_map<uint64_t, std::pair<void*, uint32_t>> live;
    live.reserve(1 << 22);
    std::vector<Rec> buf(1 << 20);
    uint64_t t0 = 0, events = 0, slab_overflow = 0;
    double next_report = 0;
    size_t got;
    while ((got = std::fread(buf.data(), sizeof(Rec), buf.size(), f)) > 0) {
        for (size_t i = 0; i < got; i++) {
            const Rec& r = buf[i];
            switch (r.op) {
            case 5:
                if (!t0) t0 = r.p;
                t_now = (r.p - t0) / 1e9;
                if (t_now >= next_report) {
                    report("  ");
                    next_report = t_now + report_s;
                }
                break;
            case 1: {
                events++;
                void* p;
                if (use_slab && r.n == kSlot && !slab_free.empty()) {
                    p = slab_free.back();
                    slab_free.pop_back();
                    in_use += kSlot;
                } else {
                    if (use_slab && r.n == kSlot) slab_overflow++;
                    p = do_alloc(r.n, 16);
                    if (!p) fail("port block", r.n);
                }
                live[r.p] = {p, r.n};
                break;
            }
            case 2: {
                events++;
                auto it = live.find(r.p);
                if (it == live.end()) break;  // not one of the port's blocks, or made before the trace
                void* p = it->second.first;
                if (p) {
                    if (use_slab && (char*)p >= slab_lo && (char*)p < slab_hi) {
                        slab_free.push_back(p);
                        in_use -= kSlot;
                    } else {
                        do_free(p);
                    }
                }
                live.erase(it);
                break;
            }
            case 10: {  // tex image: p = tex | level << 32 | flags << 40 (1 data, 4 ETC1)
                const uint64_t id = r.p & 0xFFFFFFFFu, level = (r.p >> 32) & 0xFF, flags = r.p >> 40;
                uint64_t bytes = r.n * ((flags & 4) ? etc1 : 1);
                Tex& t = tex[id];
                // The map's biggest atlas made: a visit to the map (63.9 MiB docked, 16 MiB handheld).
                if (level == 0 && bytes >= ((visit_mib ? visit_mib : screen == 720 ? 15 : 60) << 20) && (flags & 1)) {
                    static int visit = 0;
                    char tag[32];
                    std::snprintf(tag, sizeof tag, "map%-2d", ++visit);
                    report(tag);
                }
                if (level == 0) {
                    if (!t.bo || t.level0 != bytes) {
                        t.level0 = bytes;
                        tex_alloc(t, t.min_mip);
                    }
                } else if (!t.mips && t.level0) {
                    tex_alloc(t, true);  // the driver remakes it with room for the mipmaps
                }
                if (flags & 1) {
                    if (void* s = gpu_alloc(bytes, "upload buffer")) staging.push_back({s, bytes});
                }
                break;
            }
            case 11:  // tex sub image upload
                if (void* s = gpu_alloc(r.n, "upload buffer")) staging.push_back({s, r.n});
                break;
            case 12: {
                auto it = tex.find(r.p);
                if (it != tex.end()) {
                    gpu_free(it->second.bo, it->second.size);
                    tex.erase(it);
                }
                break;
            }
            case 13: {
                auto it = tex.find(r.p);
                if (it != tex.end() && !it->second.mips && it->second.level0) tex_alloc(it->second, true);
                break;
            }
            case 14: {
                auto& e = rbs[r.p];
                gpu_free(e.first, e.second);
                e = {gpu_alloc(r.n, "renderbuffer"), r.n};
                break;
            }
            case 15: {
                auto it = rbs.find(r.p);
                if (it != rbs.end()) {
                    gpu_free(it->second.first, it->second.second);
                    rbs.erase(it);
                }
                break;
            }
            case 16: {
                auto& e = bufs[r.p];
                if (e.first && e.second == r.n) break;
                gpu_free(e.first, e.second);
                e = {gpu_alloc(r.n, "buffer"), r.n};
                break;
            }
            case 17: {
                auto it = bufs.find(r.p);
                if (it != bufs.end()) {
                    gpu_free(it->second.first, it->second.second);
                    bufs.erase(it);
                }
                break;
            }
            case 18:  // frame done: the upload buffers' fences have passed
                for (auto& [p, n] : staging) gpu_free(p, n);
                staging.clear();
                break;
            case 19:
                tex[r.p & 0xFFFFFFFFu].min_mip = (r.p >> 32) & 1;
                break;
            }
        }
    }
    report("END");
    std::printf("RESULT %s heap %llu MiB screen %llu: peak in use %.0f MiB, %llu failed allocations (%llu GPU)",
                mode.c_str(), (unsigned long long)(heap >> 20), (unsigned long long)screen, peak / 1048576.0,
                (unsigned long long)fails, (unsigned long long)gpu_fails);
    if (fails) std::printf(", first at %.1fs", first_fail_s);
    if (slab_overflow) std::printf(", %llu cache blocks outside the slab", (unsigned long long)slab_overflow);
    std::printf("\n");
    return 0;
}
