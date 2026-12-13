// LD_PRELOAD allocation tracer (issue #1): records the heap operations of
// the port's own code (the nfsmw executable: loader, HLE, Dynarmic), in order,
// to $ALLOCTRACE, leaving out the PC's GL driver (llvmpipe/LLVM), which the
// Switch doesn't have. The port adds a model of what the Switch's GPU driver
// takes from the same heap through alloctrace_gpu() (textures, buffers).
//
// record (16 bytes): u64 ptr, u32 size, u8 op (1 alloc, 2 free, 5 time mark: ptr = ns),
//                    u8 tag (0 port, 2 GPU model), u8 pad[2]
// Allocations under 256 KiB that are freed again within the last 128 records
// are dropped together with their free.
#include <dlfcn.h>
#include <fcntl.h>
#include <link.h>
#include <pthread.h>
#include <unistd.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <new>

namespace {
struct Rec {
    uint64_t p;
    uint32_t n;
    uint8_t op, tag, pad[2];
};

void* (*r_malloc)(size_t);
void (*r_free)(void*);
void* (*r_calloc)(size_t, size_t);
void* (*r_realloc)(void*, size_t);
void* (*r_memalign)(size_t, size_t);
int (*r_posix_memalign)(void**, size_t, size_t);
void* (*r_aligned_alloc)(size_t, size_t);

constexpr int NBUF = 262144;
pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
int fd = -1;
Rec buf[NBUF];
Rec tmp[NBUF + 1];
int nbuf;
thread_local int busy;
thread_local int new_tag = -1;  // set by operator new for the malloc it calls
char boot[1 << 16];
size_t boot_used;
int initing;
uintptr_t exe_lo = 0, exe_hi = 0;

uint64_t now() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + ts.tv_nsec;
}

int phdr_cb(dl_phdr_info* info, size_t, void*) {
    if (info->dlpi_name && info->dlpi_name[0]) return 0;  // the main program has an empty name
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const auto& ph = info->dlpi_phdr[i];
        if (ph.p_type != PT_LOAD || !(ph.p_flags & PF_X)) continue;
        const uintptr_t lo = info->dlpi_addr + ph.p_vaddr, hi = lo + ph.p_memsz;
        if (!exe_lo || lo < exe_lo) exe_lo = lo;
        if (hi > exe_hi) exe_hi = hi;
    }
    return 1;
}

void init() {
    if (r_malloc || initing) return;
    initing = 1;
    r_malloc = (decltype(r_malloc))dlsym(RTLD_NEXT, "malloc");
    r_free = (decltype(r_free))dlsym(RTLD_NEXT, "free");
    r_calloc = (decltype(r_calloc))dlsym(RTLD_NEXT, "calloc");
    r_realloc = (decltype(r_realloc))dlsym(RTLD_NEXT, "realloc");
    r_memalign = (decltype(r_memalign))dlsym(RTLD_NEXT, "memalign");
    r_posix_memalign = (decltype(r_posix_memalign))dlsym(RTLD_NEXT, "posix_memalign");
    r_aligned_alloc = (decltype(r_aligned_alloc))dlsym(RTLD_NEXT, "aligned_alloc");
    dl_iterate_phdr(phdr_cb, nullptr);
    const char* p = getenv("ALLOCTRACE");
    if (p) fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    initing = 0;
}

void flush_locked(bool all) {
    const int keep = all ? 0 : (nbuf < 128 ? nbuf : 128), out = nbuf - keep;
    int m = 0;
    for (int i = 0; i < out; i++)
        if (buf[i].op) tmp[m++] = buf[i];
    tmp[m] = Rec{now(), 0, 5, 0, {0, 0}};
    m++;
    if (fd >= 0) {
        size_t n = m * sizeof(Rec);
        const char* q = (const char*)tmp;
        while (n) {
            ssize_t w = write(fd, q, n);
            if (w <= 0) break;
            q += w, n -= w;
        }
    }
    memmove(buf, buf + out, keep * sizeof(Rec));
    nbuf = keep;
}

void put(uint64_t p, size_t n, int op, int tag) {
    if (op == 2) {
        const int lim = nbuf > 128 ? nbuf - 128 : 0;
        for (int i = nbuf - 1; i >= lim; i--) {
            if (buf[i].op && buf[i].p == p) {
                if (buf[i].op == 1 && buf[i].n < 262144) {
                    buf[i].op = 0;
                    return;
                }
                break;
            }
        }
    }
    buf[nbuf++] = Rec{p, n > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)n, (uint8_t)op, (uint8_t)tag, {0, 0}};
    if (nbuf == NBUF) flush_locked(false);
}

int tag_of(void* ret) {
    if (new_tag >= 0) return new_tag;
    const uintptr_t a = (uintptr_t)ret;
    return a >= exe_lo && a < exe_hi ? 0 : 1;
}

bool in_boot(void* p) { return (char*)p >= boot && (char*)p < boot + sizeof boot; }

__attribute__((destructor)) void fini() {
    pthread_mutex_lock(&mu);
    flush_locked(true);
    pthread_mutex_unlock(&mu);
}
}  // namespace

// Record only the port's own blocks (tag 0) and frees (any: the replay ignores
// frees of blocks it never saw).
#define TRACED(op_expr, record)                      \
    do {                                             \
        if (fd < 0 || busy) { op_expr; break; }      \
        busy = 1;                                    \
        pthread_mutex_lock(&mu);                     \
        op_expr;                                     \
        record;                                      \
        pthread_mutex_unlock(&mu);                   \
        busy = 0;                                    \
    } while (0)

extern "C" {
__attribute__((noinline)) void* malloc(size_t n) {
    init();
    if (!r_malloc) {
        void* p = boot + boot_used;
        boot_used += (n + 15) & ~size_t(15);
        return p;
    }
    void* p;
    const int tag = tag_of(__builtin_return_address(0));
    TRACED(p = r_malloc(n), if (p && tag == 0) put((uint64_t)p, n, 1, 0));
    return p;
}
__attribute__((noinline)) void free(void* p) {
    if (!p || in_boot(p)) return;
    init();
    TRACED(r_free(p), put((uint64_t)p, 0, 2, 0));
}
__attribute__((noinline)) void* calloc(size_t a, size_t b) {
    init();
    if (!r_calloc) {
        void* p = boot + boot_used;
        boot_used += (a * b + 15) & ~size_t(15);
        memset(p, 0, a * b);
        return p;
    }
    void* p;
    const int tag = tag_of(__builtin_return_address(0));
    TRACED(p = r_calloc(a, b), if (p && tag == 0) put((uint64_t)p, a * b, 1, 0));
    return p;
}
__attribute__((noinline)) void* realloc(void* o, size_t n) {
    init();
    if (in_boot(o)) {
        void* p = malloc(n);
        memcpy(p, o, n);
        return p;
    }
    void* p;
    const int tag = tag_of(__builtin_return_address(0));
    TRACED(p = r_realloc(o, n), {
        if (o && (p || n == 0)) put((uint64_t)o, 0, 2, 0);
        if (p && tag == 0) put((uint64_t)p, n, 1, 0);
    });
    return p;
}
__attribute__((noinline)) void* memalign(size_t al, size_t n) {
    init();
    void* p;
    const int tag = tag_of(__builtin_return_address(0));
    TRACED(p = r_memalign(al, n), if (p && tag == 0) put((uint64_t)p, n, 1, 0));
    return p;
}
__attribute__((noinline)) void* aligned_alloc(size_t al, size_t n) {
    init();
    void* p;
    const int tag = tag_of(__builtin_return_address(0));
    TRACED(p = r_aligned_alloc(al, n), if (p && tag == 0) put((uint64_t)p, n, 1, 0));
    return p;
}
__attribute__((noinline)) int posix_memalign(void** out, size_t al, size_t n) {
    init();
    int rc;
    const int tag = tag_of(__builtin_return_address(0));
    TRACED(rc = r_posix_memalign(out, al, n), if (!rc && tag == 0) put((uint64_t)*out, n, 1, 0));
    return rc;
}

// GL events for the replay's model of the Switch's GPU memory (op 10..19, see gles.cpp gltrace).
void alloctrace_gl(int op, unsigned long long id, unsigned long long size) {
    init();
    if (fd < 0) return;
    busy++;
    pthread_mutex_lock(&mu);
    put(id, size, op, 2);
    pthread_mutex_unlock(&mu);
    busy--;
}
}

// operator new/delete: tag by the caller of operator new.
#define NEW_BODY(n)                                                       \
    {                                                                     \
        const int saved = new_tag;                                        \
        new_tag = tag_of(__builtin_return_address(0));                    \
        void* p = malloc(n);                                              \
        new_tag = saved;                                                  \
        if (!p) throw std::bad_alloc();                                   \
        return p;                                                         \
    }
#define NEW_ALIGNED_BODY(n, al)                                           \
    {                                                                     \
        const int saved = new_tag;                                        \
        new_tag = tag_of(__builtin_return_address(0));                    \
        void* p = memalign((size_t)(al), n);                              \
        new_tag = saved;                                                  \
        if (!p) throw std::bad_alloc();                                   \
        return p;                                                         \
    }
__attribute__((noinline)) void* operator new(size_t n) NEW_BODY(n)
__attribute__((noinline)) void* operator new[](size_t n) NEW_BODY(n)
__attribute__((noinline)) void* operator new(size_t n, const std::nothrow_t&) noexcept {
    const int saved = new_tag;
    new_tag = tag_of(__builtin_return_address(0));
    void* p = malloc(n);
    new_tag = saved;
    return p;
}
__attribute__((noinline)) void* operator new[](size_t n, const std::nothrow_t&) noexcept {
    const int saved = new_tag;
    new_tag = tag_of(__builtin_return_address(0));
    void* p = malloc(n);
    new_tag = saved;
    return p;
}
__attribute__((noinline)) void* operator new(size_t n, std::align_val_t al) NEW_ALIGNED_BODY(n, al)
__attribute__((noinline)) void* operator new[](size_t n, std::align_val_t al) NEW_ALIGNED_BODY(n, al)
void operator delete(void* p) noexcept { free(p); }
void operator delete[](void* p) noexcept { free(p); }
void operator delete(void* p, size_t) noexcept { free(p); }
void operator delete[](void* p, size_t) noexcept { free(p); }
void operator delete(void* p, std::align_val_t) noexcept { free(p); }
void operator delete[](void* p, std::align_val_t) noexcept { free(p); }
void operator delete(void* p, size_t, std::align_val_t) noexcept { free(p); }
void operator delete[](void* p, size_t, std::align_val_t) noexcept { free(p); }
