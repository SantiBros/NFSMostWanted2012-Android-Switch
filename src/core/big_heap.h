// Big blocks of the port's own (host) memory, kept apart from small ones.
//
// On the Switch the C library's malloc (newlib) has no mmap: libnx hands it one
// fixed heap and it grows upwards through it (sbrk). The GPU driver (Mesa
// through libdrm_nouveau) takes the memory of every texture, render target and
// upload buffer from that same malloc (memalign), and so does the JIT for its
// code. Docked, the game's map and menu textures are 58-64 MiB each, made and
// freed on every visit; small long-lived blocks (cached OBB data, JIT data,
// driver state) settle in the space they leave, so after a few visits no gap
// is big enough for them any more and the textures can't be made (issue #1).
// On Android, as on a PC, blocks this big get their own memory mapping and
// never share space with small ones.
//
// BigHeap does the same within the Switch's one heap: it owns the top of it,
// below newlib's limit (fake_heap_end), and moves that limit down when it needs
// more room and back up when its lowest block is freed. Blocks go to the
// smallest gap they fit in (the highest one on a tie), at the top end of it, so
// big blocks only ever sit next to other big blocks and the space they leave
// joins up again. Pure bookkeeping, no allocations of its own (it runs inside
// malloc), not thread-safe: the caller holds the malloc lock.
#pragma once

#include <cstddef>
#include <cstdint>

namespace big_heap {

struct Stats {
    uint64_t region = 0;        // bytes between the bottom of the region and the top of the heap
    uint64_t in_use = 0;        // bytes in blocks
    uint64_t largest_free = 0;  // largest gap inside the region
    uint32_t blocks = 0;
    uint32_t failures = 0;
};

class Heap {
public:
    // top: the end of the heap. lower(addr): try to move the small heap's limit
    // down to addr (false if the small heap already uses memory above it);
    // raise(addr): move it back up to addr.
    void init(uintptr_t top, bool (*lower)(uintptr_t), void (*raise)(uintptr_t)) {
        top_ = bottom_ = top & ~uintptr_t(kPage - 1);
        lower_ = lower;
        raise_ = raise;
        n_ = 0;
        failures_ = 0;
    }
    bool ready() const { return top_ != 0; }
    bool contains(const void* p) const {
        const uintptr_t a = (uintptr_t)p;
        return a >= bottom_ && a < top_;
    }

    void* alloc(size_t size, size_t align) {
        if (!size) size = 1;
        if (align < kPage) align = kPage;
        if (align & (align - 1)) return fail();
        if (size > (uintptr_t(1) << 40)) return fail();
        const uintptr_t need = (size + kPage - 1) & ~uintptr_t(kPage - 1);
        // The smallest free segment that holds it (aligned), the highest on a tie.
        int best = -1;
        uintptr_t best_size = 0;
        for (int i = 0; i < n_; i++) {
            const Seg& s = seg_[i];
            if (s.used || s.size < need) continue;
            const uintptr_t at = (s.addr + s.size - need) & ~(uintptr_t)(align - 1);
            if (at < s.addr) continue;
            if (best < 0 || s.size < best_size || (s.size == best_size && s.addr > seg_[best].addr))
                best = i, best_size = s.size;
        }
        if (best >= 0) return place(best, need, align);
        // None: grow the region downwards (joining a free segment at its bottom).
        const uintptr_t free_below = (n_ && !seg_[0].used) ? seg_[0].size : 0;
        const uintptr_t end = bottom_ + free_below;  // where the new block must end at most
        if (end < need) return fail();
        const uintptr_t at = (end - need) & ~(uintptr_t)(align - 1);
        if (n_ + 2 > kMaxSegs || !lower_ || !lower_(at)) return fail();
        if (free_below) {
            seg_[0].size += bottom_ - at;
            seg_[0].addr = at;
        } else {
            insert(0, Seg{at, bottom_ - at, false});
        }
        bottom_ = at;
        return place(0, need, align);
    }

    // Size of a block from alloc() (0 if p is not one).
    size_t size_of(const void* p) const {
        const int i = find((uintptr_t)p);
        return i >= 0 ? (size_t)seg_[i].size : 0;
    }

    bool free(void* p) {
        const int i = find((uintptr_t)p);
        if (i < 0) return false;
        seg_[i].used = false;
        int j = i;
        if (j + 1 < n_ && !seg_[j + 1].used) {
            seg_[j].size += seg_[j + 1].size;
            erase(j + 1);
        }
        if (j > 0 && !seg_[j - 1].used) {
            seg_[j - 1].size += seg_[j].size;
            erase(j);
            j--;
        }
        // The lowest segment free: give that memory back to the small heap.
        if (j == 0) {
            bottom_ = seg_[0].addr + seg_[0].size;
            erase(0);
            if (raise_) raise_(bottom_);
        }
        return true;
    }

    Stats stats() const {
        Stats st;
        st.region = top_ - bottom_;
        st.failures = failures_;
        for (int i = 0; i < n_; i++) {
            if (seg_[i].used) {
                st.in_use += seg_[i].size;
                st.blocks++;
            } else if (seg_[i].size > st.largest_free) {
                st.largest_free = seg_[i].size;
            }
        }
        return st;
    }
    uintptr_t bottom() const { return bottom_; }
    uintptr_t top() const { return top_; }

    static constexpr uintptr_t kPage = 0x1000;
    static constexpr int kMaxSegs = 4096;

private:
    struct Seg {
        uintptr_t addr, size;
        bool used;
    };
    Seg seg_[kMaxSegs];
    int n_ = 0;
    uintptr_t top_ = 0, bottom_ = 0;
    uint32_t failures_ = 0;
    bool (*lower_)(uintptr_t) = nullptr;
    void (*raise_)(uintptr_t) = nullptr;

    void* fail() {
        failures_++;
        return nullptr;
    }
    int find(uintptr_t a) const {  // binary search: segments are sorted by address
        int lo = 0, hi = n_ - 1;
        while (lo <= hi) {
            const int mid = (lo + hi) / 2;
            if (seg_[mid].addr == a) return seg_[mid].used ? mid : -1;
            if (seg_[mid].addr < a) lo = mid + 1;
            else hi = mid - 1;
        }
        return -1;
    }
    void insert(int at, const Seg& s) {
        for (int k = n_; k > at; k--) seg_[k] = seg_[k - 1];
        seg_[at] = s;
        n_++;
    }
    void erase(int at) {
        for (int k = at; k + 1 < n_; k++) seg_[k] = seg_[k + 1];
        n_--;
    }
    // Put a block of `need` bytes at the top end of free segment i.
    void* place(int i, uintptr_t need, size_t align) {
        Seg s = seg_[i];
        const uintptr_t at = (s.addr + s.size - need) & ~(uintptr_t)(align - 1);
        const uintptr_t below = at - s.addr, above = s.addr + s.size - (at + need);
        if (n_ + 2 > kMaxSegs) return fail();
        int k = i;
        erase(i);
        if (below) insert(k++, Seg{s.addr, below, false});
        insert(k, Seg{at, need, true});
        if (above) insert(k + 1, Seg{at + need, above, false});
        return (void*)at;
    }
};

}  // namespace big_heap
