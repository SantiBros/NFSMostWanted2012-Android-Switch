#include "hle/file_cache.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <future>
#include <list>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/common.h"
#include "core/cpu.h"
#include "platform/thread.h"

namespace hle::filecache {

namespace {

constexpr uint64_t kBlock = 128 * 1024;
constexpr uint64_t kCapacity = 128ull * 1024 * 1024;  // memory for cached blocks
constexpr size_t kStdioBuffer = 8 * 1024;              // per open FILE
constexpr uint64_t kReadAheadMax = 8;                 // blocks (1 MiB) read ahead of a stream that keeps reading forward

uint64_t now_ns() {
    return (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

// The cached blocks' memory: one allocation, made at the first read, cut into
// slots that are handed out and taken back as blocks come and go. Allocating
// each 128 KiB block on its own put up to a thousand of them, kept for minutes,
// wherever the heap had a gap at the time: on the Switch, in the space just
// freed by the map's 58-64 MiB textures while the next event loads, which is
// what stopped the map's textures from fitting again after a few events,
// docked (issue #1). 16 slots beyond the cache's size cover blocks a reader
// still holds after they were evicted; when all are taken, a block is
// allocated on its own as before.
class SlotPool {
public:
    std::shared_ptr<uint8_t[]> get(uint32_t len) {
        {
            std::lock_guard lk(mu_);
            if (!tried_) {
                tried_ = true;
                // NFSMW_OBB_NO_POOL=1 (comparisons): every block on its own, as up to 0.3.2.
                static const bool off = std::getenv("NFSMW_OBB_NO_POOL") != nullptr;
                base_ = off ? nullptr : static_cast<uint8_t*>(std::malloc(kSlots * kBlock));
                if (base_) {
                    free_.reserve(kSlots);
                    for (size_t i = kSlots; i-- > 0;) free_.push_back(base_ + i * kBlock);
                } else if (!off) {
                    LOGW("OBB cache: no room for its %llu MiB of memory in one piece; blocks are allocated one by one",
                         (unsigned long long)(kSlots * kBlock >> 20));
                }
            }
            if (len <= kBlock && !free_.empty()) {
                uint8_t* p = free_.back();
                free_.pop_back();
                return std::shared_ptr<uint8_t[]>(p, [](uint8_t* q) { pool().release(q); });
            }
            overflow_++;
        }
        return std::shared_ptr<uint8_t[]>(new (std::nothrow) uint8_t[len]);
    }
    uint64_t overflow() {
        std::lock_guard lk(mu_);
        return overflow_;
    }
    static SlotPool& pool() {
        static SlotPool* p = new SlotPool;  // never destroyed: blocks may outlive everything else
        return *p;
    }

private:
    static constexpr size_t kSlots = kCapacity / kBlock + 16;
    void release(uint8_t* p) {
        std::lock_guard lk(mu_);
        free_.push_back(p);
    }
    std::mutex mu_;
    bool tried_ = false;
    uint8_t* base_ = nullptr;
    std::vector<uint8_t*> free_;
    uint64_t overflow_ = 0;
};

struct Backing;
void queue_read_ahead(Backing* b, uint64_t idx);

// One file on the card, shared by every stream opened on it.
struct Backing {
    std::string path;
    FILE* file = nullptr;  // only used under io_mutex
    uint64_t size = 0;       // as the game sees it: real_size + tail
    uint64_t real_size = 0;  // on the card
    // The pieces after the real file (see set_tail), each with where it starts
    // in the file as the game sees it, and for a piece from another file its
    // FILE* (opened when first read, only used under io_mutex).
    struct Piece {
        TailPiece p;
        uint64_t at = 0;
        FILE* f = nullptr;
        bool failed = false;
    };
    std::vector<Piece> tail;
    uint64_t blocks_total = 0;
    std::mutex io_mutex;

    // Copy [from, from + n) of the tail (offsets as the game sees the file)
    // into dst; false if a piece could not be read. Under io_mutex.
    bool read_tail(uint64_t from, uint8_t* dst, uint64_t n) {
        auto it = std::upper_bound(tail.begin(), tail.end(), from,
                                   [](uint64_t v, const Piece& p) { return v < p.at; });
        if (it == tail.begin()) return false;
        --it;
        while (n > 0 && it != tail.end()) {
            const uint64_t in = from - it->at, len = it->p.length();
            if (in >= len) {
                ++it;
                continue;
            }
            const uint64_t take = std::min(n, len - in);
            if (it->p.file.empty()) {
                std::memcpy(dst, it->p.bytes.data() + in, (size_t)take);
            } else {
                if (!it->f && !it->failed) {
                    it->f = std::fopen(it->p.file.c_str(), "rb");
                    if (it->f) setvbuf(it->f, nullptr, _IONBF, 0);
                    else {
                        it->failed = true;
                        LOGW("OBB cache: %s can no longer be read", it->p.file.c_str());
                    }
                }
                size_t got = 0;
                if (it->f && fseeko(it->f, (off_t)(it->p.offset + in), SEEK_SET) == 0)
                    got = std::fread(dst, 1, (size_t)take, it->f);
                // A file shortened since the start: the game gets zeros
                // rather than an error in the middle of a song.
                if (got < take) std::memset(dst + got, 0, (size_t)(take - got));
            }
            dst += take, from += take, n -= take;
            ++it;
        }
        return n == 0;
    }

    struct Block {
        std::shared_ptr<uint8_t[]> data;
        uint32_t len = 0;
        bool ready = false;
        std::list<uint64_t>::iterator lru;
    };
    std::mutex mutex;  // guards everything below
    std::condition_variable loaded;
    std::unordered_map<uint64_t, Block> blocks;
    std::unordered_set<uint64_t> queued;  // waiting for the read-ahead thread
    std::list<uint64_t> lru;              // most recently used first (ready blocks only)
    uint64_t cached = 0;
    Stats st;

    // Block idx for a stream (loaded if needed); false on a read error.
    // `ahead`: blocks after it to have read in the background.
    bool fetch(uint64_t idx, uint64_t ahead, std::shared_ptr<uint8_t[]>& data, uint32_t& len) {
        std::unique_lock lk(mutex);
        st.reads++;
        auto it = blocks.find(idx);
        Block* b;
        if (it != blocks.end() && it->second.ready) {
            lru.splice(lru.begin(), lru, it->second.lru);  // most recently used
            b = &it->second;
        } else {
            const uint64_t t0 = now_ns();
            b = get(idx, lk, false);
            st.wait_ns += now_ns() - t0;  // the game's thread waited for the card
        }
        if (!b) return false;
        data = b->data;
        len = b->len;
        for (uint64_t n = idx + 1; n <= idx + ahead && n < blocks_total; n++)
            if (!blocks.count(n) && queued.insert(n).second) queue_read_ahead(this, n);
        return true;
    }

    // Read-ahead thread: load block idx unless a stream has already done so.
    void read_ahead(uint64_t idx) {
        std::unique_lock lk(mutex);
        queued.erase(idx);
        if (!blocks.count(idx)) get(idx, lk, true);
    }

    // The block, loaded if needed (lk is released while reading the card).
    Block* get(uint64_t idx, std::unique_lock<std::mutex>& lk, bool ahead) {
        for (;;) {
            auto it = blocks.find(idx);
            if (it != blocks.end()) {
                if (it->second.ready) {
                    lru.splice(lru.begin(), lru, it->second.lru);
                    return &it->second;
                }
                loaded.wait(lk);  // another thread is reading it
                continue;
            }
            blocks.emplace(idx, Block{});  // "loading": other readers wait
            lk.unlock();
            const uint64_t start = idx * kBlock;
            const uint32_t want = (uint32_t)std::min<uint64_t>(kBlock, size - start);
            std::shared_ptr<uint8_t[]> data = SlotPool::pool().get(want);
            size_t got = 0;
            const uint64_t t0 = now_ns();
            // The part on the card, then the part from the tail.
            const uint32_t from_file = start < real_size ? (uint32_t)std::min<uint64_t>(want, real_size - start) : 0;
            if (data && from_file) {
                std::lock_guard io(io_mutex);
                if (fseeko(file, (off_t)start, SEEK_SET) == 0) got = std::fread(data.get(), 1, from_file, file);
            }
            if (data && got == from_file && want > from_file) {
                std::lock_guard io(io_mutex);
                if (read_tail(start + from_file, data.get() + from_file, want - from_file)) got = want;
            }
            const uint64_t t1 = now_ns();
            lk.lock();
            if (!data || got == 0) {
                blocks.erase(idx);
                loaded.notify_all();
                LOGW("OBB cache: could not read %u bytes at %llu", want, (unsigned long long)start);
                return nullptr;
            }
            auto& b = blocks[idx];
            b.data = std::move(data);
            b.len = (uint32_t)got;
            b.ready = true;
            lru.push_front(idx);
            b.lru = lru.begin();
            cached += got;
            st.block_loads++;
            if (ahead) st.read_ahead++;
            st.bytes_loaded += got;
            st.load_ns += t1 - t0;
            static const bool trace = std::getenv("NFSMW_OBB_TRACE") != nullptr;
            if (trace) {
                const cpu::GuestThread* t = ahead ? nullptr : cpu::current_or_null();
                LOGI("OBB cache: %s %u loaded block %llu (%.1f ms)", ahead ? "read-ahead" : "thread", t ? t->id : 0,
                     (unsigned long long)idx, (t1 - t0) / 1e6);
            }
            evict(idx);
            loaded.notify_all();
            return &blocks[idx];
        }
    }

    void evict(uint64_t keep) {
        while (cached > kCapacity && !lru.empty()) {
            const uint64_t victim = lru.back();
            if (victim == keep) break;
            lru.pop_back();
            auto it = blocks.find(victim);
            cached -= it->second.len;
            blocks.erase(it);
        }
    }
};

std::mutex g_mutex;
std::unordered_map<std::string, std::unique_ptr<Backing>> g_backings;
std::unordered_map<std::string, std::shared_future<Tail>> g_tails;  // guarded by g_mutex

uint64_t tail_length(const Tail& t) {
    uint64_t n = 0;
    for (const TailPiece& p : t) n += p.length();
    return n;
}

// The read-ahead thread and its queue (blocks are read in the order asked).
std::mutex g_ahead_mutex;
std::condition_variable g_ahead_cv;
std::deque<std::pair<Backing*, uint64_t>> g_ahead;
bool g_ahead_started = false;

void read_ahead_thread() {
    platform::set_thread_name("obb-read-ahead");
    for (;;) {
        std::pair<Backing*, uint64_t> job;
        {
            std::unique_lock lk(g_ahead_mutex);
            g_ahead_cv.wait(lk, [] { return !g_ahead.empty(); });
            job = g_ahead.front();
            g_ahead.pop_front();
        }
        job.first->read_ahead(job.second);
    }
}

// Called with b->mutex held (the read-ahead thread never takes a backing's
// mutex while holding g_ahead_mutex, so the lock order is always the same).
void queue_read_ahead(Backing* b, uint64_t idx) {
    std::lock_guard lk(g_ahead_mutex);
    if (!g_ahead_started) {
        g_ahead_started = true;
        // On a worker core, at a normal priority: it mostly waits for the card.
        platform::detach_thread(platform::spawn_thread(read_ahead_thread, 256 * 1024));
    }
    g_ahead.emplace_back(b, idx);
    g_ahead_cv.notify_one();
}

// One open FILE*. The game reads mostly a byte or a few at a time, so the
// stream keeps its current block and serves those reads without the lock
// (the FILE's own lock already serializes calls on one stream).
struct Stream {
    Backing* b;
    uint64_t pos = 0;
    std::shared_ptr<uint8_t[]> cur;
    uint64_t cur_idx = ~0ull;
    uint32_t cur_len = 0;
    uint32_t run = 0;  // blocks read one after the other
};

ssize_t c_read(void* cookie, char* buf, size_t n) {
    auto* s = static_cast<Stream*>(cookie);
    if (s->pos >= s->b->size) return 0;
    n = (size_t)std::min<uint64_t>(n, s->b->size - s->pos);
    size_t done = 0;
    while (done < n) {
        const uint64_t idx = s->pos / kBlock, in = s->pos % kBlock;
        if (idx != s->cur_idx) {
            // Reading forward block after block: read ahead, 1 block at first,
            // twice as many with each further block, up to kReadAheadMax.
            s->run = s->cur_idx != ~0ull && idx == s->cur_idx + 1 ? s->run + 1 : 0;
            const uint64_t ahead = s->run ? std::min<uint64_t>(kReadAheadMax, 1ull << std::min<uint32_t>(s->run - 1, 3)) : 0;
            if (!s->b->fetch(idx, ahead, s->cur, s->cur_len)) {
                s->cur_idx = ~0ull;
                break;
            }
            s->cur_idx = idx;
        }
        if (in >= s->cur_len) break;
        const size_t take = (size_t)std::min<uint64_t>(n - done, s->cur_len - in);
        std::memcpy(buf + done, s->cur.get() + in, take);
        done += take;
        s->pos += take;
    }
    return (ssize_t)done;
}
ssize_t c_write(void*, const char*, size_t) { return -1; }
// The offset type of the seek function differs between C libraries (glibc:
// off64_t, the Switch's newlib: off_t); take it from cookie_io_functions_t.
template <class F>
struct SeekOffset;
template <class R, class A, class B, class C>
struct SeekOffset<R (*)(A, B, C)> {
    using type = B;
};
using seek_off_ptr = SeekOffset<decltype(cookie_io_functions_t::seek)>::type;
int c_seek(void* cookie, seek_off_ptr off, int whence) {
    auto* s = static_cast<Stream*>(cookie);
    int64_t base = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? (int64_t)s->pos : (int64_t)s->b->size;
    int64_t to = base + (int64_t)*off;
    if (to < 0) return -1;
    s->pos = (uint64_t)to;
    *off = to;
    return 0;
}
int c_close(void* cookie) {
    delete static_cast<Stream*>(cookie);
    return 0;
}

}  // namespace

FILE* open(const std::string& host_path) {
    Backing* b = nullptr;
    {
        std::lock_guard lk(g_mutex);
        auto& slot = g_backings[host_path];
        if (!slot) {
            FILE* f = std::fopen(host_path.c_str(), "rb");
            if (!f) {
                g_backings.erase(host_path);
                return nullptr;
            }
            setvbuf(f, nullptr, _IONBF, 0);  // whole blocks are read at once: no extra copy
            fseeko(f, 0, SEEK_END);
            auto nb = std::make_unique<Backing>();
            nb->path = host_path;
            nb->file = f;
            nb->real_size = (uint64_t)ftello(f);
            uint64_t at = nb->real_size;
            if (auto t = g_tails.find(host_path); t != g_tails.end())
                for (const TailPiece& p : t->second.get()) {
                    if (!p.length()) continue;
                    nb->tail.push_back({p, at});
                    at += p.length();
                }
            nb->size = at;
            nb->blocks_total = (nb->size + kBlock - 1) / kBlock;
            slot = std::move(nb);
            LOGI("OBB cache: %s (%llu MiB) is read through a %llu MiB memory cache", host_path.c_str(),
                 (unsigned long long)(slot->size >> 20), (unsigned long long)(kCapacity >> 20));
        }
        b = slot.get();
    }
    cookie_io_functions_t io{};
    io.read = c_read;
    io.write = c_write;
    io.seek = c_seek;
    io.close = c_close;
    auto* s = new Stream{b};
    FILE* f = fopencookie(s, "rb", io);
    if (!f) {
        delete s;
        return nullptr;
    }
    // A small stdio buffer in front of the cache. Unbuffered (0.2.6), every
    // fgetc and every tiny fread went through the C library's refill, which
    // for an unbuffered stream first flushes every open output stream (the
    // Switch's newlib walks and locks all of them for each byte).
    static const bool unbuffered = std::getenv("NFSMW_OBB_UNBUFFERED") != nullptr;  // 0.2.6 behaviour, for comparisons
    if (unbuffered) setvbuf(f, nullptr, _IONBF, 0);
    else setvbuf(f, nullptr, _IOFBF, kStdioBuffer);
    return f;
}

void set_tail(const std::string& host_path, std::function<Tail()> build) {
    std::packaged_task<Tail()> task(std::move(build));
    std::shared_future<Tail> fut = task.get_future().share();
    {
        std::lock_guard lk(g_mutex);
        g_tails[host_path] = fut;
    }
    platform::detach_thread(platform::spawn_thread(
        [t = std::make_shared<std::packaged_task<Tail()>>(std::move(task))] {
            platform::set_thread_name("obb-patch");
            (*t)();
        },
        256 * 1024));
}

uint64_t tail_size(const std::string& host_path) {
    std::shared_future<Tail> fut;
    {
        std::lock_guard lk(g_mutex);
        auto t = g_tails.find(host_path);
        if (t == g_tails.end()) return 0;
        fut = t->second;
    }
    return tail_length(fut.get());
}

Stats stats() {
    Stats total;
    std::lock_guard lk(g_mutex);
    for (auto& [path, b] : g_backings) {
        std::lock_guard blk(b->mutex);
        total.reads += b->st.reads;
        total.block_loads += b->st.block_loads;
        total.read_ahead += b->st.read_ahead;
        total.bytes_loaded += b->st.bytes_loaded;
        total.load_ns += b->st.load_ns;
        total.wait_ns += b->st.wait_ns;
        total.cached_bytes += b->cached;
    }
    return total;
}

std::string summary() {
    const Stats s = stats();
    if (!s.reads) return "";
    // Lookups the game's threads had to wait for the card on.
    const uint64_t misses = s.block_loads - s.read_ahead;
    char out[240];
    std::snprintf(out, sizeof out,
                  "OBB cache: %llu MiB, %llu block lookups (%.0f%% in memory), %llu card reads (%.1f MiB, %llu read "
                  "ahead, %llu ms), game waited %llu ms",
                  (unsigned long long)(s.cached_bytes >> 20), (unsigned long long)s.reads,
                  100.0 * (double)(s.reads > misses ? s.reads - misses : 0) / (double)s.reads,
                  (unsigned long long)s.block_loads, (double)s.bytes_loaded / (1 << 20),
                  (unsigned long long)s.read_ahead, (unsigned long long)(s.load_ns / 1000000),
                  (unsigned long long)(s.wait_ns / 1000000));
    return out;
}

}  // namespace hle::filecache
