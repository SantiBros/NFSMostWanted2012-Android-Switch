// newlib's malloc (see ../newlib_malloc.c) with its lock and sbrk wired as on the Switch (libsysbase):
// sbrk grows up to fake_heap_end, read on every call.
#include <stddef.h>
#include <sys/types.h>
struct _reent;
extern char* fake_heap_start;
extern char* fake_heap_end;
void __malloc_lock(struct _reent*);
void __malloc_unlock(struct _reent*);
void* _sbrk_r(struct _reent* r, ptrdiff_t incr) {
    static char* heap_end;
    (void)r;
    if (!heap_end) heap_end = fake_heap_start;
    if (heap_end + incr > fake_heap_end) return (void*)-1;
    char* prev = heap_end;
    heap_end += incr;
    return prev;
}
static void* sbrk0(ptrdiff_t incr) { return _sbrk_r(0, incr); }
#define HAVE_MMAP 0
#define MORECORE sbrk0
#define MORECORE_FAILURE -1
#define MORECORE_CLEARS 0
#define MALLOC_LOCK __malloc_lock(0)
#define MALLOC_UNLOCK __malloc_unlock(0)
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
