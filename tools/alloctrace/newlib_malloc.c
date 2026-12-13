// newlib's malloc (devkitPro newlib, newlib/libc/stdlib/_mallocr.c: dlmalloc 2.6)
// compiled for the PC on a fixed fake heap, as libnx sets it up on the Switch:
// no mmap, one heap that grows upwards (sbrk) up to a limit. NEWLIB_MALLOCR is
// the path of _mallocr.c (see build.sh).
#include <stddef.h>
#include <sys/types.h>
static char* g_brk;
static char* g_limit;
void* nl_fake_sbrk(ptrdiff_t incr) {
    if (g_brk + incr > g_limit) return (void*)-1;
    char* o = g_brk;
    g_brk += incr;
    return o;
}
void nl_setup(char* base, char* limit) { g_brk = base; g_limit = limit; }
char* nl_brk(void) { return g_brk; }
void nl_set_limit(char* l) { g_limit = l; }
char* nl_limit(void) { return g_limit; }
#define HAVE_MMAP 0
#define MORECORE nl_fake_sbrk
#define MORECORE_FAILURE -1
#define MORECORE_CLEARS 0
#define malloc_getpagesize 4096
#define malloc nl_malloc
#define free nl_free
#define realloc nl_realloc
#define calloc nl_calloc
#define memalign nl_memalign
#define valloc nl_valloc
#define pvalloc nl_pvalloc
#define cfree nl_cfree
#define mallinfo nl_mallinfo
#define malloc_trim nl_malloc_trim
#define malloc_usable_size nl_malloc_usable_size
#define malloc_stats nl_malloc_stats
#define mallopt nl_mallopt
#include NEWLIB_MALLOCR
