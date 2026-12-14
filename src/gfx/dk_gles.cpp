// OpenGL ES 2.0 on deko3d (gfx/dk_gles.h).
//
// GL runs every call in order; deko3d records commands and the GPU runs them later. So:
// - every call is recorded into one command buffer, submitted (with a fence) at each swap and whenever
//   the CPU has to see the GPU's work (glFinish, glReadPixels); memory a GL object let go of is freed
//   once the GPU is past the commands that used it;
// - texture uploads go through staging memory and a copy recorded in order (in strips of a few MB, so a
//   64 MB picture never needs 64 MB more), so draws before an upload still see the old texels; a
//   buffer changed while the GPU may still read it gets its new bytes the same way;
// - the device is made with GL's conventions (depth -1 to 1, the origin at the lower left, y up):
//   rows, viewports, scissors, blits and read-backs mean what they mean in GL;
// - the copy and 2D engines run beside the 3D one: a barrier sits between a draw and a copy that
//   depend on each other, and between rendering into an image and sampling it;
// - a program's uniforms live in one uniform buffer of its own, written by the GPU in order with the
//   draws (only the bytes glUniform* changed since the last draw);
// - client-memory vertex and index arrays are copied into GPU memory at each draw that uses them.
// Adapted from the GL layer of the Spider-Man 2 port (SantiBros/SpiderMan2-2004-NX, gl/dk_gl.cpp, MIT).
#include "gfx/dk_gles.h"

#include <deko3d.h>
#include <libuam/libuam.h>
#include <switch.h>

#define GL_GLEXT_PROTOTYPES 0
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/common.h"
#include "gfx/dk_glsl.h"

#ifndef GL_READ_FRAMEBUFFER
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#define GL_READ_FRAMEBUFFER_BINDING 0x8CAA
#define GL_DRAW_FRAMEBUFFER_BINDING 0x8CA6
#endif
#ifndef GL_MAX_SAMPLES
#define GL_MAX_SAMPLES 0x8D57
#endif
#ifndef GL_RGBA8
#define GL_RGBA8 0x8058
#define GL_RGB8 0x8051
#endif
#ifndef GL_DEPTH24_STENCIL8
#define GL_DEPTH24_STENCIL8 0x88F0
#endif
#ifndef GL_DEPTH_COMPONENT24
#define GL_DEPTH_COMPONENT24 0x81A6
#endif
#ifndef GL_DEPTH_STENCIL
#define GL_DEPTH_STENCIL 0x84F9
#define GL_UNSIGNED_INT_24_8 0x84FA
#endif
#ifndef GL_HALF_FLOAT_OES
#define GL_HALF_FLOAT_OES 0x8D61
#endif
#ifndef GL_BGRA_EXT
#define GL_BGRA_EXT 0x80E1
#endif
#ifndef GL_COMPRESSED_RGB_S3TC_DXT1_EXT
#define GL_COMPRESSED_RGB_S3TC_DXT1_EXT 0x83F0
#define GL_COMPRESSED_RGBA_S3TC_DXT1_EXT 0x83F1
#endif
#define GL_COMPRESSED_RGBA_S3TC_DXT3_X 0x83F2
#define GL_COMPRESSED_RGBA_S3TC_DXT5_X 0x83F3
#define GL_ETC1_RGB8_X 0x8D64
#define GL_TEXTURE_MAX_ANISOTROPY_X 0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_X 0x84FF
#define GL_TEXTURE_MAX_LEVEL_X 0x813D
#define GL_STENCIL_INDEX8_X 0x8D48

namespace dkgles {

namespace {

constexpr uint32_t kImageDescs = 8192, kSamplerDescs = 2048;
constexpr uint32_t kCmdChunk = 512u << 10, kStreamChunk = 2u << 20, kUploadStrip = 4u << 20;
constexpr uint32_t kUnits = 16, kAttribs = 16;
constexpr int kMaxInflight = 2;  // frames the CPU may record ahead of the GPU

uint64_t Hash64(const void* p, size_t n, uint64_t h = 0xCBF29CE484222325ull) {
    const uint8_t* b = static_cast<const uint8_t*>(p);
    for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 0x100000001B3ull;
    return h;
}
uint32_t AlignUp(uint32_t v, uint32_t a) { return (v + a - 1) / a * a; }
uint64_t AlignUp64(uint64_t v, uint64_t a) { return (v + a - 1) / a * a; }

// ------------------------------------------------------------------------------------------ GPU memory

struct Block {
    DkMemBlock mb = nullptr;
    uint32_t size = 0;
    uint8_t* cpu = nullptr;
    DkGpuAddr gpu = 0;
    bool dedicated = false;
    std::map<uint32_t, uint32_t> free;  // offset -> size
};

struct Alloc {
    Block* b = nullptr;
    uint32_t off = 0, size = 0;
    explicit operator bool() const { return b != nullptr; }
    uint8_t* Cpu() const { return b && b->cpu ? b->cpu + off : nullptr; }
    DkGpuAddr Gpu() const { return b ? b->gpu + off : DK_GPU_ADDR_INVALID; }
};

// Memory of one kind: blocks of a few MB cut into pieces (best fit), a big piece a block of its own.
class Heap {
public:
    void Init(DkDevice dev, uint32_t flags, uint32_t block, uint32_t tail, const char* name) {
        dev_ = dev, flags_ = flags, block_ = block, tail_ = tail, name_ = name;
    }
    Alloc Get(uint32_t size, uint32_t align) {
        size = std::max<uint32_t>(size, 1);
        align = std::max<uint32_t>(align, 1);
        if (size + align > block_ / 2) {
            Block* b = NewBlock(AlignUp(size + align + tail_, DK_MEMBLOCK_ALIGNMENT), true);
            if (!b) return {};
            const uint32_t start = uint32_t(AlignUp64(b->gpu, align) - b->gpu);
            used_ += size;
            return {b, start, size};
        }
        Alloc best;
        uint32_t best_size = 0;
        for (auto& bp : blocks_) {
            if (bp->dedicated) continue;
            for (auto& [off, len] : bp->free) {
                const uint32_t start = uint32_t(AlignUp64(bp->gpu + off, align) - bp->gpu);
                if (start + uint64_t(size) > off + uint64_t(len)) continue;
                if (!best || len < best_size) best = {bp.get(), off, len}, best_size = len;
            }
        }
        if (!best) {
            Block* b = NewBlock(block_, false);
            if (!b) return {};
            b->free[0] = block_ - tail_;
            best = {b, 0, block_ - tail_};
        }
        Block& b = *best.b;
        const uint32_t off0 = best.off, end = best.off + best.size;
        const uint32_t start = uint32_t(AlignUp64(b.gpu + off0, align) - b.gpu);
        b.free.erase(off0);
        if (start > off0) b.free[off0] = start - off0;
        if (end > start + size) b.free[start + size] = end - (start + size);
        used_ += size;
        return {&b, start, size};
    }
    void Put(const Alloc& a) {
        if (!a.b) return;
        used_ -= a.size;
        if (a.b->dedicated) {
            for (size_t i = 0; i < blocks_.size(); i++)
                if (blocks_[i].get() == a.b) {
                    dkMemBlockDestroy(a.b->mb);
                    total_ -= a.b->size;
                    blocks_.erase(blocks_.begin() + long(i));
                    return;
                }
            return;
        }
        auto& f = a.b->free;
        uint32_t off = a.off, size = a.size;
        auto next = f.lower_bound(off);
        if (next != f.end() && next->first == off + size) {
            size += next->second;
            next = f.erase(next);
        }
        if (next != f.begin()) {
            auto prev = std::prev(next);
            if (prev->first + prev->second == off) {
                prev->second += size;
                return;
            }
        }
        f[off] = size;
    }
    uint64_t Total() const { return total_; }
    uint64_t Used() const { return used_; }

private:
    Block* NewBlock(uint32_t size, bool dedicated) {
        DkMemBlockMaker m;
        dkMemBlockMakerDefaults(&m, dev_, size);
        m.flags = flags_;
        DkMemBlock mb = dkMemBlockCreate(&m);
        if (!mb) {
            LOGE("deko3d: no memory for %s (%u KB, %llu MB taken)", name_, size >> 10, (unsigned long long)(total_ >> 20));
            return nullptr;
        }
        auto b = std::make_unique<Block>();
        b->mb = mb;
        b->size = size;
        b->cpu = (flags_ & DkMemBlockFlags_CpuAccessMask) ? static_cast<uint8_t*>(dkMemBlockGetCpuAddr(mb)) : nullptr;
        b->gpu = dkMemBlockGetGpuAddr(mb);
        b->dedicated = dedicated;
        total_ += size;
        blocks_.push_back(std::move(b));
        return blocks_.back().get();
    }
    DkDevice dev_ = nullptr;
    uint32_t flags_ = 0, block_ = 0, tail_ = 0;
    const char* name_ = "";
    uint64_t total_ = 0, used_ = 0;
    std::vector<std::unique_ptr<Block>> blocks_;
};

// ------------------------------------------------------------------------------------------ formats

enum Conv : uint8_t { kCopy, kRgbToRgbx, k565, k4444, k5551, kRgbFloat, kRgbHalf };

struct Fmt {
    DkImageFormat dk = DkImageFormat_RGBA8_Unorm;
    uint32_t bpp = 4;       // bytes a pixel in the image, or a 4x4 block when compressed
    uint32_t src_bpp = 4;   // bytes a pixel in what GL is given
    Conv conv = kCopy;
    bool compressed = false, depth = false, stencil = false, renderable = true;
    DkImageSwizzle sw[4] = {DkImageSwizzle_Red, DkImageSwizzle_Green, DkImageSwizzle_Blue, DkImageSwizzle_Alpha};
    GLenum gl_internal = GL_RGBA;  // what glGet* says
};

Fmt Swizzled(DkImageFormat dk, uint32_t bpp, DkImageSwizzle r, DkImageSwizzle g, DkImageSwizzle b, DkImageSwizzle a,
             GLenum internal) {
    Fmt f;
    f.dk = dk, f.bpp = bpp, f.src_bpp = bpp, f.gl_internal = internal;
    f.sw[0] = r, f.sw[1] = g, f.sw[2] = b, f.sw[3] = a;
    return f;
}

// A texture image's format from glTexImage2D's internal format, format and type.
Fmt TexFormat(GLenum internal, GLenum format, GLenum type) {
    Fmt f;
    f.gl_internal = internal;
    switch (internal) {
        case GL_RGB:
        case GL_RGB8:
            if (type == GL_UNSIGNED_SHORT_5_6_5) f = {DkImageFormat_RGBX8_Unorm, 4, 2, k565};
            else if (type == GL_FLOAT) f = {DkImageFormat_RGBA32_Float, 16, 12, kRgbFloat};
            else if (type == GL_HALF_FLOAT_OES) f = {DkImageFormat_RGBA16_Float, 8, 6, kRgbHalf};
            else f = {DkImageFormat_RGBX8_Unorm, 4, 3, kRgbToRgbx};
            f.gl_internal = GL_RGB;
            return f;
        case GL_LUMINANCE:
            return Swizzled(type == GL_FLOAT ? DkImageFormat_R32_Float : DkImageFormat_R8_Unorm, type == GL_FLOAT ? 4 : 1,
                            DkImageSwizzle_Red, DkImageSwizzle_Red, DkImageSwizzle_Red, DkImageSwizzle_One, internal);
        case GL_ALPHA:
            return Swizzled(type == GL_FLOAT ? DkImageFormat_R32_Float : DkImageFormat_R8_Unorm, type == GL_FLOAT ? 4 : 1,
                            DkImageSwizzle_Zero, DkImageSwizzle_Zero, DkImageSwizzle_Zero, DkImageSwizzle_Red, internal);
        case GL_LUMINANCE_ALPHA:
            return Swizzled(type == GL_FLOAT ? DkImageFormat_RG32_Float : DkImageFormat_RG8_Unorm, type == GL_FLOAT ? 8 : 2,
                            DkImageSwizzle_Red, DkImageSwizzle_Red, DkImageSwizzle_Red, DkImageSwizzle_Green, internal);
        case GL_BGRA_EXT:
            f = {DkImageFormat_BGRA8_Unorm, 4, 4, kCopy};
            f.gl_internal = internal;
            return f;
        case GL_DEPTH_COMPONENT:
            f = {type == GL_UNSIGNED_SHORT ? DkImageFormat_Z16 : DkImageFormat_Z24X8, type == GL_UNSIGNED_SHORT ? 2u : 4u,
                 type == GL_UNSIGNED_SHORT ? 2u : 4u, kCopy};
            f.depth = true;
            f.gl_internal = internal;
            return f;
        case GL_DEPTH_STENCIL:
            f = {DkImageFormat_Z24S8, 4, 4, kCopy};
            f.depth = f.stencil = true;
            f.gl_internal = internal;
            return f;
        case GL_ETC1_RGB8_X:
            f = {DkImageFormat_RGB_ETC2, 8, 8, kCopy};
            f.compressed = true, f.renderable = false, f.gl_internal = internal;
            return f;
        case GL_COMPRESSED_RGB_S3TC_DXT1_EXT:
            f = {DkImageFormat_RGB_BC1, 8, 8, kCopy};
            f.compressed = true, f.renderable = false, f.gl_internal = internal;
            return f;
        case GL_COMPRESSED_RGBA_S3TC_DXT1_EXT:
            f = {DkImageFormat_RGBA_BC1, 8, 8, kCopy};
            f.compressed = true, f.renderable = false, f.gl_internal = internal;
            return f;
        case GL_COMPRESSED_RGBA_S3TC_DXT3_X:
            f = {DkImageFormat_RGBA_BC2, 16, 16, kCopy};
            f.compressed = true, f.renderable = false, f.gl_internal = internal;
            return f;
        case GL_COMPRESSED_RGBA_S3TC_DXT5_X:
            f = {DkImageFormat_RGBA_BC3, 16, 16, kCopy};
            f.compressed = true, f.renderable = false, f.gl_internal = internal;
            return f;
        default:  // GL_RGBA and the like
            if (type == GL_UNSIGNED_SHORT_4_4_4_4) f = {DkImageFormat_RGBA8_Unorm, 4, 2, k4444};
            else if (type == GL_UNSIGNED_SHORT_5_5_5_1) f = {DkImageFormat_RGBA8_Unorm, 4, 2, k5551};
            else if (type == GL_FLOAT) f = {DkImageFormat_RGBA32_Float, 16, 16, kCopy};
            else if (type == GL_HALF_FLOAT_OES) f = {DkImageFormat_RGBA16_Float, 8, 8, kCopy};
            else f = {DkImageFormat_RGBA8_Unorm, 4, 4, kCopy};
            f.gl_internal = GL_RGBA;
            (void)format;
            return f;
    }
}

// A renderbuffer's format.
Fmt RbFormat(GLenum internal) {
    Fmt f;
    f.gl_internal = internal;
    switch (internal) {
        case GL_DEPTH_COMPONENT16:
            f.dk = DkImageFormat_Z16, f.bpp = 2, f.depth = true;
            break;
        case GL_DEPTH_COMPONENT24:
            f.dk = DkImageFormat_Z24X8, f.depth = true;
            break;
        case GL_DEPTH24_STENCIL8:
            f.dk = DkImageFormat_Z24S8, f.depth = f.stencil = true;
            break;
        case GL_STENCIL_INDEX8_X:
            f.dk = DkImageFormat_Z24S8, f.stencil = true;  // the GPU keeps stencil with depth
            break;
        case GL_RGB565:
        case GL_RGB8:
            f.dk = DkImageFormat_RGBX8_Unorm;
            break;
        default:  // GL_RGBA4, GL_RGB5_A1, GL_RGBA8
            f.dk = DkImageFormat_RGBA8_Unorm;
            break;
    }
    return f;
}

uint32_t MipCount(uint32_t w, uint32_t h) {
    uint32_t m = std::max(w, h), n = 1;
    while (m > 1) m >>= 1, n++;
    return n;
}
uint32_t LevelSize(uint32_t v, uint32_t l) { return std::max<uint32_t>(1, v >> l); }

// ------------------------------------------------------------------------------------------ GL objects

struct SamplerParams {
    GLenum min = GL_NEAREST_MIPMAP_LINEAR, mag = GL_LINEAR, ws = GL_REPEAT, wt = GL_REPEAT;
    float aniso = 1.0f;
};

// an image on the GPU: a texture's, a renderbuffer's or the window's
struct Storage {
    DkImageLayout layout{};
    DkImage image{};
    Alloc mem;
    Fmt fmt;
    DkImageType type = DkImageType_2D;
    uint32_t w = 1, h = 1, levels = 1, samples = 1;
    bool present = false;        // a swapchain image: its memory is the swapchain's
    uint64_t render_epoch = 0;   // the barrier epoch it was last rendered into
    uint64_t use_epoch = 0;      // ... last used at all (rendered, sampled, copied)
    struct Desc {
        uint32_t base, count, id;
    };
    std::vector<Desc> descs;  // image descriptors made for it, by levels
    ~Storage();
};

struct Texture {
    GLenum target = 0;
    std::shared_ptr<Storage> st;
    SamplerParams p;
    GLint max_level = 1000;
    uint32_t given = 0;  // levels uploaded or made (bits)
};

struct Renderbuffer {
    std::shared_ptr<Storage> st;
    GLenum internal = GL_RGBA4;
    GLsizei w = 0, h = 0, samples = 0;
};

struct Buffer {
    Alloc mem;
    uint32_t size = 0;
    GLenum usage = GL_STATIC_DRAW;
    uint64_t used = 0;  // the batch that last used it
};

struct Attachment {
    enum Kind : uint8_t { kNone, kTex, kRb } kind = kNone;
    GLuint name = 0;
    GLint level = 0;
    uint32_t layer = 0;  // a cube map's face
};

struct Framebuffer {
    Attachment color, depth, stencil;
};

struct Shader {
    GLenum type = 0;
    std::string src;
    bool deleted = false;
};

struct Program {
    GLuint vs = 0, fs = 0;
    std::map<std::string, int> bound;  // glBindAttribLocation
    bool linked = false;
    std::string log;
    dkglsl::Program meta;
    std::vector<int> loc_uniform;  // location -> meta.uniforms index
    DkShader shaders[2]{};
    Alloc code[2];
    std::vector<uint8_t> control[2];
    Alloc ubo;                  // its uniform buffer
    std::vector<uint8_t> data;  // what glUniform* set
    uint32_t dirty_lo = ~0u, dirty_hi = 0;
    std::vector<GLint> units;   // sampler binding -> texture unit
    bool deleted = false;
    ~Program();
};

struct AttribState {
    bool on = false;
    GLint size = 4;
    GLenum type = GL_FLOAT;
    bool norm = false;
    GLsizei stride = 0;  // as given (0: tightly packed)
    GLuint buffer = 0;
    const void* ptr = nullptr;  // an offset with a buffer, client memory without
    float value[4] = {0, 0, 0, 1};
};

// ------------------------------------------------------------------------------------------ the context

struct Context {
    DkDevice dev = nullptr;
    DkQueue queue = nullptr;
    DkCmdBuf cmd = nullptr;
    DkSwapchain swapchain = nullptr;
    Heap buffers, images, code, staging, readback, cmdmem;
    std::vector<Alloc> cmd_chunks;  // the command buffer's memory since the last submission
    bool recorded = false;

    // batches: the one being recorded is `serial`, those up to `done` have finished on the GPU
    uint64_t serial = 1, done = 0;
    struct Batch {
        DkFence fence;
        uint64_t serial;
    };
    std::deque<Batch> inflight;
    std::deque<std::pair<uint64_t, std::function<void()>>> garbage;
    std::deque<uint64_t> frame_serials;  // the last batch of each frame presented

    // client arrays and other per-draw data: bump-allocated in chunks, freed after the batch
    Alloc stream;
    uint32_t stream_used = 0;

    // barriers: epochs advance at each one that orders work
    uint64_t epoch = 1;
    bool pending_render = false, pending_transfer = false, new_descs = false, new_code = false;
    // A new command list: the GPU may still be on the last one's draws and copies. Its first draw or copy waits
    // for them (a barrier), as one inside a list would.
    bool fresh_batch = true;
    uint64_t batch_staging = 0;  // upload memory taken by this list

    // descriptors
    Alloc descs;
    DkImageDescriptor* image_descs = nullptr;
    DkSamplerDescriptor* sampler_descs = nullptr;
    std::vector<uint32_t> free_image_descs;
    std::unordered_map<uint64_t, uint32_t> sampler_ids;
    uint32_t next_sampler = 0, sampler_generation = 0;
    std::shared_ptr<Storage> null_texture, null_cube;  // what an unbound or empty texture reads: (0, 0, 0, 1)

    // the window: three swapchain images and a depth/stencil image, framebuffer 0
    int win_w = 1280, win_h = 720;
    std::shared_ptr<Storage> swap[3];
    std::shared_ptr<Storage> win_depth;
    Alloc swap_mem;
    int slot = -1;
    int swap_interval = 1;

    // GL objects
    GLuint next_tex = 1, next_buf = 1, next_fb = 1, next_rb = 1, next_obj = 1;
    std::unordered_map<GLuint, Texture> textures;
    std::unordered_map<GLuint, Buffer> buffers_gl;
    std::unordered_map<GLuint, Framebuffer> framebuffers;
    std::unordered_map<GLuint, Renderbuffer> renderbuffers;
    std::unordered_map<GLuint, Shader> shaders;
    std::unordered_map<GLuint, std::unique_ptr<Program>> programs;

    // GL state
    GLuint program = 0, array_buffer = 0, element_buffer = 0, fb_draw = 0, fb_read = 0, renderbuffer = 0;
    struct Unit {
        GLuint tex2d = 0, cube = 0;
    } units[kUnits];
    GLuint active = 0;
    AttribState attribs[kAttribs];
    bool blend = false, depth_test = false, stencil_test = false, cull = false, scissor_test = false, poffset = false,
         dither = true, sample_coverage = false, sample_alpha = false;
    GLenum bsrc_rgb = GL_ONE, bdst_rgb = GL_ZERO, bsrc_a = GL_ONE, bdst_a = GL_ZERO, beq_rgb = GL_FUNC_ADD, beq_a = GL_FUNC_ADD;
    float bcolor[4] = {0, 0, 0, 0};
    bool cmask[4] = {true, true, true, true};
    GLenum dfunc = GL_LESS;
    bool dmask = true;
    float dnear = 0.0f, dfar = 1.0f;
    struct Stencil {
        GLenum func = GL_ALWAYS;
        GLint ref = 0;
        GLuint mask = 0xFFFFFFFF, wmask = 0xFFFFFFFF;
        GLenum fail = GL_KEEP, zfail = GL_KEEP, pass = GL_KEEP;
    } sfront, sback;
    float pfactor = 0, punits = 0;
    GLenum front_face = GL_CCW, cull_face = GL_BACK;
    GLint vp[4] = {0, 0, 1280, 720}, sc[4] = {0, 0, 1280, 720};
    float clear_color[4] = {0, 0, 0, 0};
    float clear_depth = 1.0f;
    GLint clear_stencil = 0;
    float line_width = 1.0f;
    GLint unpack_align = 4, pack_align = 4;
    GLenum mipmap_hint = GL_DONT_CARE;
    GLenum error = GL_NO_ERROR;

    enum : uint32_t {
        kDirtyTargets = 1 << 0,
        kDirtyShaders = 1 << 1,
        kDirtyRaster = 1 << 2,
        kDirtyColor = 1 << 3,
        kDirtyBlend = 1 << 4,
        kDirtyDepth = 1 << 5,
        kDirtyStencilRef = 1 << 6,
        kDirtyViewport = 1 << 7,
        kDirtyScissor = 1 << 8,
        kDirtyVertex = 1 << 9,
        kDirtyUbo = 1 << 10,
        kDirtyTextures = 1 << 11,
        kDirtyBlendConst = 1 << 12,
        kDirtyDepthBias = 1 << 13,
        kDirtyLineWidth = 1 << 14,
        kDirtyDescSets = 1 << 15,
        kDirtyMultisample = 1 << 16,
        kDirtyAll = 0xFFFFFFFF,
    };
    uint32_t dirty = kDirtyAll;
    struct BoundTex {
        int binding;
        Storage* st;
        uint32_t handle;
    };
    BoundTex bound[DK_NUM_TEXTURE_BINDINGS];  // the current program's textures (Prepare, with kDirtyTextures)
    int nbound = 0;
    uint64_t bound_targets_key = 0;
    bool targets_have_color = false, targets_have_depth = false;
    uint32_t target_samples = 1;

    // the compiled programs kept between runs
    std::string cache_path;
    bool cache_loaded = false;
    std::unordered_map<uint64_t, std::pair<std::vector<uint8_t>, std::vector<uint8_t>>> cache;
    std::string cache_out;
    uint64_t cache_flushed_at = 0;
    std::atomic<uint64_t> compiled{0}, cached{0}, draws{0}, frames{0};  // Stats() reads them from another thread

    bool failed = false;
};

Context* g = nullptr;

void SetError(GLenum e) {
    if (g->error == GL_NO_ERROR) g->error = e;
}

void Defer(std::function<void()> f) { g->garbage.emplace_back(g->serial, std::move(f)); }

Storage::~Storage() {
    if (!g) return;
    std::vector<uint32_t> ids;
    for (const Desc& d : descs) ids.push_back(d.id);
    Alloc m = present ? Alloc{} : mem;
    Defer([m, ids] {
        if (m) g->images.Put(m);
        for (uint32_t id : ids) g->free_image_descs.push_back(id);
    });
}

Program::~Program() {
    if (!g) return;
    Alloc c0 = code[0], c1 = code[1], u = ubo;
    Defer([c0, c1, u] {
        g->code.Put(c0);
        g->code.Put(c1);
        g->buffers.Put(u);
    });
}

// ------------------------------------------------------------------------------------------ batches

void Poll() {
    while (!g->inflight.empty() && dkFenceWait(&g->inflight.front().fence, 0) == DkResult_Success) {
        g->done = g->inflight.front().serial;
        g->inflight.pop_front();
    }
    while (!g->garbage.empty() && g->garbage.front().first <= g->done) {
        auto f = std::move(g->garbage.front().second);
        g->garbage.pop_front();
        f();
    }
}

void AddCmdMemory(void*, DkCmdBuf cmd, size_t min) {
    const uint32_t size = AlignUp(std::max<uint32_t>(kCmdChunk, uint32_t(min)), DK_CMDMEM_ALIGNMENT);
    Alloc a = g->cmdmem.Get(size, DK_CMDMEM_ALIGNMENT);
    if (!a) {
        LOGE("deko3d: no memory for commands");
        return;
    }
    dkCmdBufAddMemory(cmd, a.b->mb, a.off, a.size);
    g->cmd_chunks.push_back(a);
}

// The queue in its error state (a GPU fault): deko3d's release build ends the program at the next
// submit, flush or present on it. None is made from here on.
bool Broken() {
    if (!g->queue || !dkQueueIsInErrorState(g->queue)) return false;
    if (!g->failed) {
        g->failed = true;
        LOGE("deko3d: the GPU reported an error: nothing more goes to it");
    }
    return true;
}

void Submit() {
    if (!g->recorded) return;
    DkCmdList list = dkCmdBufFinishList(g->cmd);
    Context::Batch b{};
    b.serial = g->serial;
    if (!Broken()) {
        dkQueueSubmitCommands(g->queue, list);
        dkQueueSignalFence(g->queue, &b.fence, true);
        if (!Broken()) dkQueueFlush(g->queue);
    }
    g->inflight.push_back(b);
    std::vector<Alloc> chunks = std::move(g->cmd_chunks);
    g->cmd_chunks.clear();
    Alloc stream = g->stream;
    g->stream = {};
    g->stream_used = 0;
    Defer([chunks, stream] {
        for (const Alloc& c : chunks) g->cmdmem.Put(c);
        if (stream) g->buffers.Put(stream);
    });
    dkCmdBufClear(g->cmd);
    g->serial++;
    g->recorded = false;
    g->dirty = Context::kDirtyAll;  // the next list starts from nothing it can count on
    g->bound_targets_key = 0;
    g->pending_render = g->pending_transfer = false;
    g->fresh_batch = true;
    g->batch_staging = 0;
    g->epoch++;
    Broken();
    Poll();
}

void WaitFor(uint64_t s) {
    if (s >= g->serial) Submit();
    while (g->done < s && !g->inflight.empty()) {
        if (dkFenceWait(&g->inflight.front().fence, 2'000'000'000ll) != DkResult_Success) {
            LOGE("deko3d: a batch did not finish in 2 s");
            Broken();
            break;
        }
        Poll();
    }
    Poll();
}

void Idle() {
    Submit();
    if (g->queue && !Broken()) dkQueueWaitIdle(g->queue);
    if (!g->inflight.empty()) {
        g->done = g->inflight.back().serial;
        g->inflight.clear();
    }
    Poll();
}

DkCmdBuf Cmd() {
    g->recorded = true;
    return g->cmd;
}

void Barrier(DkBarrier mode, uint32_t inv) {
    if (mode == DkBarrier_Full && g->pending_render) dkCmdBufTiledCacheOp(Cmd(), DkTiledCacheOp_Flush);
    dkCmdBufBarrier(Cmd(), mode, inv);
    if (mode != DkBarrier_None) {
        g->epoch++;
        g->fresh_batch = false;
        g->pending_render = false;
        if (mode == DkBarrier_Full) g->pending_transfer = false;
    }
    if (inv & DkInvalidateFlags_Descriptors) g->new_descs = false;
    if (inv & DkInvalidateFlags_Shader) g->new_code = false;
}

void BeforeTransfer() {
    if (g->fresh_batch || g->pending_render || g->pending_transfer) Barrier(DkBarrier_Full, 0);
}

void AfterTransfer(Storage* a, Storage* b = nullptr) {
    g->pending_transfer = true;
    if (a) a->use_epoch = g->epoch;
    if (b) b->use_epoch = g->epoch;
}

// Bytes for this batch only (client arrays, constant attributes, small uploads).
Alloc StreamGet(uint32_t size, uint32_t align) {
    size = std::max<uint32_t>(size, 1);
    if (size + align > kStreamChunk) {
        Alloc a = g->buffers.Get(size, align);
        if (a) Defer([a] { g->buffers.Put(a); });
        return a;
    }
    uint32_t at = AlignUp(g->stream_used, align);
    if (!g->stream || at + size > kStreamChunk) {
        if (g->stream) {
            Alloc old = g->stream;
            Defer([old] { g->buffers.Put(old); });
        }
        g->stream = g->buffers.Get(kStreamChunk, 256);
        if (!g->stream) return {};
        at = 0;
    }
    g->stream_used = at + size;
    return {g->stream.b, g->stream.off + at, size};
}

// ------------------------------------------------------------------------------------------ storage

std::shared_ptr<Storage> MakeStorage(DkImageType type, const Fmt& f, uint32_t w, uint32_t h, uint32_t levels,
                                     uint32_t samples = 1) {
    auto s = std::make_shared<Storage>();
    s->fmt = f;
    s->w = std::max<uint32_t>(w, 1);
    s->h = std::max<uint32_t>(h, 1);
    s->levels = std::clamp<uint32_t>(levels, 1, MipCount(s->w, s->h));
    s->type = type;
    s->samples = samples;
    DkImageLayoutMaker m;
    dkImageLayoutMakerDefaults(&m, g->dev);
    m.type = samples > 1 ? DkImageType_2DMS : type;
    m.format = f.dk;
    // only the uses the format allows (the 2D engine: not depth or compressed formats)
    uint32_t want = 0;
    if (f.renderable) want |= DkImageFlags_UsageRender;
    want |= DkImageFlags_Usage2DEngine;  // multisampled ones too: their resolve is a 2D engine blit
    m.flags = want & dkImageFormatGetFlags(f.dk);
    m.dimensions[0] = s->w;
    m.dimensions[1] = s->h;
    m.dimensions[2] = 1;
    m.mipLevels = samples > 1 ? 1 : s->levels;
    m.msMode = samples >= 8 ? DkMsMode_8x : samples >= 4 ? DkMsMode_4x : samples >= 2 ? DkMsMode_2x : DkMsMode_1x;
    if (samples > 1) s->type = DkImageType_2DMS;
    dkImageLayoutInitialize(&s->layout, &m);
    const uint64_t size = dkImageLayoutGetSize(&s->layout);
    const uint32_t align = dkImageLayoutGetAlignment(&s->layout);
    s->mem = g->images.Get(uint32_t(size), align);
    if (!s->mem) {
        LOGE("deko3d: no memory for a %ux%u image (%llu KB)", s->w, s->h, (unsigned long long)(size >> 10));
        SetError(GL_OUT_OF_MEMORY);
        return nullptr;
    }
    dkImageInitialize(&s->image, &s->layout, s->mem.b->mb, s->mem.off);
    return s;
}

DkImageView View(Storage* s, uint32_t level = 0, uint32_t layer = 0) {
    DkImageView v;
    dkImageViewDefaults(&v, &s->image);
    v.mipLevelOffset = uint8_t(level);
    v.mipLevelCount = 1;
    if (s->type == DkImageType_Cubemap) {
        v.type = DkImageType_2D;
        v.layerOffset = uint16_t(layer);
        v.layerCount = 1;
    }
    if (s->fmt.depth || s->fmt.stencil) v.dsSource = s->fmt.depth ? DkDsSource_Depth : DkDsSource_Stencil;
    return v;
}

// The 2D engine (scaled and converting blits) takes the image's format.
bool Can2D(const Storage* s) {
    return s && s->samples <= 1 && (dkImageFormatGetFlags(s->fmt.dk) & DkImageFlags_Usage2DEngine);
}

// A note in the log, once per kind.
void Once(const char* what) {
    static std::set<std::string> told;
    if (told.insert(what).second) LOGW("deko3d: %s: left out", what);
}

// an image descriptor for the storage's levels base .. base + count - 1 (with its format's swizzle)
uint32_t ImageDesc(Storage* s, uint32_t base, uint32_t count) {
    base = std::min(base, s->levels - 1);
    count = std::clamp<uint32_t>(count, 1, s->levels - base);
    for (const Storage::Desc& d : s->descs)
        if (d.base == base && d.count == count) return d.id;
    if (g->free_image_descs.empty()) {
        Idle();
        if (g->free_image_descs.empty()) {
            LOGE("deko3d: out of image descriptors");
            return 0;
        }
    }
    const uint32_t id = g->free_image_descs.back();
    g->free_image_descs.pop_back();
    DkImageView v;
    dkImageViewDefaults(&v, &s->image);
    v.mipLevelOffset = uint8_t(base);
    v.mipLevelCount = uint8_t(count);
    for (int i = 0; i < 4; i++) v.swizzle[i] = s->fmt.sw[i];
    if (s->fmt.depth) v.dsSource = DkDsSource_Depth;
    dkImageDescriptorInitialize(&g->image_descs[id], &v, false, false);
    s->descs.push_back({base, count, id});
    g->new_descs = true;
    return id;
}

DkWrapMode Wrap(GLenum w) {
    switch (w) {
        case GL_MIRRORED_REPEAT: return DkWrapMode_MirroredRepeat;
        case GL_CLAMP_TO_EDGE: return DkWrapMode_ClampToEdge;
        default: return DkWrapMode_Repeat;
    }
}

DkCompareOp Compare(GLenum f) {
    if (f >= GL_NEVER && f <= GL_ALWAYS) return DkCompareOp(f - GL_NEVER + 1);
    return DkCompareOp_Always;
}

uint32_t SamplerDesc(const SamplerParams& p, uint32_t levels) {
    DkSampler s;
    dkSamplerDefaults(&s);
    auto base = [](GLenum f) {
        return (f == GL_NEAREST || f == GL_NEAREST_MIPMAP_NEAREST || f == GL_NEAREST_MIPMAP_LINEAR) ? DkFilter_Nearest : DkFilter_Linear;
    };
    s.minFilter = base(p.min);
    s.magFilter = p.mag == GL_NEAREST ? DkFilter_Nearest : DkFilter_Linear;
    s.mipFilter = (p.min == GL_NEAREST_MIPMAP_NEAREST || p.min == GL_LINEAR_MIPMAP_NEAREST) ? DkMipFilter_Nearest
                  : (p.min == GL_NEAREST_MIPMAP_LINEAR || p.min == GL_LINEAR_MIPMAP_LINEAR)  ? DkMipFilter_Linear
                                                                                              : DkMipFilter_None;
    if (levels <= 1) s.mipFilter = DkMipFilter_None;
    s.wrapMode[0] = Wrap(p.ws);
    s.wrapMode[1] = Wrap(p.wt);
    s.wrapMode[2] = DkWrapMode_ClampToEdge;
    s.lodClampMin = 0.0f;
    s.lodClampMax = 15.0f;
    s.maxAnisotropy = s.mipFilter != DkMipFilter_None ? std::clamp(p.aniso, 1.0f, 16.0f) : 1.0f;
    const uint64_t key = Hash64(&s, sizeof(s));
    auto it = g->sampler_ids.find(key);
    if (it != g->sampler_ids.end()) return it->second;
    if (g->next_sampler >= kSamplerDescs) {
        Idle();
        g->sampler_ids.clear();
        g->next_sampler = 1;  // 0 stays the default sampler
        g->sampler_generation++;
        LOGW("deko3d: the sampler descriptors filled up: made again");
    }
    const uint32_t id = g->next_sampler++;
    dkSamplerDescriptorInitialize(&g->sampler_descs[id], &s);
    g->sampler_ids[key] = id;
    g->new_descs = true;
    return id;
}

Texture* Bound(GLenum target) {
    Context::Unit& u = g->units[g->active];
    const GLuint name = target == GL_TEXTURE_CUBE_MAP ? u.cube : target == GL_TEXTURE_2D ? u.tex2d : 0;
    if (!name) return nullptr;
    auto it = g->textures.find(name);
    return it == g->textures.end() ? nullptr : &it->second;
}

// ------------------------------------------------------------------------------------------ uploads

uint8_t Bits5(uint32_t v) { return uint8_t((v << 3) | (v >> 2)); }
uint8_t Bits6(uint32_t v) { return uint8_t((v << 2) | (v >> 4)); }
uint8_t Bits4(uint32_t v) { return uint8_t(v * 17); }

// one row of GL's pixels into the image's format
void ConvertRow(const Fmt& f, const uint8_t* s, uint8_t* d, uint32_t w) {
    switch (f.conv) {
        case kCopy:
            std::memcpy(d, s, size_t(w) * f.bpp);
            return;
        case kRgbToRgbx:
            for (uint32_t i = 0; i < w; i++) d[i * 4] = s[i * 3], d[i * 4 + 1] = s[i * 3 + 1], d[i * 4 + 2] = s[i * 3 + 2], d[i * 4 + 3] = 255;
            return;
        case k565:
            for (uint32_t i = 0; i < w; i++) {
                const uint32_t v = s[i * 2] | s[i * 2 + 1] << 8;
                d[i * 4] = Bits5(v >> 11), d[i * 4 + 1] = Bits6((v >> 5) & 63), d[i * 4 + 2] = Bits5(v & 31), d[i * 4 + 3] = 255;
            }
            return;
        case k4444:
            for (uint32_t i = 0; i < w; i++) {
                const uint32_t v = s[i * 2] | s[i * 2 + 1] << 8;
                d[i * 4] = Bits4(v >> 12), d[i * 4 + 1] = Bits4((v >> 8) & 15), d[i * 4 + 2] = Bits4((v >> 4) & 15), d[i * 4 + 3] = Bits4(v & 15);
            }
            return;
        case k5551:
            for (uint32_t i = 0; i < w; i++) {
                const uint32_t v = s[i * 2] | s[i * 2 + 1] << 8;
                d[i * 4] = Bits5(v >> 11), d[i * 4 + 1] = Bits5((v >> 6) & 31), d[i * 4 + 2] = Bits5((v >> 1) & 31), d[i * 4 + 3] = (v & 1) ? 255 : 0;
            }
            return;
        case kRgbFloat:
            for (uint32_t i = 0; i < w; i++) {
                std::memcpy(d + i * 16, s + i * 12, 12);
                const float one = 1.0f;
                std::memcpy(d + i * 16 + 12, &one, 4);
            }
            return;
        case kRgbHalf:
            for (uint32_t i = 0; i < w; i++) {
                std::memcpy(d + i * 8, s + i * 6, 6);
                d[i * 8 + 6] = 0x00, d[i * 8 + 7] = 0x3C;  // 1.0 as a half float
            }
            return;
    }
}

// GL's pixels (rows aligned to GL_UNPACK_ALIGNMENT) into a level of the storage, in strips of a few MB:
// staging memory and a copy recorded in order with the draws.
void Upload(Storage* s, uint32_t level, uint32_t layer, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const Fmt& src,
            const void* data, size_t compressed_size) {
    if (!s || !data || !w || !h) return;
    const Fmt& f = s->fmt;
    const bool comp = f.compressed;
    const uint32_t row = comp ? (w + 3) / 4 * f.bpp : w * f.bpp;           // the image's bytes a row (of blocks)
    const uint32_t rows = comp ? (h + 3) / 4 : h;
    const uint32_t src_row = comp ? row : AlignUp(w * src.src_bpp, uint32_t(std::max(1, g->unpack_align)));
    if (comp && compressed_size && compressed_size < size_t(row) * rows) return;  // too little data: GL_INVALID_VALUE
    // draws or copies of this batch still to read the storage go first
    if (g->fresh_batch || (s->use_epoch == g->epoch && (g->pending_render || g->pending_transfer)))
        Barrier(DkBarrier_Full, 0);
    const uint32_t strip = std::max<uint32_t>(1, kUploadStrip / std::max<uint32_t>(row, 1));
    const uint8_t* in = static_cast<const uint8_t*>(data);
    for (uint32_t r0 = 0; r0 < rows; r0 += strip) {
        const uint32_t n = std::min(strip, rows - r0);
        // A load screen can upload hundreds of MB between two frames: the list goes to the GPU every 16 MB of
        // uploads, and the CPU waits for the oldest when more than 48 MB are on their way.
        if (g->batch_staging >= (16u << 20)) {
            Submit();
            Barrier(DkBarrier_Full, 0);
        }
        while (g->staging.Used() >= (48u << 20) && !g->inflight.empty()) WaitFor(g->inflight.front().serial);
        Alloc stg = g->staging.Get(row * n, 64);
        if (!stg) {
            SetError(GL_OUT_OF_MEMORY);
            return;
        }
        uint8_t* out = stg.Cpu();
        for (uint32_t r = 0; r < n; r++) {
            const uint8_t* sp = in + size_t(r0 + r) * src_row;
            if (comp) std::memcpy(out + size_t(r) * row, sp, row);
            else ConvertRow(src.conv == kCopy ? f : src, sp, out + size_t(r) * row, w);
        }
        DkImageView v = View(s, level, layer);
        const uint32_t py = comp ? y + r0 * 4 : y + r0, ph = comp ? std::min(h - r0 * 4, n * 4) : n;
        DkImageRect rect{x, py, 0, w, ph, 1};
        DkCopyBuf cb{stg.Gpu(), row, row * n};
        dkCmdBufCopyBufferToImage(Cmd(), &cb, &v, &rect, 0);
        g->batch_staging += stg.size;
        Defer([stg] { g->staging.Put(stg); });
    }
    AfterTransfer(s);
}

// A texture's storage with room for `levels`, keeping what the old one had.
bool Grow(Texture& t, const Fmt& f, uint32_t w0, uint32_t h0, uint32_t levels) {
    const DkImageType type = t.target == GL_TEXTURE_CUBE_MAP ? DkImageType_Cubemap : DkImageType_2D;
    auto ns = MakeStorage(type, f, w0, h0, levels);
    if (!ns) return false;
    Storage* s = t.st.get();
    if (s && s->fmt.dk == f.dk && s->w == ns->w && s->h == ns->h && s->type == ns->type) {
        BeforeTransfer();
        const uint32_t layers = type == DkImageType_Cubemap ? 6 : 1;
        for (uint32_t k = 0; k < std::min(s->levels, ns->levels); k++) {
            if (!(t.given >> k & 1)) continue;
            for (uint32_t l = 0; l < layers; l++) {
                DkImageView a = View(s, k, l), b = View(ns.get(), k, l);
                DkImageRect r{0, 0, 0, LevelSize(s->w, k), LevelSize(s->h, k), 1};
                dkCmdBufCopyImage(Cmd(), &a, &r, &b, &r, 0);
            }
        }
        AfterTransfer(s, ns.get());
    } else {
        t.given = 0;
    }
    t.st = ns;
    return true;
}

void TexImage(GLenum target, GLint level, GLenum internal, GLsizei w, GLsizei h, GLenum format, GLenum type,
              const void* data, size_t compressed_size) {
    uint32_t layer = 0;
    GLenum bind = target;
    if (target >= GL_TEXTURE_CUBE_MAP_POSITIVE_X && target <= GL_TEXTURE_CUBE_MAP_NEGATIVE_Z) {
        layer = target - GL_TEXTURE_CUBE_MAP_POSITIVE_X;
        bind = GL_TEXTURE_CUBE_MAP;
    }
    Texture* t = Bound(bind);
    if (!t || level < 0 || level > 15 || w <= 0 || h <= 0) {
        SetError(GL_INVALID_VALUE);
        return;
    }
    t->target = bind;
    const Fmt f = TexFormat(internal, format, type);
    const uint32_t l = uint32_t(level), uw = uint32_t(w), uh = uint32_t(h);
    Storage* s = t->st.get();
    const bool fits = s && s->fmt.dk == f.dk && l < s->levels && LevelSize(s->w, l) == uw && LevelSize(s->h, l) == uh;
    if (!fits) {
        // A level of the picture already there (level 0 of a 5x5 texture has a 2x2 level 1): its base
        // size stays; else the base is worked out from this level.
        const bool same_base = s && s->fmt.dk == f.dk && LevelSize(s->w, l) == uw && LevelSize(s->h, l) == uh;
        const uint32_t bw = same_base ? s->w : std::max<uint32_t>(uw << l, 1);
        const uint32_t bh = same_base ? s->h : std::max<uint32_t>(uh << l, 1);
        // Level 0 alone first; the chain when a second level comes (GLES uploads them one by one), so a
        // picture that never gets mipmaps (the map's 64 MB atlases) never takes a third more memory.
        uint32_t levels = l == 0 && !(same_base && s->levels > 1) ? 1 : MipCount(bw, bh);
        if (t->max_level < 1000) levels = std::min<uint32_t>(levels, uint32_t(t->max_level) + 1);
        levels = std::max(levels, l + 1);
        if (!same_base) t->given = 0;
        if (!Grow(*t, f, bw, bh, levels)) return;
        s = t->st.get();
        s->fmt.gl_internal = f.gl_internal;
    }
    t->given |= 1u << l;
    if (data) Upload(s, l, layer, 0, 0, uw, uh, f, data, compressed_size);
    g->dirty |= Context::kDirtyTextures;
}

// ------------------------------------------------------------------------------------------ programs

bool ParseDksh(const std::vector<uint8_t>& dksh, uint32_t& control, uint32_t& code) {
    if (dksh.size() < 24) return false;
    uint32_t h[6];
    std::memcpy(h, dksh.data(), sizeof h);
    control = h[2];
    code = h[3];
    return control + uint64_t(code) <= dksh.size();
}

bool CompileStage(DkStage stage, const std::string& glsl, std::vector<uint8_t>& out) {
    uam_compiler* c = uam_create_compiler(stage);
    if (!c) return false;
    const bool ok = uam_compile_dksh(c, glsl.c_str());
    if (ok) {
        out.resize(uam_get_code_size(c));
        uam_write_code(c, out.data());
    }
    uam_free_compiler(c);
    return ok && !out.empty();
}

bool LoadShader(const std::vector<uint8_t>& dksh, DkShader& sh, Alloc& code, std::vector<uint8_t>& control) {
    uint32_t control_size = 0, code_size = 0;
    if (!ParseDksh(dksh, control_size, code_size)) return false;
    control.assign(dksh.begin(), dksh.begin() + control_size);
    code = g->code.Get(code_size, DK_SHADER_CODE_ALIGNMENT);
    if (!code) return false;
    std::memcpy(code.Cpu(), dksh.data() + control_size, code_size);
    DkShaderMaker m;
    dkShaderMakerDefaults(&m, code.b->mb, code.off);
    m.control = control.data();
    m.programId = 0;
    dkShaderInitialize(&sh, &m);
    g->new_code = true;
    return dkShaderIsValid(&sh);
}

// The cache file: "DKGLESCACHE1\n", then for each program its key (8 bytes), the two DKSH sizes (4 bytes
// each), them. A key is the hash of both rewritten texts, so a new port version with another rewrite, or
// another libuam, compiles again only what changed.
constexpr char kCacheHead[] = "DKGLESCACHE1\n";

void LoadCache() {
    g->cache_loaded = true;
    if (g->cache_path.empty()) return;
    FILE* f = std::fopen(g->cache_path.c_str(), "rb");
    if (!f) return;
    char head[sizeof kCacheHead - 1];
    size_t programs = 0;
    if (std::fread(head, 1, sizeof head, f) == sizeof head && !std::memcmp(head, kCacheHead, sizeof head)) {
        for (;;) {
            uint64_t key;
            uint32_t n[2];
            if (std::fread(&key, 8, 1, f) != 1 || std::fread(n, 4, 2, f) != 2) break;
            if (n[0] > (4u << 20) || n[1] > (4u << 20)) break;
            std::vector<uint8_t> a(n[0]), b(n[1]);
            if (std::fread(a.data(), 1, n[0], f) != n[0] || std::fread(b.data(), 1, n[1], f) != n[1]) break;
            g->cache[key] = {std::move(a), std::move(b)};
            programs++;
        }
    }
    std::fclose(f);
    LOGI("deko3d: %zu compiled programs from %s", programs, g->cache_path.c_str());
}

void FlushCache(bool now) {
    if (g->cache_out.empty() || g->cache_path.empty()) return;
    const uint64_t t = armTicksToNs(armGetSystemTick());
    if (!now && t - g->cache_flushed_at < 2'000'000'000ull) return;
    g->cache_flushed_at = t;
    bool fresh = false;
    if (FILE* f = std::fopen(g->cache_path.c_str(), "rb")) std::fclose(f);
    else fresh = true;
    FILE* f = std::fopen(g->cache_path.c_str(), "ab");
    if (!f) return;
    if (fresh) std::fwrite(kCacheHead, 1, sizeof kCacheHead - 1, f);
    std::fwrite(g->cache_out.data(), 1, g->cache_out.size(), f);
    std::fclose(f);
    g->cache_out.clear();
}

void MarkUniforms(Program& p, uint32_t lo, uint32_t hi) {
    p.dirty_lo = std::min(p.dirty_lo, lo);
    p.dirty_hi = std::max(p.dirty_hi, hi);
}

void Link(Program& p) {
    p.linked = false;
    p.log.clear();
    auto vs = g->shaders.find(p.vs), fs = g->shaders.find(p.fs);
    if (vs == g->shaders.end() || fs == g->shaders.end()) {
        p.log = "a stage is missing";
        return;
    }
    p.meta = dkglsl::Rewrite(vs->second.src, fs->second.src, p.bound);
    if (!p.meta.error.empty()) {
        p.log = p.meta.error;
        return;
    }
    if (!g->cache_loaded) LoadCache();
    const uint64_t key =
        Hash64(p.meta.fs.data(), p.meta.fs.size(), Hash64(p.meta.vs.data(), p.meta.vs.size()) ^ 0x6B64676C6573ull);
    std::vector<uint8_t> bin[2];
    auto it = g->cache.find(key);
    if (it != g->cache.end()) {
        bin[0] = it->second.first;
        bin[1] = it->second.second;
        g->cached++;
    } else {
        if (!CompileStage(DkStage_Vertex, p.meta.vs, bin[0])) {
            p.log = "the vertex shader did not compile";
            return;
        }
        if (!CompileStage(DkStage_Fragment, p.meta.fs, bin[1])) {
            p.log = "the fragment shader did not compile";
            return;
        }
        g->compiled++;
        g->cache[key] = {bin[0], bin[1]};
        const uint32_t n[2] = {uint32_t(bin[0].size()), uint32_t(bin[1].size())};
        g->cache_out.append(reinterpret_cast<const char*>(&key), 8);
        g->cache_out.append(reinterpret_cast<const char*>(n), 8);
        g->cache_out.append(reinterpret_cast<const char*>(bin[0].data()), bin[0].size());
        g->cache_out.append(reinterpret_cast<const char*>(bin[1].data()), bin[1].size());
    }
    for (int i = 0; i < 2; i++) {
        if (p.code[i]) {
            Alloc c = p.code[i];
            Defer([c] { g->code.Put(c); });
            p.code[i] = {};
        }
        if (!LoadShader(bin[i], p.shaders[i], p.code[i], p.control[i])) {
            p.log = "a compiled shader did not load";
            return;
        }
    }
    if (p.ubo) {
        Alloc u = p.ubo;
        Defer([u] { g->buffers.Put(u); });
        p.ubo = {};
    }
    if (p.meta.block_size) {
        const uint32_t ubo_size = AlignUp(p.meta.block_size, DK_UNIFORM_BUF_ALIGNMENT);
        if (ubo_size > DK_UNIFORM_BUF_MAX_SIZE) {
            p.log = "its uniforms take more than 64 KB";
            return;
        }
        p.ubo = g->buffers.Get(ubo_size, DK_UNIFORM_BUF_ALIGNMENT);
        if (!p.ubo) {
            p.log = "no memory for its uniforms";
            return;
        }
        std::memset(p.ubo.Cpu(), 0, ubo_size);
    }
    p.data.assign(p.meta.block_size, 0);
    p.dirty_lo = ~0u, p.dirty_hi = 0;
    p.units.assign(p.meta.samplers.size(), 0);
    p.loc_uniform.clear();
    for (size_t i = 0; i < p.meta.uniforms.size(); i++)
        for (int k = 0; k < p.meta.uniforms[i].count; k++) p.loc_uniform.push_back(int(i));
    p.linked = true;
}

Program* Current() {
    if (!g->program) return nullptr;
    auto it = g->programs.find(g->program);
    return it == g->programs.end() ? nullptr : it->second.get();
}

// ------------------------------------------------------------------------------------------ draw state

Storage* AttachmentStorage(const Attachment& a) {
    if (a.kind == Attachment::kTex) {
        auto it = g->textures.find(a.name);
        return it == g->textures.end() ? nullptr : it->second.st.get();
    }
    if (a.kind == Attachment::kRb) {
        auto it = g->renderbuffers.find(a.name);
        return it == g->renderbuffers.end() ? nullptr : it->second.st.get();
    }
    return nullptr;
}

Storage* WindowImage() {
    if (g->slot < 0) {
        if (Broken()) return g->swap[0].get();
        g->slot = dkQueueAcquireImage(g->queue, g->swapchain);
        if (g->slot < 0 || g->slot >= 3) g->slot = 0;
    }
    return g->swap[g->slot].get();
}

struct Targets {
    Storage* color = nullptr;
    Storage* depth = nullptr;
    uint32_t color_level = 0, color_layer = 0;
};

Targets DrawTargets() {
    Targets t;
    if (!g->fb_draw) {
        t.color = WindowImage();
        t.depth = g->win_depth.get();
        return t;
    }
    auto it = g->framebuffers.find(g->fb_draw);
    if (it == g->framebuffers.end()) return t;
    const Framebuffer& fb = it->second;
    t.color = AttachmentStorage(fb.color);
    t.color_level = uint32_t(fb.color.level);
    t.color_layer = fb.color.layer;
    t.depth = AttachmentStorage(fb.depth);
    if (!t.depth) t.depth = AttachmentStorage(fb.stencil);
    if (t.depth && !t.depth->fmt.depth && !t.depth->fmt.stencil) t.depth = nullptr;
    return t;
}

void BindTargets() {
    const Targets t = DrawTargets();
    const uint64_t key = Hash64(&t, sizeof t);
    if (!(g->dirty & Context::kDirtyTargets) && key == g->bound_targets_key) return;
    DkImageView cv{}, dv{};
    const DkImageView* cvs[1] = {nullptr};
    if (t.color) {
        cv = View(t.color, t.color_level, t.color_layer);
        cvs[0] = &cv;
    }
    if (t.depth) dv = View(t.depth);
    dkCmdBufBindRenderTargets(Cmd(), cvs, t.color ? 1 : 0, t.depth ? &dv : nullptr);
    g->bound_targets_key = key;
    g->targets_have_color = t.color != nullptr;
    g->targets_have_depth = t.depth != nullptr;
    const uint32_t samples = t.color ? t.color->samples : t.depth ? t.depth->samples : 1;
    if (samples != g->target_samples) g->dirty |= Context::kDirtyMultisample;
    g->target_samples = samples;
    g->dirty &= ~Context::kDirtyTargets;
    g->dirty |= Context::kDirtyViewport | Context::kDirtyScissor;
}

void MarkRendered() {
    const Targets t = DrawTargets();
    if (t.color) t.color->render_epoch = t.color->use_epoch = g->epoch;
    if (t.depth) t.depth->render_epoch = t.depth->use_epoch = g->epoch;
    g->pending_render = true;
}

DkBlendFactor BlendFactor(GLenum f) {
    switch (f) {
        case GL_ZERO: return DkBlendFactor_Zero;
        case GL_ONE: return DkBlendFactor_One;
        case GL_SRC_COLOR: return DkBlendFactor_SrcColor;
        case GL_ONE_MINUS_SRC_COLOR: return DkBlendFactor_InvSrcColor;
        case GL_SRC_ALPHA: return DkBlendFactor_SrcAlpha;
        case GL_ONE_MINUS_SRC_ALPHA: return DkBlendFactor_InvSrcAlpha;
        case GL_DST_ALPHA: return DkBlendFactor_DstAlpha;
        case GL_ONE_MINUS_DST_ALPHA: return DkBlendFactor_InvDstAlpha;
        case GL_DST_COLOR: return DkBlendFactor_DstColor;
        case GL_ONE_MINUS_DST_COLOR: return DkBlendFactor_InvDstColor;
        case GL_SRC_ALPHA_SATURATE: return DkBlendFactor_SrcAlphaSaturate;
        case GL_CONSTANT_COLOR: return DkBlendFactor_ConstColor;
        case GL_ONE_MINUS_CONSTANT_COLOR: return DkBlendFactor_InvConstColor;
        case GL_CONSTANT_ALPHA: return DkBlendFactor_ConstAlpha;
        case GL_ONE_MINUS_CONSTANT_ALPHA: return DkBlendFactor_InvConstAlpha;
        default: return DkBlendFactor_One;
    }
}

DkBlendOp BlendOp(GLenum e) {
    switch (e) {
        case GL_FUNC_SUBTRACT: return DkBlendOp_Sub;
        case GL_FUNC_REVERSE_SUBTRACT: return DkBlendOp_RevSub;
        case 0x8007: return DkBlendOp_Min;  // GL_MIN_EXT
        case 0x8008: return DkBlendOp_Max;  // GL_MAX_EXT
        default: return DkBlendOp_Add;
    }
}

DkStencilOp StencilOp(GLenum o) {
    switch (o) {
        case GL_ZERO: return DkStencilOp_Zero;
        case GL_REPLACE: return DkStencilOp_Replace;
        case GL_INCR: return DkStencilOp_Incr;
        case GL_DECR: return DkStencilOp_Decr;
        case GL_INVERT: return DkStencilOp_Invert;
        case GL_INCR_WRAP: return DkStencilOp_IncrWrap;
        case GL_DECR_WRAP: return DkStencilOp_DecrWrap;
        default: return DkStencilOp_Keep;
    }
}

uint32_t TypeSize(GLenum type) {
    switch (type) {
        case GL_FLOAT:
        case GL_INT:
        case GL_UNSIGNED_INT:
        case GL_FIXED: return 4;
        case GL_SHORT:
        case GL_UNSIGNED_SHORT:
        case GL_HALF_FLOAT_OES: return 2;
        default: return 1;
    }
}

bool AttribFormat(const AttribState& a, DkVtxAttribState& s) {
    s.isBgra = 0;
    const int n = std::clamp(a.size, 1, 4);
    static const DkVtxAttribSize k32[] = {DkVtxAttribSize_1x32, DkVtxAttribSize_2x32, DkVtxAttribSize_3x32, DkVtxAttribSize_4x32};
    static const DkVtxAttribSize k16[] = {DkVtxAttribSize_1x16, DkVtxAttribSize_2x16, DkVtxAttribSize_3x16, DkVtxAttribSize_4x16};
    static const DkVtxAttribSize k8[] = {DkVtxAttribSize_1x8, DkVtxAttribSize_2x8, DkVtxAttribSize_3x8, DkVtxAttribSize_4x8};
    switch (a.type) {
        case GL_FLOAT:
            s.size = k32[n - 1], s.type = DkVtxAttribType_Float;
            return true;
        case GL_FIXED:  // 16.16 fixed point: not on this GPU
            return false;
        case GL_HALF_FLOAT_OES:
            s.size = k16[n - 1], s.type = DkVtxAttribType_Float;
            return true;
        case GL_INT:
        case GL_UNSIGNED_INT:
            s.size = k32[n - 1];
            s.type = a.norm ? (a.type == GL_INT ? DkVtxAttribType_Snorm : DkVtxAttribType_Unorm)
                            : (a.type == GL_INT ? DkVtxAttribType_Sscaled : DkVtxAttribType_Uscaled);
            return true;
        case GL_SHORT:
        case GL_UNSIGNED_SHORT:
            s.size = k16[n - 1];
            s.type = a.norm ? (a.type == GL_SHORT ? DkVtxAttribType_Snorm : DkVtxAttribType_Unorm)
                            : (a.type == GL_SHORT ? DkVtxAttribType_Sscaled : DkVtxAttribType_Uscaled);
            return true;
        case GL_BYTE:
        case GL_UNSIGNED_BYTE:
            s.size = k8[n - 1];
            s.type = a.norm ? (a.type == GL_BYTE ? DkVtxAttribType_Snorm : DkVtxAttribType_Unorm)
                            : (a.type == GL_BYTE ? DkVtxAttribType_Sscaled : DkVtxAttribType_Uscaled);
            return true;
        default:
            return false;
    }
}

Buffer* BufferObj(GLuint name) {
    if (!name) return nullptr;
    auto it = g->buffers_gl.find(name);
    return it == g->buffers_gl.end() ? nullptr : &it->second;
}

GLsizei Stride(const AttribState& a) { return a.stride ? a.stride : GLsizei(std::clamp(a.size, 1, 4) * TypeSize(a.type)); }

// The vertices a draw reads: [first, first + count) of every array; client arrays copied for it.
struct VertexRange {
    uint32_t first = 0, count = 0;
};

bool BindVertices(const VertexRange& range) {
    DkVtxAttribState attribs[kAttribs];
    DkVtxBufferState bufs[kAttribs];
    DkBufExtents ext[kAttribs];
    std::memset(attribs, 0, sizeof attribs);
    std::memset(bufs, 0, sizeof bufs);
    std::memset(ext, 0, sizeof ext);
    uint32_t nbufs = 0;
    for (uint32_t i = 0; i < kAttribs; i++) {
        const AttribState& a = g->attribs[i];
        DkVtxAttribState& s = attribs[i];
        s.bufferId = i;
        s.offset = 0;
        bool array = false;
        if (a.on && AttribFormat(a, s)) {
            const uint32_t stride = uint32_t(Stride(a));
            const uint32_t elem = uint32_t(std::clamp(a.size, 1, 4)) * TypeSize(a.type);
            if (a.buffer) {
                Buffer* b = BufferObj(a.buffer);
                const uint64_t off = reinterpret_cast<uintptr_t>(a.ptr) + uint64_t(range.first) * stride;
                if (b && b->mem && off < b->size) {
                    ext[i] = {b->mem.Gpu() + off, uint32_t(b->size - off)};
                    bufs[i] = {stride, 0};
                    b->used = g->serial;
                    array = true;
                }
            } else if (a.ptr && range.count) {
                // client memory: the vertices this draw reads, copied
                const uint32_t bytes = (range.count - 1) * stride + elem;
                Alloc st = StreamGet(bytes, 16);
                if (st) {
                    std::memcpy(st.Cpu(), static_cast<const uint8_t*>(a.ptr) + size_t(range.first) * stride, bytes);
                    ext[i] = {st.Gpu(), bytes};
                    bufs[i] = {stride, 0};
                    array = true;
                }
            }
        }
        if (!array) {
            // GL's current value of the attribute, read with stride 0
            Alloc st = StreamGet(16, 16);
            if (!st) return false;
            std::memcpy(st.Cpu(), a.value, 16);
            s.isFixed = 0;
            s.size = DkVtxAttribSize_4x32;
            s.type = DkVtxAttribType_Float;
            s.isBgra = 0;
            ext[i] = {st.Gpu(), 16};
            bufs[i] = {0, 0};
        }
        nbufs = i + 1;
    }
    DkCmdBuf c = Cmd();
    dkCmdBufBindVtxAttribState(c, attribs, kAttribs);
    dkCmdBufBindVtxBufferState(c, bufs, nbufs);
    dkCmdBufBindVtxBuffers(c, 0, ext, nbufs);
    return true;
}

// everything a draw needs, sent where it changed; false when the draw can't be made
bool Prepare(bool draw) {
    if (g->failed) return false;
    Program* p = draw ? Current() : nullptr;
    if (draw && (!p || !p->linked)) return false;
    // the textures the program reads: worked out again only when something about them changed
    Context::BoundTex* bound = g->bound;
    int& nbound = g->nbound;
    for (int attempt = 0; draw && (g->dirty & Context::kDirtyTextures) && attempt < 2; attempt++) {
        const uint32_t generation = g->sampler_generation;
        nbound = 0;
        for (size_t binding = 0; binding < p->meta.samplers.size() && nbound < DK_NUM_TEXTURE_BINDINGS; binding++) {
            const GLuint target = p->meta.samplers[binding];
            const GLint unit = std::clamp<GLint>(p->units[binding], 0, kUnits - 1);
            const Context::Unit& u = g->units[unit];
            const GLuint name = target == GL_TEXTURE_CUBE_MAP ? u.cube : u.tex2d;
            auto it = g->textures.find(name);
            const DkImageType want = target == GL_TEXTURE_CUBE_MAP ? DkImageType_Cubemap : DkImageType_2D;
            if (it == g->textures.end() || !it->second.st || it->second.st->type != want) {
                // no texture there: one black texel, as GL samples an incomplete texture
                Storage* n = want == DkImageType_Cubemap ? g->null_cube.get() : g->null_texture.get();
                if (!n) continue;
                bound[nbound++] = {int(binding), n, dkMakeTextureHandle(ImageDesc(n, 0, 1), SamplerDesc(SamplerParams{}, 1))};
                continue;
            }
            Texture& t = it->second;
            Storage* s = t.st.get();
            const uint32_t top = std::min<uint32_t>(uint32_t(std::max(t.max_level, 0)), s->levels - 1);
            const uint32_t count = top + 1;
            bound[nbound++] = {int(binding), s, dkMakeTextureHandle(ImageDesc(s, 0, count), SamplerDesc(t.p, count))};
        }
        if (generation == g->sampler_generation) break;
    }
    {
        DkBarrier mode = DkBarrier_None;
        uint32_t inv = 0;
        if (g->pending_transfer) {
            mode = DkBarrier_Full;
            inv |= DkInvalidateFlags_Image;
        } else if (g->fresh_batch) {
            mode = DkBarrier_Fragments;  // what the last list drew may be read now
            inv |= DkInvalidateFlags_Image;
        } else {
            for (int i = 0; draw && i < nbound; i++)
                if (bound[i].st && bound[i].st->render_epoch == g->epoch && g->pending_render) {
                    mode = DkBarrier_Fragments;
                    inv |= DkInvalidateFlags_Image;
                }
        }
        if (g->new_descs) inv |= DkInvalidateFlags_Descriptors;
        if (g->new_code) inv |= DkInvalidateFlags_Shader;
        if (mode != DkBarrier_None || inv) Barrier(mode, inv);
    }
    DkCmdBuf c = Cmd();
    if (g->dirty & Context::kDirtyDescSets) {
        dkCmdBufBindImageDescriptorSet(c, g->descs.Gpu(), kImageDescs);
        dkCmdBufBindSamplerDescriptorSet(c, g->descs.Gpu() + kImageDescs * sizeof(DkImageDescriptor), kSamplerDescs);
        g->dirty &= ~Context::kDirtyDescSets;
    }
    BindTargets();
    if (g->dirty & Context::kDirtyViewport) {
        const DkViewport v{float(g->vp[0]), float(g->vp[1]), float(std::max(g->vp[2], 1)), float(std::max(g->vp[3], 1)),
                           std::clamp(g->dnear, 0.0f, 1.0f), std::clamp(g->dfar, 0.0f, 1.0f)};
        dkCmdBufSetViewports(c, 0, &v, 1);
        g->dirty &= ~Context::kDirtyViewport;
    }
    if (g->dirty & Context::kDirtyScissor) {
        DkScissor s{0, 0, 0xFFFF, 0xFFFF};
        if (g->scissor_test) {
            const int x0 = std::max(g->sc[0], 0), y0 = std::max(g->sc[1], 0);
            const int x1 = std::max(g->sc[0] + g->sc[2], x0), y1 = std::max(g->sc[1] + g->sc[3], y0);
            s = {uint32_t(x0), uint32_t(y0), uint32_t(x1 - x0), uint32_t(y1 - y0)};
        }
        dkCmdBufSetScissors(c, 0, &s, 1);
        g->dirty &= ~Context::kDirtyScissor;
    }
    if (g->dirty & Context::kDirtyMultisample) {
        DkMultisampleState ms;
        dkMultisampleStateDefaults(&ms);
        const DkMsMode mode = g->target_samples >= 8 ? DkMsMode_8x : g->target_samples >= 4 ? DkMsMode_4x
                              : g->target_samples >= 2 ? DkMsMode_2x : DkMsMode_1x;
        ms.mode = mode;
        ms.rasterizerMode = mode;
        ms.alphaToCoverageEnable = g->sample_alpha;
        dkMultisampleStateSetLocations(&ms, nullptr, 0);
        dkCmdBufBindMultisampleState(c, &ms);
        g->dirty &= ~Context::kDirtyMultisample;
    }
    if (!draw) return true;

    if (g->dirty & Context::kDirtyShaders) {
        const DkShader* sh[2] = {&p->shaders[0], &p->shaders[1]};
        dkCmdBufBindShaders(c, DkStageFlag_GraphicsMask, sh, 2);
        g->dirty &= ~Context::kDirtyShaders;
        g->dirty |= Context::kDirtyUbo | Context::kDirtyTextures;
    }
    if (g->dirty & Context::kDirtyRaster) {
        DkRasterizerState r;
        dkRasterizerStateDefaults(&r);
        r.cullMode = !g->cull ? DkFace_None : g->cull_face == GL_FRONT ? DkFace_Front
                     : g->cull_face == GL_FRONT_AND_BACK                ? DkFace_FrontAndBack
                                                                        : DkFace_Back;
        r.frontFace = g->front_face == GL_CW ? DkFrontFace_CW : DkFrontFace_CCW;
        r.provokingVertex = DkProvokingVertex_Last;
        r.depthBiasEnableMask = g->poffset ? DkPolygonFlag_Fill : 0;
        dkCmdBufBindRasterizerState(c, &r);
        g->dirty &= ~Context::kDirtyRaster;
    }
    if (g->dirty & Context::kDirtyColor) {
        DkColorState cs;
        dkColorStateDefaults(&cs);
        cs.blendEnableMask = g->blend ? 1 : 0;
        dkCmdBufBindColorState(c, &cs);
        DkColorWriteState cw;
        dkColorWriteStateDefaults(&cw);
        const uint32_t m = (g->cmask[0] ? DkColorMask_R : 0) | (g->cmask[1] ? DkColorMask_G : 0) |
                           (g->cmask[2] ? DkColorMask_B : 0) | (g->cmask[3] ? DkColorMask_A : 0);
        dkColorWriteStateSetMask(&cw, 0, m);
        dkCmdBufBindColorWriteState(c, &cw);
        g->dirty &= ~Context::kDirtyColor;
    }
    if (g->dirty & Context::kDirtyBlend) {
        DkBlendState b;
        dkBlendStateDefaults(&b);
        dkBlendStateSetOps(&b, BlendOp(g->beq_rgb), BlendOp(g->beq_a));
        dkBlendStateSetFactors(&b, BlendFactor(g->bsrc_rgb), BlendFactor(g->bdst_rgb), BlendFactor(g->bsrc_a), BlendFactor(g->bdst_a));
        dkCmdBufBindBlendStates(c, 0, &b, 1);
        g->dirty &= ~Context::kDirtyBlend;
    }
    if (g->dirty & Context::kDirtyBlendConst) {
        dkCmdBufSetBlendConst(c, g->bcolor[0], g->bcolor[1], g->bcolor[2], g->bcolor[3]);
        g->dirty &= ~Context::kDirtyBlendConst;
    }
    if (g->dirty & Context::kDirtyDepth) {
        DkDepthStencilState d;
        dkDepthStencilStateDefaults(&d);
        const bool has_depth = g->targets_have_depth;
        d.depthTestEnable = g->depth_test && has_depth;
        d.depthWriteEnable = g->depth_test && g->dmask && has_depth;  // GL: no depth writes without the test
        d.depthCompareOp = Compare(g->dfunc);
        d.stencilTestEnable = g->stencil_test && has_depth;
        d.stencilFrontFailOp = StencilOp(g->sfront.fail);
        d.stencilFrontDepthFailOp = StencilOp(g->sfront.zfail);
        d.stencilFrontPassOp = StencilOp(g->sfront.pass);
        d.stencilFrontCompareOp = Compare(g->sfront.func);
        d.stencilBackFailOp = StencilOp(g->sback.fail);
        d.stencilBackDepthFailOp = StencilOp(g->sback.zfail);
        d.stencilBackPassOp = StencilOp(g->sback.pass);
        d.stencilBackCompareOp = Compare(g->sback.func);
        dkCmdBufBindDepthStencilState(c, &d);
        g->dirty &= ~Context::kDirtyDepth;
    }
    if (g->dirty & Context::kDirtyStencilRef) {
        dkCmdBufSetStencil(c, DkFace_Front, uint8_t(g->sfront.wmask), uint8_t(g->sfront.ref), uint8_t(g->sfront.mask));
        dkCmdBufSetStencil(c, DkFace_Back, uint8_t(g->sback.wmask), uint8_t(g->sback.ref), uint8_t(g->sback.mask));
        g->dirty &= ~Context::kDirtyStencilRef;
    }
    if (g->dirty & Context::kDirtyDepthBias) {
        dkCmdBufSetDepthBias(c, g->punits, 0.0f, g->pfactor);
        g->dirty &= ~Context::kDirtyDepthBias;
    }
    if (g->dirty & Context::kDirtyLineWidth) {
        dkCmdBufSetLineWidth(c, g->line_width);
        g->dirty &= ~Context::kDirtyLineWidth;
    }
    if (p->ubo) {
        const uint32_t ubo_size = AlignUp(p->meta.block_size, DK_UNIFORM_BUF_ALIGNMENT);
        if (g->dirty & Context::kDirtyUbo) {
            dkCmdBufBindUniformBuffer(c, DkStage_Vertex, dkglsl::kLooseBinding, p->ubo.Gpu(), ubo_size);
            dkCmdBufBindUniformBuffer(c, DkStage_Fragment, dkglsl::kLooseBinding, p->ubo.Gpu(), ubo_size);
            g->dirty &= ~Context::kDirtyUbo;
        }
        if (p->dirty_lo < p->dirty_hi) {
            // the bytes glUniform* changed, written by the GPU in order with the draws (at most
            // 0x7FFC bytes a push)
            uint32_t lo = p->dirty_lo & ~3u;
            const uint32_t hi = std::min<uint32_t>(AlignUp(p->dirty_hi, 4), p->meta.block_size);
            while (lo < hi) {
                const uint32_t n = std::min<uint32_t>(hi - lo, 0x7FFC);
                dkCmdBufPushConstants(c, p->ubo.Gpu(), ubo_size, lo, n, p->data.data() + lo);
                lo += n;
            }
            p->dirty_lo = ~0u, p->dirty_hi = 0;
        }
    }
    if (g->dirty & Context::kDirtyTextures) {
        for (int i = 0; i < nbound; i++) {
            if (!bound[i].st) continue;
            dkCmdBufBindTexture(c, DkStage_Fragment, uint32_t(bound[i].binding), bound[i].handle);
            if (p->meta.vs_samplers) dkCmdBufBindTexture(c, DkStage_Vertex, uint32_t(bound[i].binding), bound[i].handle);
        }
        g->dirty &= ~Context::kDirtyTextures;
    }
    for (int i = 0; i < nbound; i++)
        if (bound[i].st) bound[i].st->use_epoch = g->epoch;
    return true;
}

DkPrimitive Primitive(GLenum mode) { return mode <= GL_TRIANGLE_FAN ? DkPrimitive(mode) : DkPrimitive_Triangles; }

bool AnyClientArray() {
    for (const AttribState& a : g->attribs)
        if (a.on && !a.buffer && a.ptr) return true;
    return false;
}

// ------------------------------------------------------------------------------------------ framebuffers

Storage* ReadColor() {
    if (!g->fb_read) return WindowImage();
    auto it = g->framebuffers.find(g->fb_read);
    return it == g->framebuffers.end() ? nullptr : AttachmentStorage(it->second.color);
}

Storage* DrawColor() {
    if (!g->fb_draw) return WindowImage();
    auto it = g->framebuffers.find(g->fb_draw);
    return it == g->framebuffers.end() ? nullptr : AttachmentStorage(it->second.color);
}

void Blit(Storage* src, Storage* dst, GLint sx0, GLint sy0, GLint sx1, GLint sy1, GLint dx0, GLint dy0, GLint dx1, GLint dy1, bool linear) {
    if (!src || !dst) return;
    uint32_t flags = linear ? DkBlitFlag_FilterLinear : DkBlitFlag_FilterNearest;
    if ((sx1 < sx0) != (dx1 < dx0)) flags |= DkBlitFlag_FlipX;
    if ((sy1 < sy0) != (dy1 < dy0)) flags |= DkBlitFlag_FlipY;
    auto norm = [](GLint& a, GLint& b) {
        if (b < a) std::swap(a, b);
    };
    norm(sx0, sx1), norm(sy0, sy1), norm(dx0, dx1), norm(dy0, dy1);
    auto clip = [](GLint& a, GLint& b, uint32_t size) {
        a = std::clamp<GLint>(a, 0, GLint(size));
        b = std::clamp<GLint>(b, 0, GLint(size));
    };
    clip(sx0, sx1, src->w), clip(sy0, sy1, src->h), clip(dx0, dx1, dst->w), clip(dy0, dy1, dst->h);
    if (sx1 <= sx0 || sy1 <= sy0 || dx1 <= dx0 || dy1 <= dy0) return;
    BeforeTransfer();
    DkImageView a = View(src), b = View(dst);
    if (src->samples > 1) {
        // a multisampled picture: resolved (whole images of the same size, as the anti-aliasing uses it)
        if (dst->samples <= 1 && src->w == dst->w && src->h == dst->h) dkCmdBufResolveImage(Cmd(), &a, &b);
        AfterTransfer(src, dst);
        return;
    }
    const DkImageRect sr{uint32_t(sx0), uint32_t(sy0), 0, uint32_t(sx1 - sx0), uint32_t(sy1 - sy0), 1};
    const DkImageRect dr{uint32_t(dx0), uint32_t(dy0), 0, uint32_t(dx1 - dx0), uint32_t(dy1 - dy0), 1};
    if (sr.width == dr.width && sr.height == dr.height && !(flags & (DkBlitFlag_FlipX | DkBlitFlag_FlipY)) &&
        src->fmt.bpp == dst->fmt.bpp && src->fmt.compressed == dst->fmt.compressed)
        dkCmdBufCopyImage(Cmd(), &a, &sr, &b, &dr, 0);
    else if (Can2D(src) && Can2D(dst))
        dkCmdBufBlitImage(Cmd(), &a, &sr, &b, &dr, flags, 0);
    else
        Once("a blit between formats the 2D engine does not take");
    AfterTransfer(src, dst);
}

Framebuffer* BoundFb(GLenum target) {
    const GLuint fb = target == GL_READ_FRAMEBUFFER ? g->fb_read : g->fb_draw;
    if (!fb) return nullptr;
    auto it = g->framebuffers.find(fb);
    return it == g->framebuffers.end() ? nullptr : &it->second;
}

// ------------------------------------------------------------------------------------------ GL entry points

#define GLAPI_ static

GLAPI_ void d_glActiveTexture(GLenum t) { g->active = std::min<GLuint>(t - GL_TEXTURE0, kUnits - 1); }

GLAPI_ void d_glAttachShader(GLuint prog, GLuint sh) {
    auto it = g->programs.find(prog);
    auto s = g->shaders.find(sh);
    if (it == g->programs.end() || s == g->shaders.end()) return SetError(GL_INVALID_VALUE);
    if (s->second.type == GL_VERTEX_SHADER) it->second->vs = sh;
    else it->second->fs = sh;
}

GLAPI_ void d_glDetachShader(GLuint prog, GLuint sh) {
    auto it = g->programs.find(prog);
    if (it == g->programs.end()) return;
    if (it->second->vs == sh) it->second->vs = 0;
    if (it->second->fs == sh) it->second->fs = 0;
}

GLAPI_ void d_glBindAttribLocation(GLuint prog, GLuint index, const GLchar* name) {
    auto it = g->programs.find(prog);
    if (it == g->programs.end() || !name || index >= kAttribs) return SetError(GL_INVALID_VALUE);
    it->second->bound[name] = int(index);
}

GLAPI_ void d_glBindBuffer(GLenum target, GLuint b) {
    if (b && !g->buffers_gl.count(b)) g->buffers_gl.emplace(b, Buffer{});
    if (target == GL_ARRAY_BUFFER) g->array_buffer = b;
    else if (target == GL_ELEMENT_ARRAY_BUFFER) g->element_buffer = b;
}

GLuint BufferFor(GLenum target) {
    return target == GL_ARRAY_BUFFER ? g->array_buffer : target == GL_ELEMENT_ARRAY_BUFFER ? g->element_buffer : 0;
}

GLAPI_ void d_glBindFramebuffer(GLenum target, GLuint fb) {
    if (fb && !g->framebuffers.count(fb)) g->framebuffers.emplace(fb, Framebuffer{});
    if (target == GL_FRAMEBUFFER || target == GL_DRAW_FRAMEBUFFER) {
        if (g->fb_draw != fb) g->dirty |= Context::kDirtyTargets | Context::kDirtyDepth;
        g->fb_draw = fb;
    }
    if (target == GL_FRAMEBUFFER || target == GL_READ_FRAMEBUFFER) g->fb_read = fb;
}

GLAPI_ void d_glBindRenderbuffer(GLenum, GLuint rb) {
    if (rb && !g->renderbuffers.count(rb)) g->renderbuffers.emplace(rb, Renderbuffer{});
    g->renderbuffer = rb;
}

GLAPI_ void d_glBindTexture(GLenum target, GLuint t) {
    if (t) {
        auto it = g->textures.find(t);
        if (it == g->textures.end()) it = g->textures.emplace(t, Texture{}).first;
        if (!it->second.target) it->second.target = target;
    }
    Context::Unit& u = g->units[g->active];
    if (target == GL_TEXTURE_2D) u.tex2d = t;
    else if (target == GL_TEXTURE_CUBE_MAP) u.cube = t;
    g->dirty |= Context::kDirtyTextures;
}

GLAPI_ void d_glBlendColor(GLfloat r, GLfloat gg, GLfloat b, GLfloat a) {
    g->bcolor[0] = r, g->bcolor[1] = gg, g->bcolor[2] = b, g->bcolor[3] = a;
    g->dirty |= Context::kDirtyBlendConst;
}
GLAPI_ void d_glBlendEquation(GLenum e) {
    g->beq_rgb = g->beq_a = e;
    g->dirty |= Context::kDirtyBlend;
}
GLAPI_ void d_glBlendEquationSeparate(GLenum rgb, GLenum a) {
    g->beq_rgb = rgb, g->beq_a = a;
    g->dirty |= Context::kDirtyBlend;
}
GLAPI_ void d_glBlendFunc(GLenum s, GLenum d) {
    g->bsrc_rgb = g->bsrc_a = s;
    g->bdst_rgb = g->bdst_a = d;
    g->dirty |= Context::kDirtyBlend;
}
GLAPI_ void d_glBlendFuncSeparate(GLenum sr, GLenum dr, GLenum sa, GLenum da) {
    g->bsrc_rgb = sr, g->bdst_rgb = dr, g->bsrc_a = sa, g->bdst_a = da;
    g->dirty |= Context::kDirtyBlend;
}

GLAPI_ void d_glBlitFramebuffer(GLint sx0, GLint sy0, GLint sx1, GLint sy1, GLint dx0, GLint dy0, GLint dx1, GLint dy1,
                                GLbitfield mask, GLenum filter) {
    if (mask & GL_COLOR_BUFFER_BIT) Blit(ReadColor(), DrawColor(), sx0, sy0, sx1, sy1, dx0, dy0, dx1, dy1, filter == GL_LINEAR);
}

void Respecify(Buffer& b, GLsizeiptr size, const void* data) {
    if (b.mem) {
        Alloc old = b.mem;
        Defer([old] { g->buffers.Put(old); });
    }
    b.size = uint32_t(std::max<GLsizeiptr>(size, 1));
    b.mem = g->buffers.Get(AlignUp(b.size, 256), 256);
    b.used = 0;
    if (!b.mem) {
        b.size = 0;
        SetError(GL_OUT_OF_MEMORY);
        return;
    }
    if (data) std::memcpy(b.mem.Cpu(), data, size_t(size));
    g->dirty |= Context::kDirtyVertex;
}

GLAPI_ void d_glBufferData(GLenum target, GLsizeiptr size, const void* data, GLenum usage) {
    Buffer* b = BufferObj(BufferFor(target));
    if (!b) return SetError(GL_INVALID_OPERATION);
    b->usage = usage;
    Respecify(*b, size, data);
}

GLAPI_ void d_glBufferSubData(GLenum target, GLintptr off, GLsizeiptr size, const void* data) {
    Buffer* b = BufferObj(BufferFor(target));
    if (!b || !b->mem || off < 0 || size < 0 || off + size > GLsizeiptr(b->size)) return SetError(GL_INVALID_VALUE);
    if (!size || !data) return;
    if (b->used > g->done) {
        // The GPU may still read the old bytes (draws recorded or running): the buffer gets new memory
        // and the old one goes once they are done. The whole buffer (glMapBufferOES / glUnmapBufferOES
        // write it whole): the new bytes alone; part of it: the old bytes, then the change.
        if (off == 0 && uint32_t(size) == b->size) return Respecify(*b, size, data);
        std::vector<uint8_t> keep(b->mem.Cpu(), b->mem.Cpu() + b->size);
        Respecify(*b, GLsizeiptr(keep.size()), keep.data());
        if (!b->mem) return;
    }
    std::memcpy(b->mem.Cpu() + off, data, size_t(size));
}

GLAPI_ GLenum d_glCheckFramebufferStatus(GLenum target) {
    Framebuffer* fb = BoundFb(target == GL_FRAMEBUFFER ? GL_DRAW_FRAMEBUFFER : target);
    if (!fb) return GL_FRAMEBUFFER_COMPLETE;
    if (!AttachmentStorage(fb->color) && !AttachmentStorage(fb->depth) && !AttachmentStorage(fb->stencil))
        return GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT;
    return GL_FRAMEBUFFER_COMPLETE;
}

GLAPI_ void d_glClear(GLbitfield mask) {
    if (g->failed) return;
    if (g->pending_transfer) Barrier(DkBarrier_Full, DkInvalidateFlags_Image);
    Prepare(false);
    DkCmdBuf c = Cmd();
    if ((mask & GL_COLOR_BUFFER_BIT) && g->targets_have_color) {
        const uint32_t m = (g->cmask[0] ? 1 : 0) | (g->cmask[1] ? 2 : 0) | (g->cmask[2] ? 4 : 0) | (g->cmask[3] ? 8 : 0);
        if (m) dkCmdBufClearColorFloat(c, 0, m, g->clear_color[0], g->clear_color[1], g->clear_color[2], g->clear_color[3]);
    }
    const bool depth = (mask & GL_DEPTH_BUFFER_BIT) && g->dmask && g->targets_have_depth;
    const uint8_t smask = (mask & GL_STENCIL_BUFFER_BIT) && g->targets_have_depth ? uint8_t(g->sfront.wmask) : 0;
    if (depth || smask) dkCmdBufClearDepthStencil(c, depth, std::clamp(g->clear_depth, 0.0f, 1.0f), smask, uint8_t(g->clear_stencil));
    MarkRendered();
}

GLAPI_ void d_glClearColor(GLfloat r, GLfloat gg, GLfloat b, GLfloat a) {
    g->clear_color[0] = r, g->clear_color[1] = gg, g->clear_color[2] = b, g->clear_color[3] = a;
}
GLAPI_ void d_glClearDepthf(GLfloat d) { g->clear_depth = d; }
GLAPI_ void d_glClearStencil(GLint s) { g->clear_stencil = s; }

GLAPI_ void d_glColorMask(GLboolean r, GLboolean gg, GLboolean b, GLboolean a) {
    g->cmask[0] = r, g->cmask[1] = gg, g->cmask[2] = b, g->cmask[3] = a;
    g->dirty |= Context::kDirtyColor;
}

GLAPI_ void d_glCompileShader(GLuint) {}  // compiled when the program links, both stages together

GLAPI_ void d_glCompressedTexImage2D(GLenum target, GLint level, GLenum internal, GLsizei w, GLsizei h, GLint, GLsizei size,
                                     const void* data) {
    TexImage(target, level, internal, w, h, internal, GL_UNSIGNED_BYTE, data, size_t(size));
}

GLAPI_ void d_glCompressedTexSubImage2D(GLenum target, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum, GLsizei size,
                                        const void* data) {
    uint32_t layer = 0;
    GLenum bind = target;
    if (target >= GL_TEXTURE_CUBE_MAP_POSITIVE_X && target <= GL_TEXTURE_CUBE_MAP_NEGATIVE_Z)
        layer = target - GL_TEXTURE_CUBE_MAP_POSITIVE_X, bind = GL_TEXTURE_CUBE_MAP;
    Texture* t = Bound(bind);
    if (!t || !t->st || level < 0 || uint32_t(level) >= t->st->levels) return SetError(GL_INVALID_OPERATION);
    Upload(t->st.get(), uint32_t(level), layer, uint32_t(x), uint32_t(y), uint32_t(w), uint32_t(h), t->st->fmt, data, size_t(size));
}

// pixels of the read framebuffer into a texture level: a copy (or blit when the formats differ)
void CopyIntoTexture(Texture& t, uint32_t level, uint32_t layer, GLint dx, GLint dy, GLint x, GLint y, GLsizei w, GLsizei h) {
    Storage* src = ReadColor();
    Storage* dst = t.st.get();
    if (!src || !dst || w <= 0 || h <= 0) return;
    x = std::clamp<GLint>(x, 0, GLint(src->w)), y = std::clamp<GLint>(y, 0, GLint(src->h));
    w = std::min<GLsizei>(w, GLsizei(src->w) - x), h = std::min<GLsizei>(h, GLsizei(src->h) - y);
    w = std::min<GLsizei>(w, GLsizei(LevelSize(dst->w, level)) - dx), h = std::min<GLsizei>(h, GLsizei(LevelSize(dst->h, level)) - dy);
    if (w <= 0 || h <= 0) return;
    BeforeTransfer();
    DkImageView a = View(src), b = View(dst, level, layer);
    const DkImageRect sr{uint32_t(x), uint32_t(y), 0, uint32_t(w), uint32_t(h), 1};
    const DkImageRect dr{uint32_t(dx), uint32_t(dy), 0, uint32_t(w), uint32_t(h), 1};
    if (src->fmt.bpp == dst->fmt.bpp && src->fmt.compressed == dst->fmt.compressed && src->fmt.dk != DkImageFormat_BGRA8_Unorm &&
        dst->fmt.dk != DkImageFormat_BGRA8_Unorm)
        dkCmdBufCopyImage(Cmd(), &a, &sr, &b, &dr, 0);
    else if (Can2D(src) && Can2D(dst))
        dkCmdBufBlitImage(Cmd(), &a, &sr, &b, &dr, DkBlitFlag_FilterNearest, 0);
    else
        Once("glCopyTexImage2D into a format the 2D engine does not take");
    AfterTransfer(src, dst);
    g->dirty |= Context::kDirtyTextures;
}

GLAPI_ void d_glCopyTexImage2D(GLenum target, GLint level, GLenum internal, GLint x, GLint y, GLsizei w, GLsizei h, GLint) {
    TexImage(target, level, internal, w, h, internal, GL_UNSIGNED_BYTE, nullptr, 0);
    uint32_t layer = 0;
    GLenum bind = target;
    if (target >= GL_TEXTURE_CUBE_MAP_POSITIVE_X && target <= GL_TEXTURE_CUBE_MAP_NEGATIVE_Z)
        layer = target - GL_TEXTURE_CUBE_MAP_POSITIVE_X, bind = GL_TEXTURE_CUBE_MAP;
    if (Texture* t = Bound(bind)) CopyIntoTexture(*t, uint32_t(std::max(level, 0)), layer, 0, 0, x, y, w, h);
}

GLAPI_ void d_glCopyTexSubImage2D(GLenum target, GLint level, GLint dx, GLint dy, GLint x, GLint y, GLsizei w, GLsizei h) {
    uint32_t layer = 0;
    GLenum bind = target;
    if (target >= GL_TEXTURE_CUBE_MAP_POSITIVE_X && target <= GL_TEXTURE_CUBE_MAP_NEGATIVE_Z)
        layer = target - GL_TEXTURE_CUBE_MAP_POSITIVE_X, bind = GL_TEXTURE_CUBE_MAP;
    Texture* t = Bound(bind);
    if (!t || !t->st) return SetError(GL_INVALID_OPERATION);
    CopyIntoTexture(*t, uint32_t(std::max(level, 0)), layer, dx, dy, x, y, w, h);
}

GLAPI_ GLuint d_glCreateProgram() {
    const GLuint n = g->next_obj++;
    g->programs[n] = std::make_unique<Program>();
    return n;
}

GLAPI_ GLuint d_glCreateShader(GLenum type) {
    const GLuint n = g->next_obj++;
    g->shaders[n] = Shader{type, {}, false};
    return n;
}

GLAPI_ void d_glCullFace(GLenum f) {
    g->cull_face = f;
    g->dirty |= Context::kDirtyRaster;
}

GLAPI_ void d_glDeleteBuffers(GLsizei n, const GLuint* b) {
    for (GLsizei i = 0; i < n; i++) {
        auto it = g->buffers_gl.find(b[i]);
        if (it == g->buffers_gl.end()) continue;
        Alloc m = it->second.mem;
        if (m) Defer([m] { g->buffers.Put(m); });
        g->buffers_gl.erase(it);
        if (g->array_buffer == b[i]) g->array_buffer = 0;
        if (g->element_buffer == b[i]) g->element_buffer = 0;
        for (AttribState& a : g->attribs)
            if (a.buffer == b[i]) a.buffer = 0, a.ptr = nullptr;
    }
    g->dirty |= Context::kDirtyVertex;
}

GLAPI_ void d_glDeleteFramebuffers(GLsizei n, const GLuint* f) {
    for (GLsizei i = 0; i < n; i++) {
        if (!f[i]) continue;
        g->framebuffers.erase(f[i]);
        if (g->fb_draw == f[i]) g->fb_draw = 0, g->dirty |= Context::kDirtyTargets;
        if (g->fb_read == f[i]) g->fb_read = 0;
    }
}

GLAPI_ void d_glDeleteRenderbuffers(GLsizei n, const GLuint* r) {
    for (GLsizei i = 0; i < n; i++) {
        g->renderbuffers.erase(r[i]);
        if (g->renderbuffer == r[i]) g->renderbuffer = 0;
    }
    g->dirty |= Context::kDirtyTargets;
}

GLAPI_ void d_glDeleteProgram(GLuint p) {
    if (!p) return;
    if (g->program == p) {
        // GL keeps the program in use until another is chosen
        auto it = g->programs.find(p);
        if (it != g->programs.end()) it->second->deleted = true;
        return;
    }
    g->programs.erase(p);
}

GLAPI_ void d_glDeleteShader(GLuint s) { g->shaders.erase(s); }

GLAPI_ void d_glDeleteTextures(GLsizei n, const GLuint* t) {
    for (GLsizei i = 0; i < n; i++) {
        if (!t[i]) continue;
        g->textures.erase(t[i]);
        for (Context::Unit& u : g->units) {
            if (u.tex2d == t[i]) u.tex2d = 0;
            if (u.cube == t[i]) u.cube = 0;
        }
    }
    g->dirty |= Context::kDirtyTextures | Context::kDirtyTargets;
}

GLAPI_ void d_glDepthFunc(GLenum f) {
    g->dfunc = f;
    g->dirty |= Context::kDirtyDepth;
}
GLAPI_ void d_glDepthMask(GLboolean m) {
    g->dmask = m;
    g->dirty |= Context::kDirtyDepth;
}
GLAPI_ void d_glDepthRangef(GLfloat n, GLfloat f) {
    g->dnear = n, g->dfar = f;
    g->dirty |= Context::kDirtyViewport;
}

void SetCap(GLenum cap, bool on) {
    switch (cap) {
        case GL_BLEND: g->blend = on, g->dirty |= Context::kDirtyColor; break;
        case GL_DEPTH_TEST: g->depth_test = on, g->dirty |= Context::kDirtyDepth; break;
        case GL_STENCIL_TEST: g->stencil_test = on, g->dirty |= Context::kDirtyDepth; break;
        case GL_CULL_FACE: g->cull = on, g->dirty |= Context::kDirtyRaster; break;
        case GL_SCISSOR_TEST: g->scissor_test = on, g->dirty |= Context::kDirtyScissor; break;
        case GL_POLYGON_OFFSET_FILL: g->poffset = on, g->dirty |= Context::kDirtyRaster; break;
        case GL_DITHER: g->dither = on; break;
        case GL_SAMPLE_COVERAGE: g->sample_coverage = on; break;
        case GL_SAMPLE_ALPHA_TO_COVERAGE: g->sample_alpha = on, g->dirty |= Context::kDirtyMultisample; break;
        default: SetError(GL_INVALID_ENUM); break;
    }
}
GLAPI_ void d_glDisable(GLenum cap) { SetCap(cap, false); }
GLAPI_ void d_glEnable(GLenum cap) { SetCap(cap, true); }

GLAPI_ GLboolean d_glIsEnabled(GLenum cap) {
    switch (cap) {
        case GL_BLEND: return g->blend;
        case GL_DEPTH_TEST: return g->depth_test;
        case GL_STENCIL_TEST: return g->stencil_test;
        case GL_CULL_FACE: return g->cull;
        case GL_SCISSOR_TEST: return g->scissor_test;
        case GL_POLYGON_OFFSET_FILL: return g->poffset;
        case GL_DITHER: return g->dither;
        case GL_SAMPLE_COVERAGE: return g->sample_coverage;
        case GL_SAMPLE_ALPHA_TO_COVERAGE: return g->sample_alpha;
        default: return GL_FALSE;
    }
}

GLAPI_ void d_glDisableVertexAttribArray(GLuint i) {
    if (i < kAttribs) g->attribs[i].on = false;
}
GLAPI_ void d_glEnableVertexAttribArray(GLuint i) {
    if (i < kAttribs) g->attribs[i].on = true;
}

void Draw(GLenum mode, uint32_t first, uint32_t count) {
    if (!count || !Prepare(true)) return;
    const bool client = AnyClientArray();
    VertexRange r{client ? first : 0, client ? count : 0};
    if (!BindVertices(r)) return;
    dkCmdBufDraw(Cmd(), Primitive(mode), count, 1, client ? 0 : first, 0);
    g->draws++;
    MarkRendered();
}

GLAPI_ void d_glDrawArrays(GLenum mode, GLint first, GLsizei count) {
    if (first < 0 || count < 0) return SetError(GL_INVALID_VALUE);
    Draw(mode, uint32_t(first), uint32_t(count));
}

GLAPI_ void d_glDrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices) {
    if (count <= 0) return;
    const uint32_t isize = type == GL_UNSIGNED_INT ? 4 : type == GL_UNSIGNED_SHORT ? 2 : 1;
    const DkIdxFormat f = isize == 4 ? DkIdxFormat_Uint32 : isize == 2 ? DkIdxFormat_Uint16 : DkIdxFormat_Uint8;
    // the index data: in the element buffer (an offset) or in client memory
    const uint8_t* cpu = nullptr;
    DkGpuAddr gpu = 0;
    Buffer* ib = BufferObj(g->element_buffer);
    if (ib) {
        const uintptr_t off = reinterpret_cast<uintptr_t>(indices);
        if (!ib->mem || off + uint64_t(count) * isize > ib->size) return SetError(GL_INVALID_OPERATION);
        cpu = ib->mem.Cpu() + off;
        gpu = ib->mem.Gpu() + off;
    } else if (indices) {
        cpu = static_cast<const uint8_t*>(indices);
    } else {
        return;
    }
    if (!Prepare(true)) return;
    const bool client = AnyClientArray();
    VertexRange r;
    int32_t base = 0;
    if (client) {
        // the vertices the indices reach, copied: [min, max], indices offset by -min
        uint32_t lo = ~0u, hi = 0;
        for (GLsizei i = 0; i < count; i++) {
            const uint32_t v = isize == 4 ? reinterpret_cast<const uint32_t*>(cpu)[i]
                               : isize == 2 ? reinterpret_cast<const uint16_t*>(cpu)[i] : cpu[i];
            lo = std::min(lo, v), hi = std::max(hi, v);
        }
        r = {lo, hi - lo + 1};
        base = -int32_t(lo);
    }
    if (!BindVertices(r)) return;
    if (!ib) {
        Alloc st = StreamGet(uint32_t(count) * isize, 16);
        if (!st) return;
        std::memcpy(st.Cpu(), cpu, size_t(count) * isize);
        gpu = st.Gpu();
    } else {
        ib->used = g->serial;
    }
    DkCmdBuf c = Cmd();
    dkCmdBufBindIdxBuffer(c, f, gpu);
    dkCmdBufDrawIndexed(c, Primitive(mode), uint32_t(count), 1, 0, base, 0);
    g->draws++;
    MarkRendered();
}

GLAPI_ void d_glFinish() {
    Idle();
    FlushCache(false);
}
GLAPI_ void d_glFlush() { Submit(); }

GLAPI_ void d_glFramebufferRenderbuffer(GLenum target, GLenum attachment, GLenum, GLuint rb) {
    Framebuffer* fb = BoundFb(target == GL_FRAMEBUFFER ? GL_DRAW_FRAMEBUFFER : target);
    if (!fb) return SetError(GL_INVALID_OPERATION);
    Attachment a;
    if (rb) a.kind = Attachment::kRb, a.name = rb;
    if (attachment == GL_COLOR_ATTACHMENT0) fb->color = a;
    else if (attachment == GL_DEPTH_ATTACHMENT) fb->depth = a;
    else if (attachment == GL_STENCIL_ATTACHMENT) fb->stencil = a;
    g->dirty |= Context::kDirtyTargets | Context::kDirtyDepth;
}

GLAPI_ void d_glFramebufferTexture2D(GLenum target, GLenum attachment, GLenum textarget, GLuint tex, GLint level) {
    Framebuffer* fb = BoundFb(target == GL_FRAMEBUFFER ? GL_DRAW_FRAMEBUFFER : target);
    if (!fb) return SetError(GL_INVALID_OPERATION);
    Attachment a;
    if (tex) {
        a.kind = Attachment::kTex, a.name = tex, a.level = level;
        if (textarget >= GL_TEXTURE_CUBE_MAP_POSITIVE_X && textarget <= GL_TEXTURE_CUBE_MAP_NEGATIVE_Z)
            a.layer = textarget - GL_TEXTURE_CUBE_MAP_POSITIVE_X;
    }
    if (attachment == GL_COLOR_ATTACHMENT0) fb->color = a;
    else if (attachment == GL_DEPTH_ATTACHMENT) fb->depth = a;
    else if (attachment == GL_STENCIL_ATTACHMENT) fb->stencil = a;
    g->dirty |= Context::kDirtyTargets | Context::kDirtyDepth;
}

GLAPI_ void d_glFrontFace(GLenum f) {
    g->front_face = f;
    g->dirty |= Context::kDirtyRaster;
}

// GLES lets a program choose its names; glGen* gives unused ones
template <class Map>
GLuint FreeName(Map& m, GLuint& next) {
    while (m.count(next) || !next) next++;
    return next++;
}

GLAPI_ void d_glGenBuffers(GLsizei n, GLuint* o) {
    for (GLsizei i = 0; i < n; i++) g->buffers_gl.emplace(o[i] = FreeName(g->buffers_gl, g->next_buf), Buffer{});
}
GLAPI_ void d_glGenFramebuffers(GLsizei n, GLuint* o) {
    for (GLsizei i = 0; i < n; i++) g->framebuffers.emplace(o[i] = FreeName(g->framebuffers, g->next_fb), Framebuffer{});
}
GLAPI_ void d_glGenRenderbuffers(GLsizei n, GLuint* o) {
    for (GLsizei i = 0; i < n; i++) g->renderbuffers.emplace(o[i] = FreeName(g->renderbuffers, g->next_rb), Renderbuffer{});
}
GLAPI_ void d_glGenTextures(GLsizei n, GLuint* o) {
    for (GLsizei i = 0; i < n; i++) g->textures.emplace(o[i] = FreeName(g->textures, g->next_tex), Texture{});
}

GLAPI_ void d_glGenerateMipmap(GLenum target) {
    Texture* t = Bound(target);
    if (!t || !t->st) return SetError(GL_INVALID_OPERATION);
    Storage* s = t->st.get();
    if (s->fmt.compressed || !Can2D(s)) return;  // the GPU makes the levels with its 2D engine
    const uint32_t want = MipCount(s->w, s->h);
    if (s->levels < want) {
        if (!Grow(*t, s->fmt, s->w, s->h, want)) return;
        s = t->st.get();
    }
    const uint32_t layers = s->type == DkImageType_Cubemap ? 6 : 1;
    for (uint32_t l = 1; l < s->levels; l++) {
        BeforeTransfer();
        for (uint32_t layer = 0; layer < layers; layer++) {
            DkImageView a = View(s, l - 1, layer), b = View(s, l, layer);
            const DkImageRect sr{0, 0, 0, LevelSize(s->w, l - 1), LevelSize(s->h, l - 1), 1};
            const DkImageRect dr{0, 0, 0, LevelSize(s->w, l), LevelSize(s->h, l), 1};
            dkCmdBufBlitImage(Cmd(), &a, &sr, &b, &dr, DkBlitFlag_FilterLinear, 0);
        }
        AfterTransfer(s);
        t->given |= 1u << l;
    }
    g->dirty |= Context::kDirtyTextures;
}

GLAPI_ GLenum d_glGetError() {
    const GLenum e = g->error;
    g->error = GL_NO_ERROR;
    return e;
}

// ---- state queries

const GLenum kCompressedFormats[] = {GL_ETC1_RGB8_X, GL_COMPRESSED_RGB_S3TC_DXT1_EXT, GL_COMPRESSED_RGBA_S3TC_DXT1_EXT,
                                     GL_COMPRESSED_RGBA_S3TC_DXT3_X, GL_COMPRESSED_RGBA_S3TC_DXT5_X};

// The value(s) of an integer state; false when it isn't one.
bool IntState(GLenum what, GLint* v) {
    switch (what) {
        case GL_VIEWPORT: std::copy(g->vp, g->vp + 4, v); return true;
        case GL_SCISSOR_BOX: std::copy(g->sc, g->sc + 4, v); return true;
        case GL_CURRENT_PROGRAM: *v = GLint(g->program); return true;
        case GL_ARRAY_BUFFER_BINDING: *v = GLint(g->array_buffer); return true;
        case GL_ELEMENT_ARRAY_BUFFER_BINDING: *v = GLint(g->element_buffer); return true;
        case GL_FRAMEBUFFER_BINDING: *v = GLint(g->fb_draw); return true;
        case GL_READ_FRAMEBUFFER_BINDING: *v = GLint(g->fb_read); return true;
        case GL_RENDERBUFFER_BINDING: *v = GLint(g->renderbuffer); return true;
        case GL_TEXTURE_BINDING_2D: *v = GLint(g->units[g->active].tex2d); return true;
        case GL_TEXTURE_BINDING_CUBE_MAP: *v = GLint(g->units[g->active].cube); return true;
        case GL_ACTIVE_TEXTURE: *v = GLint(GL_TEXTURE0 + g->active); return true;
        case GL_UNPACK_ALIGNMENT: *v = g->unpack_align; return true;
        case GL_PACK_ALIGNMENT: *v = g->pack_align; return true;
        case GL_MAX_TEXTURE_SIZE:
        case GL_MAX_CUBE_MAP_TEXTURE_SIZE:
        case GL_MAX_RENDERBUFFER_SIZE: *v = 16384; return true;
        case GL_MAX_VIEWPORT_DIMS: v[0] = v[1] = 16384; return true;
        case GL_MAX_VERTEX_ATTRIBS: *v = kAttribs; return true;
        case GL_MAX_TEXTURE_IMAGE_UNITS:
        case GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS: *v = kUnits; return true;
        case GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS: *v = 2 * kUnits; return true;
        case GL_MAX_VERTEX_UNIFORM_VECTORS:
        case GL_MAX_FRAGMENT_UNIFORM_VECTORS: *v = 1024; return true;
        case GL_MAX_VARYING_VECTORS: *v = 31; return true;
        case GL_MAX_SAMPLES: *v = 8; return true;
        case GL_SUBPIXEL_BITS: *v = 8; return true;
        case GL_RED_BITS:
        case GL_GREEN_BITS:
        case GL_BLUE_BITS:
        case GL_ALPHA_BITS:
        case GL_STENCIL_BITS: *v = 8; return true;
        case GL_DEPTH_BITS: *v = 24; return true;
        case GL_SAMPLE_BUFFERS: *v = 0; return true;
        case GL_SAMPLES: *v = 0; return true;
        case GL_DEPTH_FUNC: *v = GLint(g->dfunc); return true;
        case GL_CULL_FACE_MODE: *v = GLint(g->cull_face); return true;
        case GL_FRONT_FACE: *v = GLint(g->front_face); return true;
        case GL_BLEND_SRC_RGB: *v = GLint(g->bsrc_rgb); return true;
        case GL_BLEND_DST_RGB: *v = GLint(g->bdst_rgb); return true;
        case GL_BLEND_SRC_ALPHA: *v = GLint(g->bsrc_a); return true;
        case GL_BLEND_DST_ALPHA: *v = GLint(g->bdst_a); return true;
        case GL_BLEND_EQUATION_RGB: *v = GLint(g->beq_rgb); return true;
        case GL_BLEND_EQUATION_ALPHA: *v = GLint(g->beq_a); return true;
        case GL_STENCIL_FUNC: *v = GLint(g->sfront.func); return true;
        case GL_STENCIL_REF: *v = g->sfront.ref; return true;
        case GL_STENCIL_VALUE_MASK: *v = GLint(g->sfront.mask); return true;
        case GL_STENCIL_WRITEMASK: *v = GLint(g->sfront.wmask); return true;
        case GL_STENCIL_FAIL: *v = GLint(g->sfront.fail); return true;
        case GL_STENCIL_PASS_DEPTH_FAIL: *v = GLint(g->sfront.zfail); return true;
        case GL_STENCIL_PASS_DEPTH_PASS: *v = GLint(g->sfront.pass); return true;
        case GL_STENCIL_BACK_FUNC: *v = GLint(g->sback.func); return true;
        case GL_STENCIL_BACK_REF: *v = g->sback.ref; return true;
        case GL_STENCIL_BACK_VALUE_MASK: *v = GLint(g->sback.mask); return true;
        case GL_STENCIL_BACK_WRITEMASK: *v = GLint(g->sback.wmask); return true;
        case GL_STENCIL_BACK_FAIL: *v = GLint(g->sback.fail); return true;
        case GL_STENCIL_BACK_PASS_DEPTH_FAIL: *v = GLint(g->sback.zfail); return true;
        case GL_STENCIL_BACK_PASS_DEPTH_PASS: *v = GLint(g->sback.pass); return true;
        case GL_STENCIL_CLEAR_VALUE: *v = g->clear_stencil; return true;
        case GL_GENERATE_MIPMAP_HINT: *v = GLint(g->mipmap_hint); return true;
        case GL_NUM_COMPRESSED_TEXTURE_FORMATS: *v = GLint(sizeof kCompressedFormats / sizeof kCompressedFormats[0]); return true;
        case GL_COMPRESSED_TEXTURE_FORMATS:
            for (GLenum f : kCompressedFormats) *v++ = GLint(f);
            return true;
        case GL_NUM_SHADER_BINARY_FORMATS: *v = 0; return true;
        case GL_IMPLEMENTATION_COLOR_READ_FORMAT: *v = GL_RGBA; return true;
        case GL_IMPLEMENTATION_COLOR_READ_TYPE: *v = GL_UNSIGNED_BYTE; return true;
        default: return false;
    }
}

bool FloatState(GLenum what, GLfloat* v) {
    switch (what) {
        case GL_COLOR_CLEAR_VALUE: std::copy(g->clear_color, g->clear_color + 4, v); return true;
        case GL_BLEND_COLOR: std::copy(g->bcolor, g->bcolor + 4, v); return true;
        case GL_DEPTH_RANGE: v[0] = g->dnear, v[1] = g->dfar; return true;
        case GL_DEPTH_CLEAR_VALUE: *v = g->clear_depth; return true;
        case GL_LINE_WIDTH: *v = g->line_width; return true;
        case GL_POLYGON_OFFSET_FACTOR: *v = g->pfactor; return true;
        case GL_POLYGON_OFFSET_UNITS: *v = g->punits; return true;
        case GL_ALIASED_LINE_WIDTH_RANGE: v[0] = 1.0f, v[1] = 64.0f; return true;
        case GL_ALIASED_POINT_SIZE_RANGE: v[0] = 1.0f, v[1] = 2047.0f; return true;
        case GL_MAX_TEXTURE_MAX_ANISOTROPY_X: *v = 16.0f; return true;
        case GL_SAMPLE_COVERAGE_VALUE: *v = 1.0f; return true;
        default: return false;
    }
}

bool BoolState(GLenum what, GLboolean* v) {
    switch (what) {
        case GL_COLOR_WRITEMASK:
            for (int i = 0; i < 4; i++) v[i] = g->cmask[i];
            return true;
        case GL_DEPTH_WRITEMASK: *v = g->dmask; return true;
        case GL_SAMPLE_COVERAGE_INVERT: *v = GL_FALSE; return true;
        case GL_SHADER_COMPILER: *v = GL_TRUE; return true;
        default: {
            const GLboolean e = d_glIsEnabled(what);
            *v = e;
            return what == GL_BLEND || what == GL_DEPTH_TEST || what == GL_STENCIL_TEST || what == GL_CULL_FACE ||
                   what == GL_SCISSOR_TEST || what == GL_POLYGON_OFFSET_FILL || what == GL_DITHER ||
                   what == GL_SAMPLE_COVERAGE || what == GL_SAMPLE_ALPHA_TO_COVERAGE;
        }
    }
}

GLAPI_ void d_glGetIntegerv(GLenum what, GLint* v) {
    if (IntState(what, v)) return;
    GLfloat f[4];
    if (FloatState(what, f)) {
        const int n = (what == GL_COLOR_CLEAR_VALUE || what == GL_BLEND_COLOR) ? 4 : (what == GL_DEPTH_RANGE || what == GL_ALIASED_LINE_WIDTH_RANGE || what == GL_ALIASED_POINT_SIZE_RANGE) ? 2 : 1;
        for (int i = 0; i < n; i++) v[i] = GLint(std::lround(f[i]));
        return;
    }
    GLboolean b[4];
    if (BoolState(what, b)) {
        const int n = what == GL_COLOR_WRITEMASK ? 4 : 1;
        for (int i = 0; i < n; i++) v[i] = b[i];
        return;
    }
    *v = 0;
    SetError(GL_INVALID_ENUM);
}

GLAPI_ void d_glGetFloatv(GLenum what, GLfloat* v) {
    if (FloatState(what, v)) return;
    GLint i[64];
    if (IntState(what, i)) {
        const int n = (what == GL_VIEWPORT || what == GL_SCISSOR_BOX) ? 4 : what == GL_MAX_VIEWPORT_DIMS ? 2 : 1;
        for (int k = 0; k < n; k++) v[k] = float(i[k]);
        return;
    }
    GLboolean b[4];
    if (BoolState(what, b)) {
        const int n = what == GL_COLOR_WRITEMASK ? 4 : 1;
        for (int k = 0; k < n; k++) v[k] = b[k] ? 1.0f : 0.0f;
        return;
    }
    *v = 0.0f;
}

GLAPI_ void d_glGetBooleanv(GLenum what, GLboolean* v) {
    if (BoolState(what, v)) return;
    GLint i[64];
    if (IntState(what, i)) {
        const int n = (what == GL_VIEWPORT || what == GL_SCISSOR_BOX) ? 4 : what == GL_MAX_VIEWPORT_DIMS ? 2 : 1;
        for (int k = 0; k < n; k++) v[k] = i[k] != 0;
        return;
    }
    GLfloat f[4];
    if (FloatState(what, f)) {
        *v = f[0] != 0.0f;
        return;
    }
    *v = GL_FALSE;
}

GLAPI_ void d_glGetBufferParameteriv(GLenum target, GLenum what, GLint* v) {
    Buffer* b = BufferObj(BufferFor(target));
    if (!b) return SetError(GL_INVALID_OPERATION);
    *v = what == GL_BUFFER_SIZE ? GLint(b->size) : what == GL_BUFFER_USAGE ? GLint(b->usage) : 0;
}

GLAPI_ void d_glGetRenderbufferParameteriv(GLenum, GLenum what, GLint* v) {
    auto it = g->renderbuffers.find(g->renderbuffer);
    if (it == g->renderbuffers.end()) return SetError(GL_INVALID_OPERATION);
    const Renderbuffer& r = it->second;
    switch (what) {
        case GL_RENDERBUFFER_WIDTH: *v = r.w; break;
        case GL_RENDERBUFFER_HEIGHT: *v = r.h; break;
        case GL_RENDERBUFFER_INTERNAL_FORMAT: *v = GLint(r.internal); break;
        case GL_RENDERBUFFER_DEPTH_SIZE: *v = r.st && r.st->fmt.depth ? (r.st->fmt.dk == DkImageFormat_Z16 ? 16 : 24) : 0; break;
        case GL_RENDERBUFFER_STENCIL_SIZE: *v = r.st && r.st->fmt.stencil ? 8 : 0; break;
        case 0x8CAB:  // GL_RENDERBUFFER_SAMPLES
            *v = r.samples;
            break;
        default: *v = r.st && !r.st->fmt.depth ? 8 : 0; break;  // the colour sizes
    }
}

GLAPI_ void d_glGetFramebufferAttachmentParameteriv(GLenum target, GLenum attachment, GLenum what, GLint* v) {
    Framebuffer* fb = BoundFb(target == GL_FRAMEBUFFER ? GL_DRAW_FRAMEBUFFER : target);
    *v = 0;
    if (!fb) return;
    const Attachment& a = attachment == GL_COLOR_ATTACHMENT0 ? fb->color : attachment == GL_DEPTH_ATTACHMENT ? fb->depth : fb->stencil;
    switch (what) {
        case GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE: *v = a.kind == Attachment::kTex ? GL_TEXTURE : a.kind == Attachment::kRb ? GL_RENDERBUFFER : GL_NONE; break;
        case GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME: *v = GLint(a.name); break;
        case GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL: *v = a.level; break;
        case GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_CUBE_MAP_FACE: *v = a.layer ? GLint(GL_TEXTURE_CUBE_MAP_POSITIVE_X + a.layer) : 0; break;
        default: break;
    }
}

GLAPI_ void d_glGetTexParameteriv(GLenum target, GLenum what, GLint* v) {
    Texture* t = Bound(target);
    if (!t) return SetError(GL_INVALID_OPERATION);
    switch (what) {
        case GL_TEXTURE_MIN_FILTER: *v = GLint(t->p.min); break;
        case GL_TEXTURE_MAG_FILTER: *v = GLint(t->p.mag); break;
        case GL_TEXTURE_WRAP_S: *v = GLint(t->p.ws); break;
        case GL_TEXTURE_WRAP_T: *v = GLint(t->p.wt); break;
        case GL_TEXTURE_MAX_ANISOTROPY_X: *v = GLint(t->p.aniso); break;
        case GL_TEXTURE_MAX_LEVEL_X: *v = t->max_level; break;
        default: *v = 0; break;
    }
}

GLAPI_ void d_glGetTexParameterfv(GLenum target, GLenum what, GLfloat* v) {
    if (what == GL_TEXTURE_MAX_ANISOTROPY_X) {
        Texture* t = Bound(target);
        *v = t ? t->p.aniso : 1.0f;
        return;
    }
    GLint i = 0;
    d_glGetTexParameteriv(target, what, &i);
    *v = float(i);
}

GLAPI_ void d_glGetVertexAttribiv(GLuint i, GLenum what, GLint* v) {
    if (i >= kAttribs) return SetError(GL_INVALID_VALUE);
    const AttribState& a = g->attribs[i];
    switch (what) {
        case GL_VERTEX_ATTRIB_ARRAY_ENABLED: *v = a.on; break;
        case GL_VERTEX_ATTRIB_ARRAY_SIZE: *v = a.size; break;
        case GL_VERTEX_ATTRIB_ARRAY_STRIDE: *v = a.stride; break;
        case GL_VERTEX_ATTRIB_ARRAY_TYPE: *v = GLint(a.type); break;
        case GL_VERTEX_ATTRIB_ARRAY_NORMALIZED: *v = a.norm; break;
        case GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING: *v = GLint(a.buffer); break;
        case GL_CURRENT_VERTEX_ATTRIB:
            for (int k = 0; k < 4; k++) v[k] = GLint(a.value[k]);
            break;
        default: *v = 0; break;
    }
}

GLAPI_ void d_glGetVertexAttribfv(GLuint i, GLenum what, GLfloat* v) {
    if (i >= kAttribs) return SetError(GL_INVALID_VALUE);
    if (what == GL_CURRENT_VERTEX_ATTRIB) {
        std::copy(g->attribs[i].value, g->attribs[i].value + 4, v);
        return;
    }
    GLint x = 0;
    d_glGetVertexAttribiv(i, what, &x);
    *v = float(x);
}

GLAPI_ void d_glGetVertexAttribPointerv(GLuint i, GLenum, void** p) { *p = i < kAttribs ? const_cast<void*>(g->attribs[i].ptr) : nullptr; }

// ---- programs and shaders

Program* Prog(GLuint p) {
    auto it = g->programs.find(p);
    return it == g->programs.end() ? nullptr : it->second.get();
}

void CopyString(const std::string& s, GLsizei max, GLsizei* len, GLchar* out) {
    const GLsizei n = std::min<GLsizei>(GLsizei(s.size()), max > 0 ? max - 1 : 0);
    if (out && max > 0) {
        std::memcpy(out, s.data(), size_t(n));
        out[n] = 0;
    }
    if (len) *len = n;
}

GLAPI_ void d_glGetProgramInfoLog(GLuint p, GLsizei max, GLsizei* len, GLchar* out) {
    Program* pr = Prog(p);
    CopyString(pr ? pr->log : "", max, len, out);
}

GLAPI_ void d_glGetProgramiv(GLuint p, GLenum what, GLint* v) {
    Program* pr = Prog(p);
    if (!pr) {
        *v = 0;
        return SetError(GL_INVALID_VALUE);
    }
    switch (what) {
        case GL_LINK_STATUS: *v = pr->linked; break;
        case GL_VALIDATE_STATUS: *v = pr->linked; break;
        case GL_DELETE_STATUS: *v = pr->deleted; break;
        case GL_INFO_LOG_LENGTH: *v = pr->log.empty() ? 0 : GLint(pr->log.size() + 1); break;
        case GL_ATTACHED_SHADERS: *v = (pr->vs ? 1 : 0) + (pr->fs ? 1 : 0); break;
        case GL_ACTIVE_UNIFORMS: *v = GLint(pr->meta.uniforms.size()); break;
        case GL_ACTIVE_ATTRIBUTES: *v = GLint(pr->meta.attribs.size()); break;
        case GL_ACTIVE_UNIFORM_MAX_LENGTH: {
            size_t m = 0;
            for (const auto& u : pr->meta.uniforms) m = std::max(m, u.name.size() + (u.count > 1 ? 4 : 1));
            *v = GLint(m);
            break;
        }
        case GL_ACTIVE_ATTRIBUTE_MAX_LENGTH: {
            size_t m = 0;
            for (const auto& a : pr->meta.attribs) m = std::max(m, a.name.size() + 1);
            *v = GLint(m);
            break;
        }
        default: *v = 0; break;
    }
}

GLAPI_ void d_glGetActiveUniform(GLuint p, GLuint index, GLsizei max, GLsizei* len, GLint* size, GLenum* type, GLchar* name) {
    Program* pr = Prog(p);
    if (!pr || index >= pr->meta.uniforms.size()) return SetError(GL_INVALID_VALUE);
    const dkglsl::Uniform& u = pr->meta.uniforms[index];
    if (size) *size = u.count;
    if (type) *type = u.gl_type;
    CopyString(u.count > 1 ? u.name + "[0]" : u.name, max, len, name);
}

GLAPI_ void d_glGetActiveAttrib(GLuint p, GLuint index, GLsizei max, GLsizei* len, GLint* size, GLenum* type, GLchar* name) {
    Program* pr = Prog(p);
    if (!pr || index >= pr->meta.attribs.size()) return SetError(GL_INVALID_VALUE);
    const dkglsl::Attrib& a = pr->meta.attribs[index];
    if (size) *size = 1;
    if (type) *type = a.gl_type;
    CopyString(a.name, max, len, name);
}

GLAPI_ void d_glGetAttachedShaders(GLuint p, GLsizei max, GLsizei* count, GLuint* out) {
    Program* pr = Prog(p);
    GLsizei n = 0;
    if (pr) {
        if (pr->vs && n < max) out[n++] = pr->vs;
        if (pr->fs && n < max) out[n++] = pr->fs;
    }
    if (count) *count = n;
}

GLAPI_ GLint d_glGetAttribLocation(GLuint p, const GLchar* name) {
    Program* pr = Prog(p);
    if (!pr || !pr->linked || !name) return -1;
    for (const dkglsl::Attrib& a : pr->meta.attribs)
        if (a.name == name) return a.location;
    return -1;
}

GLAPI_ GLint d_glGetUniformLocation(GLuint p, const GLchar* name) {
    Program* pr = Prog(p);
    if (!pr || !pr->linked || !name) return -1;
    std::string base = name;
    int index = 0;
    const size_t br = base.find('[');
    if (br != std::string::npos) {
        index = std::atoi(base.c_str() + br + 1);
        base.resize(br);
    }
    for (const dkglsl::Uniform& u : pr->meta.uniforms)
        if (u.name == base) return index >= 0 && index < u.count ? u.location + index : -1;
    return -1;
}

GLAPI_ void d_glGetShaderInfoLog(GLuint, GLsizei max, GLsizei* len, GLchar* out) { CopyString("", max, len, out); }

GLAPI_ void d_glGetShaderiv(GLuint s, GLenum what, GLint* v) {
    auto it = g->shaders.find(s);
    if (it == g->shaders.end()) {
        *v = 0;
        return SetError(GL_INVALID_VALUE);
    }
    switch (what) {
        case GL_COMPILE_STATUS: *v = GL_TRUE; break;  // compiled when the program links, both stages together
        case GL_SHADER_TYPE: *v = GLint(it->second.type); break;
        case GL_DELETE_STATUS: *v = it->second.deleted; break;
        case GL_SHADER_SOURCE_LENGTH: *v = GLint(it->second.src.size() + 1); break;
        default: *v = 0; break;
    }
}

GLAPI_ void d_glGetShaderSource(GLuint s, GLsizei max, GLsizei* len, GLchar* out) {
    auto it = g->shaders.find(s);
    CopyString(it == g->shaders.end() ? "" : it->second.src, max, len, out);
}

GLAPI_ void d_glGetShaderPrecisionFormat(GLenum, GLenum type, GLint* range, GLint* precision) {
    // the GPU computes in 32-bit floats and integers whatever the precision asked for
    if (type == GL_LOW_INT || type == GL_MEDIUM_INT || type == GL_HIGH_INT) range[0] = range[1] = 31, *precision = 0;
    else range[0] = range[1] = 127, *precision = 23;
}

// the value of a uniform element as floats or ints
void ReadUniform(Program* pr, GLint loc, void* out, bool as_int) {
    if (!pr || loc < 0 || size_t(loc) >= pr->loc_uniform.size()) return SetError(GL_INVALID_OPERATION);
    const dkglsl::Uniform& u = pr->meta.uniforms[size_t(pr->loc_uniform[size_t(loc)])];
    if (u.sampler >= 0) {
        if (as_int) *static_cast<GLint*>(out) = pr->units[size_t(u.sampler)];
        else *static_cast<GLfloat*>(out) = float(pr->units[size_t(u.sampler)]);
        return;
    }
    const uint32_t at = u.offset + uint32_t(loc - u.location) * u.stride;
    const int rows = u.columns > 1 ? u.comps / u.columns : u.comps;
    for (int c = 0; c < u.columns; c++)
        for (int r = 0; r < rows; r++) {
            const uint8_t* src = pr->data.data() + at + c * 16 + r * 4;
            const int k = c * rows + r;
            if (u.integer) {
                int32_t x;
                std::memcpy(&x, src, 4);
                if (as_int) static_cast<GLint*>(out)[k] = x;
                else static_cast<GLfloat*>(out)[k] = float(x);
            } else {
                float x;
                std::memcpy(&x, src, 4);
                if (as_int) static_cast<GLint*>(out)[k] = GLint(x);
                else static_cast<GLfloat*>(out)[k] = x;
            }
        }
}
GLAPI_ void d_glGetUniformfv(GLuint p, GLint loc, GLfloat* v) { ReadUniform(Prog(p), loc, v, false); }
GLAPI_ void d_glGetUniformiv(GLuint p, GLint loc, GLint* v) { ReadUniform(Prog(p), loc, v, true); }

GLAPI_ void d_glHint(GLenum target, GLenum mode) {
    if (target == GL_GENERATE_MIPMAP_HINT) g->mipmap_hint = mode;
}

GLAPI_ GLboolean d_glIsBuffer(GLuint b) { return b && g->buffers_gl.count(b); }
GLAPI_ GLboolean d_glIsFramebuffer(GLuint f) { return f && g->framebuffers.count(f); }
GLAPI_ GLboolean d_glIsProgram(GLuint p) { return p && g->programs.count(p); }
GLAPI_ GLboolean d_glIsRenderbuffer(GLuint r) { return r && g->renderbuffers.count(r); }
GLAPI_ GLboolean d_glIsShader(GLuint s) { return s && g->shaders.count(s); }
GLAPI_ GLboolean d_glIsTexture(GLuint t) {
    auto it = g->textures.find(t);
    return t && it != g->textures.end() && it->second.target;
}

GLAPI_ void d_glLineWidth(GLfloat w) {
    g->line_width = w;
    g->dirty |= Context::kDirtyLineWidth;
}

GLAPI_ void d_glLinkProgram(GLuint prog) {
    Program* p = Prog(prog);
    if (!p) return SetError(GL_INVALID_VALUE);
    Link(*p);
    if (!p->linked) LOGW("deko3d: program %u did not link: %s", prog, p->log.c_str());
    if (g->program == prog) g->dirty |= Context::kDirtyShaders | Context::kDirtyUbo | Context::kDirtyTextures;
}

GLAPI_ void d_glPixelStorei(GLenum what, GLint v) {
    if (what == GL_UNPACK_ALIGNMENT) g->unpack_align = v;
    else if (what == GL_PACK_ALIGNMENT) g->pack_align = v;
}

GLAPI_ void d_glPolygonOffset(GLfloat factor, GLfloat units) {
    g->pfactor = factor, g->punits = units;
    g->dirty |= Context::kDirtyDepthBias;
}

GLAPI_ void d_glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, void* out) {
    if (w <= 0 || h <= 0 || !out) return;
    Storage* s = ReadColor();
    if (!s || s->samples > 1 || s->fmt.depth) return SetError(GL_INVALID_OPERATION);
    if (type != GL_UNSIGNED_BYTE || (format != GL_RGBA && format != GL_RGB)) return SetError(GL_INVALID_OPERATION);
    x = std::clamp<GLint>(x, 0, GLint(s->w) - 1), y = std::clamp<GLint>(y, 0, GLint(s->h) - 1);
    w = std::min<GLsizei>(w, GLsizei(s->w) - x), h = std::min<GLsizei>(h, GLsizei(s->h) - y);
    const uint32_t row = uint32_t(w) * s->fmt.bpp;
    Alloc rb = g->readback.Get(row * uint32_t(h), 64);
    if (!rb) return SetError(GL_OUT_OF_MEMORY);
    BeforeTransfer();
    DkImageView v = View(s);
    const DkImageRect r{uint32_t(x), uint32_t(y), 0, uint32_t(w), uint32_t(h), 1};
    const DkCopyBuf cb{rb.Gpu(), row, row * uint32_t(h)};
    dkCmdBufCopyImageToBuffer(Cmd(), &v, &r, &cb, 0);
    AfterTransfer(s);
    WaitFor(g->serial);
    dkMemBlockFlushCpuCache(rb.b->mb, rb.off, rb.size);
    const uint8_t* src = rb.Cpu();
    const uint32_t px = format == GL_RGB ? 3 : 4;
    const uint32_t out_row = AlignUp(uint32_t(w) * px, uint32_t(std::max(1, g->pack_align)));
    const bool bgra = s->fmt.dk == DkImageFormat_BGRA8_Unorm;
    for (GLsizei yy = 0; yy < h; yy++) {
        const uint8_t* sp = src + size_t(yy) * row;
        uint8_t* dp = static_cast<uint8_t*>(out) + size_t(yy) * out_row;
        for (GLsizei i = 0; i < w; i++) {
            const uint8_t* q = sp + i * 4;
            dp[i * px + 0] = bgra ? q[2] : q[0];
            dp[i * px + 1] = q[1];
            dp[i * px + 2] = bgra ? q[0] : q[2];
            if (px == 4) dp[i * px + 3] = s->fmt.dk == DkImageFormat_RGBX8_Unorm ? 255 : q[3];
        }
    }
    g->readback.Put(rb);
}

GLAPI_ void d_glReleaseShaderCompiler() {}

void RenderbufferStorage(GLsizei samples, GLenum internal, GLsizei w, GLsizei h) {
    auto it = g->renderbuffers.find(g->renderbuffer);
    if (it == g->renderbuffers.end() || w <= 0 || h <= 0) return SetError(GL_INVALID_OPERATION);
    Renderbuffer& r = it->second;
    r.internal = internal, r.w = w, r.h = h, r.samples = samples > 1 ? samples : 0;
    r.st = MakeStorage(DkImageType_2D, RbFormat(internal), uint32_t(w), uint32_t(h), 1, uint32_t(std::max(samples, 1)));
    g->dirty |= Context::kDirtyTargets | Context::kDirtyDepth;
}
GLAPI_ void d_glRenderbufferStorage(GLenum, GLenum internal, GLsizei w, GLsizei h) { RenderbufferStorage(0, internal, w, h); }
GLAPI_ void d_glRenderbufferStorageMultisample(GLenum, GLsizei samples, GLenum internal, GLsizei w, GLsizei h) {
    RenderbufferStorage(std::min(samples, 8), internal, w, h);
}

GLAPI_ void d_glSampleCoverage(GLfloat, GLboolean) {}

GLAPI_ void d_glScissor(GLint x, GLint y, GLsizei w, GLsizei h) {
    g->sc[0] = x, g->sc[1] = y, g->sc[2] = w, g->sc[3] = h;
    g->dirty |= Context::kDirtyScissor;
}

GLAPI_ void d_glShaderBinary(GLsizei, const GLuint*, GLenum, const void*, GLsizei) { SetError(GL_INVALID_ENUM); }

GLAPI_ void d_glShaderSource(GLuint sh, GLsizei n, const GLchar* const* src, const GLint* len) {
    auto it = g->shaders.find(sh);
    if (it == g->shaders.end()) return SetError(GL_INVALID_VALUE);
    std::string s;
    for (GLsizei i = 0; i < n; i++) s += len && len[i] >= 0 ? std::string(src[i], size_t(len[i])) : std::string(src[i]);
    it->second.src = std::move(s);
}

void StencilFunc(GLenum face, GLenum f, GLint ref, GLuint mask) {
    if (face == GL_FRONT || face == GL_FRONT_AND_BACK) g->sfront.func = f, g->sfront.ref = ref, g->sfront.mask = mask;
    if (face == GL_BACK || face == GL_FRONT_AND_BACK) g->sback.func = f, g->sback.ref = ref, g->sback.mask = mask;
    g->dirty |= Context::kDirtyDepth | Context::kDirtyStencilRef;
}
GLAPI_ void d_glStencilFunc(GLenum f, GLint ref, GLuint mask) { StencilFunc(GL_FRONT_AND_BACK, f, ref, mask); }
GLAPI_ void d_glStencilFuncSeparate(GLenum face, GLenum f, GLint ref, GLuint mask) { StencilFunc(face, f, ref, mask); }

void StencilMask(GLenum face, GLuint m) {
    if (face == GL_FRONT || face == GL_FRONT_AND_BACK) g->sfront.wmask = m;
    if (face == GL_BACK || face == GL_FRONT_AND_BACK) g->sback.wmask = m;
    g->dirty |= Context::kDirtyStencilRef;
}
GLAPI_ void d_glStencilMask(GLuint m) { StencilMask(GL_FRONT_AND_BACK, m); }
GLAPI_ void d_glStencilMaskSeparate(GLenum face, GLuint m) { StencilMask(face, m); }

void StencilOps(GLenum face, GLenum fail, GLenum zfail, GLenum pass) {
    if (face == GL_FRONT || face == GL_FRONT_AND_BACK) g->sfront.fail = fail, g->sfront.zfail = zfail, g->sfront.pass = pass;
    if (face == GL_BACK || face == GL_FRONT_AND_BACK) g->sback.fail = fail, g->sback.zfail = zfail, g->sback.pass = pass;
    g->dirty |= Context::kDirtyDepth;
}
GLAPI_ void d_glStencilOp(GLenum fail, GLenum zfail, GLenum pass) { StencilOps(GL_FRONT_AND_BACK, fail, zfail, pass); }
GLAPI_ void d_glStencilOpSeparate(GLenum face, GLenum fail, GLenum zfail, GLenum pass) { StencilOps(face, fail, zfail, pass); }

GLAPI_ void d_glTexImage2D(GLenum target, GLint level, GLint internal, GLsizei w, GLsizei h, GLint, GLenum format, GLenum type,
                           const void* data) {
    TexImage(target, level, GLenum(internal), w, h, format, type, data, 0);
}

void TexParam(Texture* t, GLenum what, float f, GLint i) {
    if (!t) return SetError(GL_INVALID_OPERATION);
    switch (what) {
        case GL_TEXTURE_MIN_FILTER: t->p.min = GLenum(i); break;
        case GL_TEXTURE_MAG_FILTER: t->p.mag = GLenum(i); break;
        case GL_TEXTURE_WRAP_S: t->p.ws = GLenum(i); break;
        case GL_TEXTURE_WRAP_T: t->p.wt = GLenum(i); break;
        case GL_TEXTURE_MAX_ANISOTROPY_X: t->p.aniso = f; break;
        case GL_TEXTURE_MAX_LEVEL_X: t->max_level = i; break;
        default: return SetError(GL_INVALID_ENUM);
    }
    g->dirty |= Context::kDirtyTextures;
}
GLAPI_ void d_glTexParameteri(GLenum target, GLenum what, GLint v) { TexParam(Bound(target), what, float(v), v); }
GLAPI_ void d_glTexParameterf(GLenum target, GLenum what, GLfloat v) { TexParam(Bound(target), what, v, GLint(v)); }
GLAPI_ void d_glTexParameteriv(GLenum target, GLenum what, const GLint* v) { TexParam(Bound(target), what, float(v[0]), v[0]); }
GLAPI_ void d_glTexParameterfv(GLenum target, GLenum what, const GLfloat* v) { TexParam(Bound(target), what, v[0], GLint(v[0])); }

GLAPI_ void d_glTexSubImage2D(GLenum target, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type,
                              const void* data) {
    uint32_t layer = 0;
    GLenum bind = target;
    if (target >= GL_TEXTURE_CUBE_MAP_POSITIVE_X && target <= GL_TEXTURE_CUBE_MAP_NEGATIVE_Z)
        layer = target - GL_TEXTURE_CUBE_MAP_POSITIVE_X, bind = GL_TEXTURE_CUBE_MAP;
    Texture* t = Bound(bind);
    if (!t || !t->st || w <= 0 || h <= 0 || x < 0 || y < 0 || level < 0) return SetError(GL_INVALID_OPERATION);
    Storage* s = t->st.get();
    if (uint32_t(level) >= s->levels) return SetError(GL_INVALID_VALUE);
    const uint32_t lw = LevelSize(s->w, uint32_t(level)), lh = LevelSize(s->h, uint32_t(level));
    if (uint32_t(x) + uint32_t(w) > lw || uint32_t(y) + uint32_t(h) > lh) return SetError(GL_INVALID_VALUE);
    Fmt src = TexFormat(s->fmt.gl_internal, format, type);
    src.dk = s->fmt.dk, src.bpp = s->fmt.bpp;
    Upload(s, uint32_t(level), layer, uint32_t(x), uint32_t(y), uint32_t(w), uint32_t(h), src, data, 0);
    g->dirty |= Context::kDirtyTextures;
}

// ---- uniforms

Program* UniformTarget(GLint loc, const dkglsl::Uniform*& u) {
    Program* p = Current();
    u = nullptr;
    if (!p || !p->linked || loc < 0) return nullptr;
    if (size_t(loc) >= p->loc_uniform.size()) {
        SetError(GL_INVALID_OPERATION);
        return nullptr;
    }
    u = &p->meta.uniforms[size_t(p->loc_uniform[size_t(loc)])];
    return p;
}

// count elements of n components each (floats or ints) from location loc on
void SetUniform(GLint loc, GLsizei count, int n, const void* v, bool src_int) {
    const dkglsl::Uniform* u;
    Program* p = UniformTarget(loc, u);
    if (!p || !v) return;
    if (u->sampler >= 0) {
        // which texture unit the sampler reads
        if (src_int) p->units[size_t(u->sampler)] = static_cast<const GLint*>(v)[0];
        g->dirty |= Context::kDirtyTextures;
        return;
    }
    const int first = loc - u->location;
    count = std::min<GLsizei>(count, u->count - first);
    const int comps = std::min(n, u->comps);
    for (GLsizei e = 0; e < count; e++) {
        uint8_t* dst = p->data.data() + u->offset + uint32_t(first + e) * u->stride;
        for (int k = 0; k < comps; k++) {
            const size_t i = size_t(e) * n + k;
            if (u->integer) {
                const int32_t x = src_int ? static_cast<const GLint*>(v)[i] : int32_t(static_cast<const GLfloat*>(v)[i]);
                std::memcpy(dst + k * 4, &x, 4);
            } else {
                const float x = src_int ? float(static_cast<const GLint*>(v)[i]) : static_cast<const GLfloat*>(v)[i];
                std::memcpy(dst + k * 4, &x, 4);
            }
        }
    }
    const uint32_t lo = u->offset + uint32_t(first) * u->stride;
    MarkUniforms(*p, lo, lo + uint32_t(count - 1) * u->stride + uint32_t(comps) * 4);
}

void SetMatrix(GLint loc, GLsizei count, int cols, GLboolean transpose, const GLfloat* v) {
    const dkglsl::Uniform* u;
    Program* p = UniformTarget(loc, u);
    if (!p || !v || u->columns != cols) return;
    const int first = loc - u->location;
    count = std::min<GLsizei>(count, u->count - first);
    for (GLsizei e = 0; e < count; e++) {
        uint8_t* dst = p->data.data() + u->offset + uint32_t(first + e) * u->stride;
        const GLfloat* m = v + size_t(e) * cols * cols;
        for (int c = 0; c < cols; c++)
            for (int r = 0; r < cols; r++) {
                const float x = transpose ? m[r * cols + c] : m[c * cols + r];
                std::memcpy(dst + c * 16 + r * 4, &x, 4);
            }
    }
    const uint32_t lo = u->offset + uint32_t(first) * u->stride;
    MarkUniforms(*p, lo, lo + uint32_t(count) * u->stride);
}

GLAPI_ void d_glUniform1f(GLint l, GLfloat a) { SetUniform(l, 1, 1, &a, false); }
GLAPI_ void d_glUniform2f(GLint l, GLfloat a, GLfloat b) {
    const GLfloat v[2] = {a, b};
    SetUniform(l, 1, 2, v, false);
}
GLAPI_ void d_glUniform3f(GLint l, GLfloat a, GLfloat b, GLfloat c) {
    const GLfloat v[3] = {a, b, c};
    SetUniform(l, 1, 3, v, false);
}
GLAPI_ void d_glUniform4f(GLint l, GLfloat a, GLfloat b, GLfloat c, GLfloat d) {
    const GLfloat v[4] = {a, b, c, d};
    SetUniform(l, 1, 4, v, false);
}
GLAPI_ void d_glUniform1i(GLint l, GLint a) { SetUniform(l, 1, 1, &a, true); }
GLAPI_ void d_glUniform2i(GLint l, GLint a, GLint b) {
    const GLint v[2] = {a, b};
    SetUniform(l, 1, 2, v, true);
}
GLAPI_ void d_glUniform3i(GLint l, GLint a, GLint b, GLint c) {
    const GLint v[3] = {a, b, c};
    SetUniform(l, 1, 3, v, true);
}
GLAPI_ void d_glUniform4i(GLint l, GLint a, GLint b, GLint c, GLint d) {
    const GLint v[4] = {a, b, c, d};
    SetUniform(l, 1, 4, v, true);
}
GLAPI_ void d_glUniform1fv(GLint l, GLsizei n, const GLfloat* v) { SetUniform(l, n, 1, v, false); }
GLAPI_ void d_glUniform2fv(GLint l, GLsizei n, const GLfloat* v) { SetUniform(l, n, 2, v, false); }
GLAPI_ void d_glUniform3fv(GLint l, GLsizei n, const GLfloat* v) { SetUniform(l, n, 3, v, false); }
GLAPI_ void d_glUniform4fv(GLint l, GLsizei n, const GLfloat* v) { SetUniform(l, n, 4, v, false); }
GLAPI_ void d_glUniform1iv(GLint l, GLsizei n, const GLint* v) { SetUniform(l, n, 1, v, true); }
GLAPI_ void d_glUniform2iv(GLint l, GLsizei n, const GLint* v) { SetUniform(l, n, 2, v, true); }
GLAPI_ void d_glUniform3iv(GLint l, GLsizei n, const GLint* v) { SetUniform(l, n, 3, v, true); }
GLAPI_ void d_glUniform4iv(GLint l, GLsizei n, const GLint* v) { SetUniform(l, n, 4, v, true); }
GLAPI_ void d_glUniformMatrix2fv(GLint l, GLsizei n, GLboolean t, const GLfloat* v) { SetMatrix(l, n, 2, t, v); }
GLAPI_ void d_glUniformMatrix3fv(GLint l, GLsizei n, GLboolean t, const GLfloat* v) { SetMatrix(l, n, 3, t, v); }
GLAPI_ void d_glUniformMatrix4fv(GLint l, GLsizei n, GLboolean t, const GLfloat* v) { SetMatrix(l, n, 4, t, v); }

GLAPI_ void d_glUseProgram(GLuint prog) {
    if (g->program != prog) {
        g->dirty |= Context::kDirtyShaders | Context::kDirtyUbo | Context::kDirtyTextures;
        // a program deleted while in use goes now
        auto old = g->programs.find(g->program);
        if (old != g->programs.end() && old->second->deleted) g->programs.erase(old);
    }
    g->program = prog;
}

GLAPI_ void d_glValidateProgram(GLuint) {}

void AttribValue(GLuint i, float x, float y, float z, float w) {
    if (i >= kAttribs) return SetError(GL_INVALID_VALUE);
    float* v = g->attribs[i].value;
    v[0] = x, v[1] = y, v[2] = z, v[3] = w;
}
GLAPI_ void d_glVertexAttrib1f(GLuint i, GLfloat x) { AttribValue(i, x, 0, 0, 1); }
GLAPI_ void d_glVertexAttrib2f(GLuint i, GLfloat x, GLfloat y) { AttribValue(i, x, y, 0, 1); }
GLAPI_ void d_glVertexAttrib3f(GLuint i, GLfloat x, GLfloat y, GLfloat z) { AttribValue(i, x, y, z, 1); }
GLAPI_ void d_glVertexAttrib4f(GLuint i, GLfloat x, GLfloat y, GLfloat z, GLfloat w) { AttribValue(i, x, y, z, w); }
GLAPI_ void d_glVertexAttrib1fv(GLuint i, const GLfloat* v) { AttribValue(i, v[0], 0, 0, 1); }
GLAPI_ void d_glVertexAttrib2fv(GLuint i, const GLfloat* v) { AttribValue(i, v[0], v[1], 0, 1); }
GLAPI_ void d_glVertexAttrib3fv(GLuint i, const GLfloat* v) { AttribValue(i, v[0], v[1], v[2], 1); }
GLAPI_ void d_glVertexAttrib4fv(GLuint i, const GLfloat* v) { AttribValue(i, v[0], v[1], v[2], v[3]); }

GLAPI_ void d_glVertexAttribPointer(GLuint i, GLint size, GLenum type, GLboolean norm, GLsizei stride, const void* ptr) {
    if (i >= kAttribs) return SetError(GL_INVALID_VALUE);
    AttribState& a = g->attribs[i];
    a.size = size, a.type = type, a.norm = norm, a.stride = stride, a.buffer = g->array_buffer, a.ptr = ptr;
}

GLAPI_ void d_glViewport(GLint x, GLint y, GLsizei w, GLsizei h) {
    g->vp[0] = x, g->vp[1] = y, g->vp[2] = w, g->vp[3] = h;
    g->dirty |= Context::kDirtyViewport;
}

GLAPI_ const GLubyte* d_glGetString(GLenum what) {
    switch (what) {
        case GL_VENDOR: return reinterpret_cast<const GLubyte*>("SantiBros");
        case GL_RENDERER: return reinterpret_cast<const GLubyte*>("deko3d (Tegra X1)");
        case GL_VERSION: return reinterpret_cast<const GLubyte*>("OpenGL ES 2.0 on deko3d");
        case GL_SHADING_LANGUAGE_VERSION: return reinterpret_cast<const GLubyte*>("OpenGL ES GLSL ES 1.00");
        case GL_EXTENSIONS:
            // what the port lets the game see (src/hle/gles.cpp's list) and this layer does
            return reinterpret_cast<const GLubyte*>(
                "GL_EXT_blend_minmax GL_EXT_texture_filter_anisotropic GL_EXT_texture_compression_s3tc "
                "GL_EXT_texture_compression_dxt1 GL_OES_compressed_ETC1_RGB8_texture GL_OES_depth24 "
                "GL_OES_element_index_uint GL_OES_rgb8_rgba8 GL_OES_standard_derivatives GL_OES_stencil8 "
                "GL_OES_texture_float GL_OES_texture_half_float GL_OES_texture_float_linear "
                "GL_OES_texture_half_float_linear GL_OES_texture_npot GL_OES_vertex_half_float GL_OES_depth_texture "
                "GL_OES_packed_depth_stencil GL_APPLE_texture_max_level GL_ANGLE_texture_compression_dxt3 "
                "GL_ANGLE_texture_compression_dxt5 GL_EXT_texture_format_BGRA8888");
        default: return reinterpret_cast<const GLubyte*>("");
    }
}

// Anything else asked for by name: a no-op that says so once.
struct Unknown {
    const char* name;
};
void d_unknown() {}

void DebugCallback(void*, const char* context, DkResult result, const char* message) {
    static int n = 0;
    if (n++ < 32) LOGW("deko3d: %s: %s (result %d)", context ? context : "", message ? message : "", int(result));
}

struct Entry {
    const char* name;
    void* fn;
};

#define E(n) {#n, reinterpret_cast<void*>(&d_##n)}
const Entry kEntries[] = {
    E(glActiveTexture), E(glAttachShader), E(glBindAttribLocation), E(glBindBuffer), E(glBindFramebuffer),
    E(glBindRenderbuffer), E(glBindTexture), E(glBlendColor), E(glBlendEquation), E(glBlendEquationSeparate),
    E(glBlendFunc), E(glBlendFuncSeparate), E(glBlitFramebuffer), E(glBufferData), E(glBufferSubData),
    E(glCheckFramebufferStatus), E(glClear), E(glClearColor), E(glClearDepthf), E(glClearStencil), E(glColorMask),
    E(glCompileShader), E(glCompressedTexImage2D), E(glCompressedTexSubImage2D), E(glCopyTexImage2D),
    E(glCopyTexSubImage2D), E(glCreateProgram), E(glCreateShader), E(glCullFace), E(glDeleteBuffers),
    E(glDeleteFramebuffers), E(glDeleteProgram), E(glDeleteRenderbuffers), E(glDeleteShader), E(glDeleteTextures),
    E(glDepthFunc), E(glDepthMask), E(glDepthRangef), E(glDetachShader), E(glDisable), E(glDisableVertexAttribArray),
    E(glDrawArrays), E(glDrawElements), E(glEnable), E(glEnableVertexAttribArray), E(glFinish), E(glFlush),
    E(glFramebufferRenderbuffer), E(glFramebufferTexture2D), E(glFrontFace), E(glGenBuffers), E(glGenerateMipmap),
    E(glGenFramebuffers), E(glGenRenderbuffers), E(glGenTextures), E(glGetActiveAttrib), E(glGetActiveUniform),
    E(glGetAttachedShaders), E(glGetAttribLocation), E(glGetBooleanv), E(glGetBufferParameteriv), E(glGetError),
    E(glGetFloatv), E(glGetFramebufferAttachmentParameteriv), E(glGetIntegerv), E(glGetProgramiv),
    E(glGetProgramInfoLog), E(glGetRenderbufferParameteriv), E(glGetShaderiv), E(glGetShaderInfoLog),
    E(glGetShaderPrecisionFormat), E(glGetShaderSource), E(glGetString), E(glGetTexParameterfv),
    E(glGetTexParameteriv), E(glGetUniformfv), E(glGetUniformiv), E(glGetUniformLocation), E(glGetVertexAttribfv),
    E(glGetVertexAttribiv), E(glGetVertexAttribPointerv), E(glHint), E(glIsBuffer), E(glIsEnabled),
    E(glIsFramebuffer), E(glIsProgram), E(glIsRenderbuffer), E(glIsShader), E(glIsTexture), E(glLineWidth),
    E(glLinkProgram), E(glPixelStorei), E(glPolygonOffset), E(glReadPixels), E(glReleaseShaderCompiler),
    E(glRenderbufferStorage), E(glRenderbufferStorageMultisample), E(glSampleCoverage), E(glScissor),
    E(glShaderBinary), E(glShaderSource), E(glStencilFunc), E(glStencilFuncSeparate), E(glStencilMask),
    E(glStencilMaskSeparate), E(glStencilOp), E(glStencilOpSeparate), E(glTexImage2D), E(glTexParameterf),
    E(glTexParameterfv), E(glTexParameteri), E(glTexParameteriv), E(glTexSubImage2D), E(glUniform1f),
    E(glUniform1fv), E(glUniform1i), E(glUniform1iv), E(glUniform2f), E(glUniform2fv), E(glUniform2i),
    E(glUniform2iv), E(glUniform3f), E(glUniform3fv), E(glUniform3i), E(glUniform3iv), E(glUniform4f),
    E(glUniform4fv), E(glUniform4i), E(glUniform4iv), E(glUniformMatrix2fv), E(glUniformMatrix3fv),
    E(glUniformMatrix4fv), E(glUseProgram), E(glValidateProgram), E(glVertexAttrib1f), E(glVertexAttrib1fv),
    E(glVertexAttrib2f), E(glVertexAttrib2fv), E(glVertexAttrib3f), E(glVertexAttrib3fv), E(glVertexAttrib4f),
    E(glVertexAttrib4fv), E(glVertexAttribPointer), E(glViewport),
};
#undef E

// the window's images at its size: three swapchain images and a depth/stencil image
bool MakeWindow(int w, int h, std::string& why) {
    DkImageLayoutMaker lm;
    dkImageLayoutMakerDefaults(&lm, g->dev);
    lm.flags = DkImageFlags_UsageRender | DkImageFlags_UsagePresent | DkImageFlags_Usage2DEngine;
    lm.format = DkImageFormat_RGBA8_Unorm;
    lm.dimensions[0] = uint32_t(w);
    lm.dimensions[1] = uint32_t(h);
    DkImageLayout layout;
    dkImageLayoutInitialize(&layout, &lm);
    uint64_t size = dkImageLayoutGetSize(&layout);
    const uint32_t align = dkImageLayoutGetAlignment(&layout);
    size = AlignUp64(size, align);
    g->swap_mem = g->images.Get(uint32_t(size * 3), align);
    if (!g->swap_mem) {
        why = "no memory for the window";
        return false;
    }
    const DkImage* imgs[3];
    for (int i = 0; i < 3; i++) {
        auto s = std::make_shared<Storage>();
        s->present = true;
        s->layout = layout;
        s->fmt = Fmt{};
        s->fmt.dk = DkImageFormat_RGBA8_Unorm;
        s->w = uint32_t(w), s->h = uint32_t(h);
        dkImageInitialize(&s->image, &layout, g->swap_mem.b->mb, g->swap_mem.off + uint32_t(size) * uint32_t(i));
        imgs[i] = &s->image;
        g->swap[i] = s;
    }
    Fmt df;
    df.dk = DkImageFormat_Z24S8, df.depth = df.stencil = true;
    g->win_depth = MakeStorage(DkImageType_2D, df, uint32_t(w), uint32_t(h), 1);
    if (!g->win_depth) {
        why = "no memory for the window's depth buffer";
        return false;
    }
    DkSwapchainMaker sm;
    dkSwapchainMakerDefaults(&sm, g->dev, nwindowGetDefault(), imgs, 3);
    g->swapchain = dkSwapchainCreate(&sm);
    if (!g->swapchain) {
        why = "no swapchain";
        return false;
    }
    dkSwapchainSetSwapInterval(g->swapchain, uint32_t(g->swap_interval));
    g->win_w = w, g->win_h = h;
    g->slot = -1;
    g->dirty = Context::kDirtyAll;
    return true;
}

void DropWindow() {
    if (g->swapchain) dkSwapchainDestroy(g->swapchain);
    g->swapchain = nullptr;
    for (auto& s : g->swap) s.reset();
    g->win_depth.reset();
    if (g->swap_mem) {
        Alloc m = g->swap_mem;
        Defer([m] { g->images.Put(m); });
        g->swap_mem = {};
    }
}

}  // namespace

bool Init(int w, int h, std::string& why) {
    if (g) return true;
    g = new Context();
    DkDeviceMaker dm;
    dkDeviceMakerDefaults(&dm);
    dm.cbDebug = DebugCallback;
    // GL's conventions: depth -1 to 1, the origin at the lower left (row 0 at the bottom), y up
    dm.flags = DkDeviceFlags_DepthMinusOneToOne | DkDeviceFlags_OriginLowerLeft | DkDeviceFlags_YAxisPointsUp;
    g->dev = dkDeviceCreate(&dm);
    if (!g->dev) {
        why = "no deko3d device";
        delete g;
        g = nullptr;
        return false;
    }
    const uint32_t cpu = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    g->buffers.Init(g->dev, cpu, 16u << 20, 0, "buffers");
    g->images.Init(g->dev, DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image, 32u << 20, 0, "images");
    g->code.Init(g->dev, cpu | DkMemBlockFlags_Code, 4u << 20, DK_SHADER_CODE_UNUSABLE_SIZE, "shader code");
    g->staging.Init(g->dev, cpu, 16u << 20, 0, "uploads");
    g->readback.Init(g->dev, DkMemBlockFlags_CpuCached | DkMemBlockFlags_GpuCached, 8u << 20, 0, "read-backs");
    g->cmdmem.Init(g->dev, cpu, 8u << 20, 0, "commands");

    DkQueueMaker qm;
    dkQueueMakerDefaults(&qm, g->dev);
    qm.flags = DkQueueFlags_Graphics | DkQueueFlags_HighPrio | DkQueueFlags_DisableZcull;
    qm.commandMemorySize = 4u << 20;
    qm.flushThreshold = 512u << 10;
    g->queue = dkQueueCreate(&qm);
    if (!g->queue) {
        why = "no deko3d queue";
        Shutdown();
        return false;
    }
    DkCmdBufMaker cm;
    dkCmdBufMakerDefaults(&cm, g->dev);
    cm.cbAddMem = AddCmdMemory;
    g->cmd = dkCmdBufCreate(&cm);

    g->descs = g->buffers.Get(kImageDescs * sizeof(DkImageDescriptor) + kSamplerDescs * sizeof(DkSamplerDescriptor),
                              DK_IMAGE_DESCRIPTOR_ALIGNMENT);
    if (!g->descs) {
        why = "no memory for descriptors";
        Shutdown();
        return false;
    }
    std::memset(g->descs.Cpu(), 0, g->descs.size);
    g->image_descs = reinterpret_cast<DkImageDescriptor*>(g->descs.Cpu());
    g->sampler_descs = reinterpret_cast<DkSamplerDescriptor*>(g->descs.Cpu() + kImageDescs * sizeof(DkImageDescriptor));
    for (uint32_t i = kImageDescs; i-- > 1;) g->free_image_descs.push_back(i);  // 0: the black texel below
    const uint32_t black[6] = {0xFF000000u, 0xFF000000u, 0xFF000000u, 0xFF000000u, 0xFF000000u, 0xFF000000u};  // (0, 0, 0, 1)
    const Fmt rgba = TexFormat(GL_RGBA, GL_RGBA, GL_UNSIGNED_BYTE);
    g->null_texture = MakeStorage(DkImageType_2D, rgba, 1, 1, 1);
    g->null_cube = MakeStorage(DkImageType_Cubemap, rgba, 1, 1, 1);
    if (!g->null_texture || !g->null_cube) {
        why = "no memory for the empty texture";
        Shutdown();
        return false;
    }
    Upload(g->null_texture.get(), 0, 0, 0, 0, 1, 1, rgba, black, 0);
    for (uint32_t face = 0; face < 6; face++) Upload(g->null_cube.get(), 0, face, 0, 0, 1, 1, rgba, black, 0);
    {
        // descriptor 0 of each kind: a texture handle never set reads the black texel, not memory at 0
        DkImageView v;
        dkImageViewDefaults(&v, &g->null_texture->image);
        dkImageDescriptorInitialize(&g->image_descs[0], &v, false, false);
        DkSampler s;
        dkSamplerDefaults(&s);
        dkSamplerDescriptorInitialize(&g->sampler_descs[0], &s);
        g->next_sampler = 1;
    }
    if (!MakeWindow(w, h, why)) {
        Shutdown();
        return false;
    }
    g->vp[2] = g->sc[2] = w, g->vp[3] = g->sc[3] = h;
    LOGI("deko3d: device, queue and window ready (%dx%d, 3 images)", w, h);
    why = "deko3d";
    return true;
}

void* GetProcAddress(const char* name) {
    for (const Entry& e : kEntries)
        if (!std::strcmp(e.name, name)) return e.fn;
    static std::set<std::string> told;
    if (told.insert(name).second) LOGW("deko3d: %s is not there: calls to it do nothing", name);
    return reinterpret_cast<void*>(&d_unknown);
}

void SwapBuffers() {
    if (!g) return;
    WindowImage();  // a frame that drew nothing on the window still shows one
    Submit();
    if (g->slot >= 0 && !Broken()) dkQueuePresentImage(g->queue, g->swapchain, g->slot);
    g->slot = -1;
    g->dirty |= Context::kDirtyTargets;
    // the CPU no more than kMaxInflight frames ahead of the GPU
    g->frame_serials.push_back(g->serial - 1);
    while (int(g->frame_serials.size()) > kMaxInflight) {
        WaitFor(g->frame_serials.front());
        g->frame_serials.pop_front();
    }
    Poll();
    FlushCache(false);
    g->frames++;
}

void SwapInterval(int blanks) {
    if (!g) return;
    g->swap_interval = std::max(blanks, 0);
    if (g->swapchain) dkSwapchainSetSwapInterval(g->swapchain, uint32_t(g->swap_interval));
}

bool Resize(int w, int h) {
    if (!g || (w == g->win_w && h == g->win_h)) return true;
    Idle();
    DropWindow();
    Idle();
    std::string why;
    if (!MakeWindow(w, h, why)) {
        LOGE("deko3d: the window could not be made again at %dx%d: %s", w, h, why.c_str());
        g->failed = true;
        return false;
    }
    LOGI("deko3d: window now %dx%d", w, h);
    return true;
}

void SetShaderCache(const std::string& path) {
    if (g) g->cache_path = path;
}

bool Failed() { return g && g->failed; }

std::string Stats() {
    if (!g) return "";
    char b[200];
    const uint64_t frames = g->frames.exchange(0), draws = g->draws.exchange(0);
    std::snprintf(b, sizeof b, "deko3d: images %llu of %llu MiB, buffers %llu MiB, %llu draws/frame, programs %llu "
                  "compiled, %llu from the cache",
                  (unsigned long long)(g->images.Used() >> 20), (unsigned long long)(g->images.Total() >> 20),
                  (unsigned long long)(g->buffers.Used() >> 20), (unsigned long long)(frames ? draws / frames : 0),
                  (unsigned long long)g->compiled.load(), (unsigned long long)g->cached.load());
    return b;
}

void Shutdown() {
    if (!g) return;
    if (g->queue) Idle();
    FlushCache(true);
    g->programs.clear();
    g->textures.clear();
    g->renderbuffers.clear();
    g->null_texture.reset();
    DropWindow();
    Poll();
    if (g->cmd) dkCmdBufDestroy(g->cmd);
    if (g->queue) dkQueueDestroy(g->queue);
    if (g->dev) dkDeviceDestroy(g->dev);  // the heaps' blocks go with the device
    Context* c = g;
    g = nullptr;
    delete c;
}

}  // namespace dkgles
