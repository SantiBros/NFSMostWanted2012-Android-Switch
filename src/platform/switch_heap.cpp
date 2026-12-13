// Switch only: blocks of 1 MiB and more of the port's own memory get their own
// region at the top of the heap (issue #1; the why is in core/big_heap.h).
//
// The link wraps malloc, free, calloc, realloc, memalign, aligned_alloc,
// posix_memalign and malloc_usable_size (CMakeLists.txt: -Wl,--wrap=...), so
// every caller in the program goes through here: the port, Dynarmic, the C++
// library's operator new, Mesa, libdrm_nouveau (the GPU's memory) and libnx
// (the JIT's code memory). Small blocks go on to newlib as before. newlib's own
// internal calls (_malloc_r and friends: stdio buffers, strdup) never see a big
// block: nothing in the program hands newlib a block to free or resize.
#if defined(__SWITCH__)

#include <malloc.h>
#include <reent.h>
#include <switch.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "core/big_heap.h"
#include "platform/platform.h"

extern "C" {
extern char* fake_heap_start;
extern char* fake_heap_end;
void __malloc_lock(struct _reent*);
void __malloc_unlock(struct _reent*);
void* _sbrk_r(struct _reent*, ptrdiff_t);
void* __real_malloc(size_t);
void __real_free(void*);
void* __real_calloc(size_t, size_t);
void* __real_realloc(void*, size_t);
void* __real_memalign(size_t, size_t);
void* __real_aligned_alloc(size_t, size_t);
int __real_posix_memalign(void**, size_t, size_t);
size_t __real_malloc_usable_size(void*);
}

namespace {

constexpr size_t kBig = 1u << 20;

big_heap::Heap g_heap;
bool g_on = false;
uint64_t g_failed_bytes = 0;  // the last big request that did not fit anywhere
uint32_t g_newlib_fallbacks = 0;

// newlib's malloc lock is recursive: the wrappers take it around the region's
// bookkeeping and newlib takes it again inside.
struct Lock {
    Lock() { __malloc_lock(_REENT); }
    ~Lock() { __malloc_unlock(_REENT); }
};

bool lower_limit(uintptr_t a) {
    // newlib's heap grows up to fake_heap_end (its sbrk checks it on every
    // call): the region may only start above what newlib already uses.
    const uintptr_t brk = (uintptr_t)_sbrk_r(_REENT, 0);
    if (brk == (uintptr_t)-1 || brk > a) return false;
    fake_heap_end = (char*)a;
    return true;
}
void raise_limit(uintptr_t a) { fake_heap_end = (char*)a; }

void* big_alloc(size_t n, size_t align) {
    Lock lk;
    return g_heap.alloc(n, align);
}

bool is_big(void* p) {
    if (!g_on || !p) return false;
    Lock lk;
    return g_heap.contains(p);
}

}  // namespace

namespace platform {

void host_heap_init() {
    Lock lk;
    if (g_on || !fake_heap_end) return;
    g_heap.init((uintptr_t)fake_heap_end, lower_limit, raise_limit);
    g_on = true;
}

HostHeapStats host_heap_stats() {
    HostHeapStats s{};
    s.valid = true;
    struct mallinfo mi = mallinfo();  // takes the lock itself
    Lock lk;
    s.small_in_use = (u64)mi.uordblks;
    s.small_free = (u64)mi.fordblks;
    const uintptr_t brk = (uintptr_t)_sbrk_r(_REENT, 0);
    s.small_top = brk - (uintptr_t)fake_heap_start;
    s.between = (uintptr_t)fake_heap_end > brk ? (uintptr_t)fake_heap_end - brk : 0;
    s.total = (g_on ? g_heap.top() : (uintptr_t)fake_heap_end) - (uintptr_t)fake_heap_start;
    if (g_on) {
        const big_heap::Stats b = g_heap.stats();
        s.big_region = b.region;
        s.big_in_use = b.in_use;
        s.big_blocks = b.blocks;
        s.big_largest_gap = b.largest_free;
        s.big_failures = b.failures;
    }
    s.newlib_fallbacks = g_newlib_fallbacks;
    s.last_failed = g_failed_bytes;
    return s;
}

}  // namespace platform

extern "C" {

// A big block that fits nowhere in the region (it would have to reach down
// into what newlib uses) gets one more chance from newlib's free space.
static void* big_or_newlib(size_t n, size_t align) {
    if (void* p = big_alloc(n, align)) return p;
    void* p = align > 16 ? __real_memalign(align, n) : __real_malloc(n);
    Lock lk;
    if (p) g_newlib_fallbacks++;
    else g_failed_bytes = n;
    return p;
}

void* __wrap_malloc(size_t n) {
    if (g_on && n >= kBig) return big_or_newlib(n, 16);
    return __real_malloc(n);
}

void __wrap_free(void* p) {
    if (!p) return;
    if (g_on) {
        Lock lk;
        if (g_heap.contains(p)) {
            g_heap.free(p);
            return;
        }
    }
    __real_free(p);
}

void* __wrap_calloc(size_t a, size_t b) {
    if (b && a > SIZE_MAX / b) {
        errno = ENOMEM;
        return nullptr;
    }
    const size_t n = a * b;
    if (g_on && n >= kBig) {
        void* p = big_or_newlib(n, 16);
        if (p) std::memset(p, 0, n);
        return p;
    }
    return __real_calloc(a, b);
}

// newlib's malloc_usable_size reads the next block's header without the lock
// (harmless for its value, but other threads are writing it): take the lock.
static size_t newlib_usable_size(void* p) {
    Lock lk;
    return __real_malloc_usable_size(p);
}

size_t __wrap_malloc_usable_size(void* p) {
    if (is_big(p)) {
        Lock lk;
        return g_heap.size_of(p);
    }
    return newlib_usable_size(p);
}

void* __wrap_realloc(void* p, size_t n) {
    if (!p) return __wrap_malloc(n);
    if (n == 0) {
        __wrap_free(p);
        return nullptr;
    }
    if (is_big(p)) {
        size_t old;
        {
            Lock lk;
            old = g_heap.size_of(p);
        }
        if (n <= old && n >= kBig && n > old / 2) return p;  // shrinking a little: keep it where it is
        void* q = __wrap_malloc(n);
        if (!q) return nullptr;
        std::memcpy(q, p, n < old ? n : old);
        __wrap_free(p);
        return q;
    }
    if (g_on && n >= kBig) {
        if (void* q = big_alloc(n, 16)) {
            const size_t old = newlib_usable_size(p);
            std::memcpy(q, p, n < old ? n : old);
            __real_free(p);
            return q;
        }
    }
    return __real_realloc(p, n);
}

void* __wrap_memalign(size_t align, size_t n) {
    if (g_on && n >= kBig) return big_or_newlib(n, align);
    return __real_memalign(align, n);
}

void* __wrap_aligned_alloc(size_t align, size_t n) {
    if (g_on && n >= kBig) return big_or_newlib(n, align);
    return __real_aligned_alloc(align, n);
}

int __wrap_posix_memalign(void** out, size_t align, size_t n) {
    if (g_on && n >= kBig) {
        if (align < sizeof(void*) || (align & (align - 1))) return EINVAL;
        void* p = big_or_newlib(n, align);
        if (!p) return ENOMEM;
        *out = p;
        return 0;
    }
    return __real_posix_memalign(out, align, n);
}

}  // extern "C"

#endif  // __SWITCH__
