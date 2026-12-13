#include "game/states.h"

#include <sys/stat.h>

#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <vector>

#include "core/common.h"
#include "core/cpu.h"
#include "core/elf.h"
#include "core/hook.h"
#include "core/memory.h"
#include "core/thunks.h"
#include "game/achievements.h"
#include "game/lang.h"
#include "game/obb_patch.h"
#include "game/overlay.h"
#include "game/paths.h"
#include "game/rumble.h"
#include "hle/gl_queue.h"
#include "hle/hle.h"
#include "platform/platform.h"

namespace game::states {

namespace {

// ---- the game's race objects (libapp.so 1.3.128) -------------------------------------
// Primary vtables, relative to the library's base.
constexpr u32 kVtInRaceState = 0xAA81E0, kVtRace = 0xAA77E8, kVtRaceEvent = 0xAA78B0, kVtRaycastCar = 0xA9D5B0,
              kVtCarSubSystem = 0xA9D640, kVtRigidBody = 0xABBA54, kVtBtRigidBody = 0xABAAA8,
              kVtTransform = 0xABBD18, kVtPlayerController = 0xA9D274;
// Functions hooked: InRaceState's update (each frame of a race) and its
// destructor, the player's car controller's update and destructor, and
// RaycastCarSubSystem's "add a car".
constexpr u32 kInRaceUpdate = 0x2c406c, kInRaceDtor = 0x2c77bc, kPlayerUpdate = 0xef15c, kPlayerDtor = 0xf0114,
              kSubSystemAdd = 0x113668;
// Offsets:
//   InRaceState +0x30 Race, +0x4C race clock (s), +0x50 distance to go, +0x5C
//               distance driven, +0x60 the player's position (the 9 words
//               from +0x4C are kept)
//   Race        +0x20 RaceEvent
//   RaceEvent   +0x18 type, +0x48 track: eastl::strings (begin, end,
//               capacity); +0x58 its name (the string table's key), a char*
//   PlayerCarController +0x14 RaycastCar
//   RaycastCarSubSystem +4/+8 begin/end of its cars, 0x40 bytes each, the
//               RaycastCar first
//   RaycastCar  +0x44 RigidBody (the game's), +0x50 TransformComponent
//   RigidBody   +0x1C btRigidBody
//   btRigidBody +0x10 world transform (3 rows and the origin, 16 bytes
//               each), +0x50 the interpolation transform, +0x90/+0xA0 its
//               linear/angular velocity, +0x140/+0x150 linear/angular
//               velocity, +0x1B0/+0x1C0 total force/torque
//   TransformComponent +0x10 its matrix and +0x50 a copy (4x4)
u32 g_base = 0;
std::atomic<u32> g_irs{0}, g_pcc{0};
std::mutex g_subs_mutex;
std::vector<u32> g_subs;  // car subsystems seen, newest last

bool guest(u32 a, u32 n) { return a >= mem::NULL_GUARD_END && (u64)a + n <= mem::g_size; }
bool is(u32 obj, u32 vt, u32 size) { return guest(obj, size) && mem::r32(obj) == g_base + vt; }

std::string c_string(u32 a) {
    std::string s;
    for (; guest(a, 1) && mem::r8(a) && s.size() < 120; a++) s += (char)mem::r8(a);
    return s;
}

std::string eastl_string(u32 at) {
    if (!guest(at, 8)) return {};
    const u32 b = mem::r32(at), e = mem::r32(at + 4);
    if (!guest(b, 1) || e < b || e - b > 200 || !guest(e, 0)) return {};
    std::string s;
    for (u32 a = b; a < e; a++) s += (char)mem::r8(a);
    return s;
}

struct Race {
    u32 irs = 0, race = 0, event = 0, player = 0;
    std::vector<u32> cars;  // RaycastCars, the subsystem's order
    int player_index = -1;
    std::string key, name_key;
};

// The race running now, from the objects the hooks saw; false if none (or
// one of them is no longer what it was).
bool current(Race& r) {
    r = Race{};
    r.irs = g_irs;
    if (!is(r.irs, kVtInRaceState, 0x70)) return false;
    r.race = mem::r32(r.irs + 0x30);
    if (!is(r.race, kVtRace, 0x24)) return false;
    r.event = mem::r32(r.race + 0x20);
    if (!is(r.event, kVtRaceEvent, 0x68)) return false;
    const u32 pcc = g_pcc;
    if (!is(pcc, kVtPlayerController, 0x18)) return false;
    r.player = mem::r32(pcc + 0x14);
    if (!is(r.player, kVtRaycastCar, 0x60)) return false;
    r.name_key = c_string(mem::r32(r.event + 0x58));
    r.key = eastl_string(r.event + 0x18) + "|" + eastl_string(r.event + 0x48) + "|" + r.name_key;
    std::vector<u32> subs;
    {
        std::lock_guard lk(g_subs_mutex);
        subs = g_subs;
    }
    for (auto it = subs.rbegin(); it != subs.rend(); ++it) {
        const u32 ss = *it;
        if (!is(ss, kVtCarSubSystem, 0x10)) continue;
        const u32 b = mem::r32(ss + 4), e = mem::r32(ss + 8);
        if (!guest(b, 0) || e < b || (e - b) % 0x40 || e - b > 0x40 * 32 || !guest(b, e - b)) continue;
        std::vector<u32> cars;
        for (u32 p = b; p < e; p += 0x40) cars.push_back(mem::r32(p));
        auto pi = std::find(cars.begin(), cars.end(), r.player);
        if (pi == cars.end()) continue;  // another subsystem (the garage's)
        r.cars = cars;
        r.player_index = (int)(pi - cars.begin());
        break;
    }
    if (r.cars.empty()) {  // at least the player's car
        r.cars = {r.player};
        r.player_index = 0;
    }
    return true;
}

// One car's state: its body (transforms, inertia and speeds), its transform
// component, the bodies of its loose parts (the damage's bumpers and bonnet,
// held to the car by the game's springs: they must move with it, or the
// springs pull the car back to where they are) and its nitro.
//   btRigidBody +0x110 inverse inertia in the world (3 rows), +0x140/+0x150
//               linear/angular velocity
//   RaycastCar +4: the car's actor; actor +0x14/+0x18: its components (begin,
//               end), among them CarDamage and Nitro
//   CarDamage   +0x74/+0x78: its pieces (begin, end; piece and count, 8 bytes
//               each); a CarDamagePieceDetachableSpring has its RigidBody at +0x30
//   Nitro       +0xBC: its level (0..1)
constexpr u32 kBodyA = 0x10, kBodyALen = 0xA0, kBodyB = 0x110, kBodyBLen = 0x50, kXform = 0x10, kXformLen = 0x80;
// The car's own state as its last physics step left it (directions and
// speeds it compares the next step with; put back with the body, or the first
// step after a load sees the car turn and jump in no time and throws it in
// the air): RaycastCar +0xB0..+0x130, and each wheel's +0x60..+0x70 (its
// spin). Wheels: RaycastCar +0x74/+0x78 its axles (12 bytes each, the axle
// first), axle +0x30/+0x34 its wheels (the same).
//   CarSim: kSimA..+kSimLen, then kWheels x kWheelLen
constexpr u32 kSimA = 0xB0, kSimLen = 0x80, kWheelA = 0x60, kWheelLen = 0x10, kWheels = 4;
constexpr u32 kVtAxle = 0xA9D554, kVtWheel = 0xA9D67C;
// Each wheel's ground under it, as its last raycast found it (wheel +0x50
// points 0x50 before a GroundCollisionMaterial): the ray, the point it hit,
// the surface's plane and triangle, in the world. The wheels go on using it
// until they leave that triangle, so after a load it must be the ground there,
// not the ground where the car was a moment before (its plane, carried over
// hundreds of metres, puts the road metres above or under the wheels and the
// suspension throws the car in the air): GroundCollisionMaterial +0x10..+0x100.
constexpr u32 kVtGround = 0xA9D068, kGroundA = 0x10, kGroundLen = 0xF0;
constexpr u32 kBodyBytes = kBodyALen + kBodyBLen;
constexpr u32 kCarBytes = kBodyBytes + kXformLen + kSimLen + kWheels * kWheelLen + kWheels * kGroundLen;
constexpr u32 kRaceA = 0x4C, kRaceLen = 0x24;
constexpr u32 kVtCarDamage = 0xA9C480, kVtSpringPiece = 0xA9C5E0, kVtNitro = 0xA9D118;

bool car_parts(u32 car, u32& body, u32& xform) {
    if (!is(car, kVtRaycastCar, 0x60)) return false;
    const u32 rb = mem::r32(car + 0x44);
    xform = mem::r32(car + 0x50);
    if (!is(rb, kVtRigidBody, 0x20) || !is(xform, kVtTransform, 0x90)) return false;
    body = mem::r32(rb + 0x1C);
    return is(body, kVtBtRigidBody, 0x1D0);
}

// The car's components of one kind (by vtable), from its actor.
u32 component(u32 car, u32 vt, u32 size) {
    const u32 actor = mem::r32(car + 4);
    if (!guest(actor, 0x1C)) return 0;
    const u32 b = mem::r32(actor + 0x14), e = mem::r32(actor + 0x18);
    if (!guest(b, 0) || e < b || e - b > 0x400 || (e - b) % 4 || !guest(b, e - b)) return 0;
    for (u32 p = b; p < e; p += 4)
        if (is(mem::r32(p), vt, size)) return mem::r32(p);
    return 0;
}

// The bodies of a car's loose parts, in the damage's order.
std::vector<u32> piece_bodies(u32 car) {
    std::vector<u32> out;
    const u32 dmg = component(car, kVtCarDamage, 0x80);
    if (!dmg) return out;
    const u32 b = mem::r32(dmg + 0x74), e = mem::r32(dmg + 0x78);
    if (!guest(b, 0) || e < b || e - b > 0x200 || (e - b) % 8 || !guest(b, e - b)) return out;
    for (u32 p = b; p < e; p += 8) {
        const u32 piece = mem::r32(p);
        if (!is(piece, kVtSpringPiece, 0x34)) continue;
        const u32 rb = mem::r32(piece + 0x30);
        if (!is(rb, kVtRigidBody, 0x20)) continue;
        const u32 body = mem::r32(rb + 0x1C);
        if (is(body, kVtBtRigidBody, 0x1D0)) out.push_back(body);
    }
    return out;
}

std::vector<u32> wheels(u32 car) {
    std::vector<u32> out;
    const u32 b = mem::r32(car + 0x74), e = mem::r32(car + 0x78);
    if (!guest(b, 0) || e < b || e - b > 12 * 8 || (e - b) % 12 || !guest(b, e - b)) return out;
    for (u32 a = b; a < e; a += 12) {
        const u32 axle = mem::r32(a);
        if (!is(axle, kVtAxle, 0x38)) continue;
        const u32 wb = mem::r32(axle + 0x30), we = mem::r32(axle + 0x34);
        if (!guest(wb, 0) || we < wb || we - wb > 12 * 8 || (we - wb) % 12 || !guest(wb, we - wb)) continue;
        for (u32 w = wb; w < we; w += 12)
            if (is(mem::r32(w), kVtWheel, kWheelA + kWheelLen)) out.push_back(mem::r32(w));
    }
    return out;
}

u32 ground(u32 wheel) {
    const u32 g = mem::r32(wheel + 0x50) + 0x50;
    return is(g, kVtGround, kGroundA + kGroundLen) ? g : 0;
}

std::vector<u8> body_state(u32 body) {
    std::vector<u8> c(kBodyBytes);
    std::memcpy(c.data(), mem::host(body + kBodyA), kBodyALen);
    std::memcpy(c.data() + kBodyALen, mem::host(body + kBodyB), kBodyBLen);
    return c;
}
// The game's motion state (btRigidBody +0x1F8): the transform Bullet last
// gave the game, 3 rows and the origin at +0x10 (12 bytes of each 16; the
// last word of the third row is something else).
constexpr u32 kVtMotionState = 0xABBAE0;

void set_body_state(u32 body, const u8* c) {
    std::memcpy(mem::host(body + kBodyA), c, kBodyALen);
    std::memcpy(mem::host(body + kBodyB), c + kBodyALen, kBodyBLen);
    std::memset(mem::host(body + 0x1B0), 0, 0x20);  // no force left over from before
    const u32 ms = mem::r32(body + 0x1F8);
    if (is(ms, kVtMotionState, 0x50))
        for (u32 k = 0; k < 4; k++) std::memcpy(mem::host(ms + 0x10 + k * 16), c + k * 16, 12);
}

bool finite_block(const u8* p, size_t n) {
    for (size_t i = 0; i + 4 <= n; i += 4) {
        float f;
        std::memcpy(&f, p + i, 4);
        if (!std::isfinite(f) || std::fabs(f) > 1e7f) return false;
    }
    return true;
}

// ---- the files --------------------------------------------------------------------------
// states/slotN.state: "NFSMWST1", u32 version, then fields with lengths.
constexpr char kMagic[8] = {'N', 'F', 'S', 'M', 'W', 'S', 'T', '1'};
constexpr u32 kVersion = 4;
constexpr int kPicW = 256, kPicH = 144;

struct File {
    std::string key, name_en, name_es;
    float race_time = 0;
    int64_t when = 0;
    u32 player_index = 0;
    struct Car {
        std::vector<u8> car;                  // kCarBytes
        std::vector<std::vector<u8>> pieces;  // kBodyBytes each
        float nitro = -1;
    };
    std::vector<Car> cars;
    std::vector<u8> race;  // kRaceLen
    std::vector<u8> pic;   // kPicW x kPicH RGB, or empty
};

std::string dir() { return paths::root() + "/states"; }
std::string file_path(int slot) { return dir() + "/slot" + std::to_string(slot + 1) + ".state"; }

void put_u32(std::vector<u8>& o, u32 v) { o.insert(o.end(), {(u8)v, (u8)(v >> 8), (u8)(v >> 16), (u8)(v >> 24)}); }
void put_str(std::vector<u8>& o, const std::string& s) {
    put_u32(o, (u32)s.size());
    o.insert(o.end(), s.begin(), s.end());
}
void put_blob(std::vector<u8>& o, const std::vector<u8>& b) {
    put_u32(o, (u32)b.size());
    o.insert(o.end(), b.begin(), b.end());
}
struct Reader {
    const std::vector<u8>& d;
    size_t p = 0;
    bool ok = true;
    u32 u() {
        if (p + 4 > d.size()) return ok = false, 0;
        const u32 v = (u32)d[p] | (u32)d[p + 1] << 8 | (u32)d[p + 2] << 16 | (u32)d[p + 3] << 24;
        p += 4;
        return v;
    }
    std::vector<u8> blob(size_t max) {
        const u32 n = u();
        if (!ok || n > max || p + n > d.size()) return ok = false, std::vector<u8>{};
        std::vector<u8> b(d.begin() + (long)p, d.begin() + (long)(p + n));
        p += n;
        return b;
    }
    std::string str() {
        const auto b = blob(1024);
        return std::string(b.begin(), b.end());
    }
};

bool write_file(int slot, const File& f) {
    std::vector<u8> o(kMagic, kMagic + 8);
    put_u32(o, kVersion);
    put_str(o, f.key);
    put_str(o, f.name_en);
    put_str(o, f.name_es);
    u32 t;
    std::memcpy(&t, &f.race_time, 4);
    put_u32(o, t);
    put_u32(o, (u32)(f.when & 0xFFFFFFFF)), put_u32(o, (u32)((u64)f.when >> 32));
    put_u32(o, f.player_index);
    put_u32(o, (u32)f.cars.size());
    for (const auto& c : f.cars) {
        put_blob(o, c.car);
        put_u32(o, (u32)c.pieces.size());
        for (const auto& p : c.pieces) put_blob(o, p);
        std::memcpy(&t, &c.nitro, 4);
        put_u32(o, t);
    }
    put_blob(o, f.race);
    put_blob(o, f.pic);
    ::mkdir(dir().c_str(), 0755);
    const std::string tmp = file_path(slot) + ".tmp";
    FILE* fp = std::fopen(tmp.c_str(), "wb");
    if (!fp) return false;
    const bool ok = std::fwrite(o.data(), 1, o.size(), fp) == o.size();
    std::fclose(fp);
    if (!ok) {
        std::remove(tmp.c_str());
        return false;
    }
    std::remove(file_path(slot).c_str());
    return std::rename(tmp.c_str(), file_path(slot).c_str()) == 0;
}

bool read_file(int slot, File& f) {
    FILE* fp = std::fopen(file_path(slot).c_str(), "rb");
    if (!fp) return false;
    std::vector<u8> d;
    char buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, fp)) > 0 && d.size() < (4u << 20)) d.insert(d.end(), buf, buf + n);
    std::fclose(fp);
    if (d.size() < 12 || std::memcmp(d.data(), kMagic, 8)) return false;
    Reader r{d, 8};
    if (r.u() != kVersion) return false;
    f.key = r.str();
    f.name_en = r.str();
    f.name_es = r.str();
    u32 t = r.u();
    std::memcpy(&f.race_time, &t, 4);
    const u32 lo = r.u(), hi = r.u();
    f.when = (int64_t)((u64)hi << 32 | lo);
    f.player_index = r.u();
    const u32 cars = r.u();
    if (!r.ok || cars > 32) return false;
    for (u32 i = 0; i < cars; i++) {
        File::Car c;
        c.car = r.blob(kCarBytes);
        if (c.car.size() != kCarBytes) return false;
        const u32 pieces = r.u();
        if (!r.ok || pieces > 16) return false;
        for (u32 k = 0; k < pieces; k++) {
            c.pieces.push_back(r.blob(kBodyBytes));
            if (c.pieces.back().size() != kBodyBytes) return false;
        }
        t = r.u();
        std::memcpy(&c.nitro, &t, 4);
        f.cars.push_back(std::move(c));
    }
    f.race = r.blob(kRaceLen);
    f.pic = r.blob(kPicW * kPicH * 3);
    if (!f.pic.empty() && f.pic.size() != (size_t)kPicW * kPicH * 3) f.pic.clear();
    return r.ok && f.race.size() == kRaceLen && f.player_index < cars;
}

// What the page shows, read from the files once and after each change.
std::mutex g_slots_mutex;
Slot g_slots[kSlots];
bool g_slots_read = false;
std::string g_keys[kSlots];

void refresh_slot(int i) {  // under g_slots_mutex
    File f;
    Slot s;
    const std::string pic = "state_" + std::to_string(i);
    if (read_file(i, f)) {
        s.used = true;
        s.event_en = f.name_en;
        s.event_es = f.name_es;
        s.event_key = f.key;
        s.race_time = f.race_time;
        s.when = f.when;
        if (!f.pic.empty()) {
            std::vector<uint32_t> px((size_t)kPicW * kPicH);
            for (size_t k = 0; k < px.size(); k++)
                px[k] = 0xFF000000u | (u32)f.pic[k * 3] | (u32)f.pic[k * 3 + 1] << 8 | (u32)f.pic[k * 3 + 2] << 16;
            overlay::set_image(pic, kPicW, kPicH, px.data());
            s.picture = pic;
        }
    }
    if (s.picture.empty()) overlay::remove_image(pic);
    g_slots[i] = s;
}

void read_slots() {
    std::lock_guard lk(g_slots_mutex);
    for (int i = 0; i < kSlots; i++) refresh_slot(i);
    g_slots_read = true;
}

// ---- the race's picture ---------------------------------------------------------------
std::atomic<bool> g_pic_wanted{false};
std::mutex g_pic_mutex;
std::vector<u8> g_pic;  // kPicW x kPicH RGB, the last one taken in a race
std::string g_pic_key;  // the race it was taken in

bool exists(const std::string& p) {
    struct stat st {};
    return ::stat(p.c_str(), &st) == 0;
}

// On the GL thread: the frame drawn so far (w x h real pixels), made small.
void grab(int w, int h) {
    using GetIntegerv = void (*)(GLenum, GLint*);
    using BindFramebuffer = void (*)(GLenum, GLuint);
    using PixelStorei = void (*)(GLenum, GLint);
    using ReadPixels = void (*)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*);
    static auto get_int = (GetIntegerv)platform::gl_get_proc("glGetIntegerv");
    static auto bind_fb = (BindFramebuffer)platform::gl_get_proc("glBindFramebuffer");
    static auto store = (PixelStorei)platform::gl_get_proc("glPixelStorei");
    static auto read = (ReadPixels)platform::gl_get_proc("glReadPixels");
    if (!get_int || !bind_fb || !store || !read) return;
    if (w < kPicW || h < kPicH || w > 4096 || h > 4096) return;
    GLint fb = 0, pack = 4;
    get_int(GL_FRAMEBUFFER_BINDING, &fb);
    get_int(GL_PACK_ALIGNMENT, &pack);
    bind_fb(GL_FRAMEBUFFER, 0);
    std::vector<u8> px((size_t)w * h * 4);
    store(GL_PACK_ALIGNMENT, 4);
    read(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    store(GL_PACK_ALIGNMENT, pack);
    bind_fb(GL_FRAMEBUFFER, fb);
    // Box filter down to kPicW x kPicH (GL's rows start at the bottom).
    std::vector<u8> out((size_t)kPicW * kPicH * 3);
    for (int y = 0; y < kPicH; y++) {
        const int y0 = y * h / kPicH, y1 = std::max(y0 + 1, (y + 1) * h / kPicH);
        for (int x = 0; x < kPicW; x++) {
            const int x0 = x * w / kPicW, x1 = std::max(x0 + 1, (x + 1) * w / kPicW);
            u32 r = 0, g = 0, b = 0, n = 0;
            for (int sy = y0; sy < y1; sy += 2)
                for (int sx = x0; sx < x1; sx += 2) {
                    const u8* p = &px[((size_t)(h - 1 - sy) * w + sx) * 4];
                    r += p[0], g += p[1], b += p[2], n++;
                }
            u8* o = &out[((size_t)y * kPicW + x) * 3];
            o[0] = (u8)(r / std::max(1u, n)), o[1] = (u8)(g / std::max(1u, n)), o[2] = (u8)(b / std::max(1u, n));
        }
    }
    std::lock_guard lk(g_pic_mutex);
    g_pic = std::move(out);
}

}  // namespace

void install() {
    elf::Module* m = elf::find("libapp.so");
    if (!m) return;
    g_base = m->base;
    struct Hook {
        u32 off, w0, w1;
        const char* name;
        void (*fn)(cpu::GuestThread&);
    };
    const Hook hooks[] = {
        {kInRaceUpdate, 0xE92D48F0, 0xE28DB010, "states_inrace",
         [](cpu::GuestThread& t) { g_irs = t.regs()[0]; }},
        {kInRaceDtor, 0xE92D4C10, 0xE28DB008, "states_inrace_end",
         [](cpu::GuestThread& t) {
             u32 cur = t.regs()[0];
             g_irs.compare_exchange_strong(cur, 0);
         }},
        {kPlayerUpdate, 0xE92D48F0, 0xE28DB010, "states_player", [](cpu::GuestThread& t) { g_pcc = t.regs()[0]; }},
        {kPlayerDtor, 0xE92D4C10, 0xE28DB008, "states_player_end",
         [](cpu::GuestThread& t) {
             u32 cur = t.regs()[0];
             g_pcc.compare_exchange_strong(cur, 0);
         }},
        {kSubSystemAdd, 0xE92D4C70, 0xE28DB010, "states_cars",
         [](cpu::GuestThread& t) {
             const u32 ss = t.regs()[0];
             std::lock_guard lk(g_subs_mutex);
             if (std::find(g_subs.begin(), g_subs.end(), ss) != g_subs.end()) return;
             g_subs.push_back(ss);
             if (g_subs.size() > 8) g_subs.erase(g_subs.begin());
         }},
    };
    int ok = 0;
    for (const Hook& h : hooks) {
        const u32 f = m->base + h.off;
        if (mem::r32(f) != h.w0 || mem::r32(f + 4) != h.w1) continue;
        if (hook::inline_pre(f, thunks::add(h.name, h.fn))) ok++;
    }
    if (ok != (int)(sizeof hooks / sizeof hooks[0])) {
        LOGW("save states: the game's race code is not where expected; save states are off");
        g_base = 0;
        return;
    }
    LOGI("save states: on (%s)", paths::display(dir()).c_str());
}

void frame() {
    if (!g_slots_read) read_slots();
}

bool in_race() {
    Race r;
    return g_base && current(r);
}

std::string current_event() {
    Race r;
    if (!g_base || !current(r)) return {};
    return obb_patch::game_text(r.name_key, lang::spanish());
}

Result save(int slot) {
    if (slot < 0 || slot >= kSlots) return Result::Failed;
    Race r;
    if (!g_base || !current(r)) return Result::NotInRace;
    File f;
    f.key = r.key;
    f.name_en = obb_patch::game_text(r.name_key, false);
    f.name_es = obb_patch::game_text(r.name_key, true);
    if (f.name_en.empty()) f.name_en = r.name_key;
    if (f.name_es.empty()) f.name_es = f.name_en;
    float clock;
    const u32 t = mem::r32(r.irs + kRaceA);
    std::memcpy(&clock, &t, 4);
    f.race_time = std::isfinite(clock) ? clock : 0;
    f.when = (int64_t)std::time(nullptr);
    f.player_index = (u32)r.player_index;
    for (u32 car : r.cars) {
        u32 body = 0, xform = 0;
        if (!car_parts(car, body, xform)) return Result::Failed;
        File::Car c;
        c.car = body_state(body);
        c.car.insert(c.car.end(), mem::host(xform + kXform), mem::host(xform + kXform) + kXformLen);
        c.car.insert(c.car.end(), mem::host(car + kSimA), mem::host(car + kSimA) + kSimLen);
        const std::vector<u32> ws = wheels(car);
        for (u32 k = 0; k < kWheels; k++) {
            if (k < ws.size()) c.car.insert(c.car.end(), mem::host(ws[k] + kWheelA), mem::host(ws[k] + kWheelA) + kWheelLen);
            else c.car.insert(c.car.end(), kWheelLen, 0);
        }
        for (u32 k = 0; k < kWheels; k++) {
            const u32 g = k < ws.size() ? ground(ws[k]) : 0;
            if (g) c.car.insert(c.car.end(), mem::host(g + kGroundA), mem::host(g + kGroundA) + kGroundLen);
            else c.car.insert(c.car.end(), kGroundLen, 0);
        }
        for (u32 pb : piece_bodies(car)) c.pieces.push_back(body_state(pb));
        if (const u32 nitro = component(car, kVtNitro, 0xC0)) {
            const u32 v = mem::r32(nitro + 0xBC);
            std::memcpy(&c.nitro, &v, 4);
        }
        f.cars.push_back(std::move(c));
    }
    f.race.assign(mem::host(r.irs + kRaceA), mem::host(r.irs + kRaceA) + kRaceLen);
    {
        std::lock_guard lk(g_pic_mutex);
        if (g_pic_key == r.key) f.pic = g_pic;
    }
    if (!write_file(slot, f)) {
        LOGW("save states: cannot write %s", paths::display(file_path(slot)).c_str());
        return Result::Failed;
    }
    {
        std::lock_guard lk(g_slots_mutex);
        refresh_slot(slot);
    }
    LOGI("save states: slot %d saved: %s at %.2f s, %zu cars", slot + 1, f.name_en.c_str(), f.race_time,
         f.cars.size());
    return Result::Saved;
}

Result load(int slot) {
    if (slot < 0 || slot >= kSlots) return Result::Failed;
    File f;
    if (!read_file(slot, f)) return exists(file_path(slot)) ? Result::Incompatible : Result::Empty;
    Race r;
    if (!g_base || !current(r)) return Result::NotInRace;
    if (f.key != r.key) return Result::OtherEvent;
    if ((int)f.player_index != r.player_index || f.cars.empty()) return Result::Incompatible;
    // Everything checked before anything is written.
    for (const auto& c : f.cars) {
        if (!finite_block(c.car.data(), kBodyBytes + kXformLen)) return Result::Incompatible;
        for (const auto& p : c.pieces)
            if (!finite_block(p.data(), p.size())) return Result::Incompatible;
    }
    const size_t n = std::min(f.cars.size(), r.cars.size());
    struct Target {
        u32 body = 0, xform = 0;
        std::vector<u32> pieces;
        u32 nitro = 0;
    };
    std::vector<Target> to(n);
    for (size_t i = 0; i < n; i++) {
        if (!car_parts(r.cars[i], to[i].body, to[i].xform)) return Result::Failed;
        to[i].pieces = piece_bodies(r.cars[i]);
        to[i].nitro = component(r.cars[i], kVtNitro, 0xC0);
    }
    // Everything that makes the race what it was (see the offsets above). The
    // NFSMW_STATE_PARTS bits leave some out, for tests: 1 the bodies, 2 the
    // transform components, 4 the inertia, 8 the cars' own state and wheels,
    // 16 the motion states, 32 the loose parts, 64 the other cars, 128 the
    // race clock and nitro, 256 the ground under the wheels.
    static const char* env = std::getenv("NFSMW_STATE_PARTS");
    const int bits = env ? std::atoi(env) : 511;
    for (size_t i = 0; i < n; i++) {
        const bool player = (int)i == r.player_index;
        if (!player && !(bits & 64)) continue;
        const File::Car& c = f.cars[i];
        const u32 body = to[i].body;
        if (bits & 1) {
            std::memcpy(mem::host(body + kBodyA), c.car.data(), kBodyALen);
            std::memcpy(mem::host(body + 0x140), c.car.data() + kBodyALen + 0x30, 0x20);
            std::memset(mem::host(body + 0x1B0), 0, 0x20);
        }
        if (bits & 4) std::memcpy(mem::host(body + kBodyB), c.car.data() + kBodyALen, 0x30);
        if (bits & 16) {
            const u32 ms = mem::r32(body + 0x1F8);
            if (is(ms, kVtMotionState, 0x50))
                for (u32 k = 0; k < 4; k++) std::memcpy(mem::host(ms + 0x10 + k * 16), c.car.data() + k * 16, 12);
        }
        if (bits & 2) std::memcpy(mem::host(to[i].xform + kXform), c.car.data() + kBodyBytes, kXformLen);
        if (bits & 8) {
            const u8* sim = c.car.data() + kBodyBytes + kXformLen;
            std::memcpy(mem::host(r.cars[i] + kSimA), sim, kSimLen);
            const std::vector<u32> ws = wheels(r.cars[i]);
            for (u32 k = 0; k < kWheels && k < ws.size(); k++)
                std::memcpy(mem::host(ws[k] + kWheelA), sim + kSimLen + k * kWheelLen, kWheelLen);
        }
        if (bits & 256) {
            const std::vector<u32> ws = wheels(r.cars[i]);
            const u8* gd = c.car.data() + kBodyBytes + kXformLen + kSimLen + kWheels * kWheelLen;
            for (u32 k = 0; k < kWheels && k < ws.size(); k++) {
                const u32 g = ground(ws[k]);
                if (!g) continue;
                bool any = false;
                for (u32 q = 0; q < kGroundLen; q++) any |= gd[k * kGroundLen + q] != 0;
                if (any) std::memcpy(mem::host(g + kGroundA), gd + k * kGroundLen, kGroundLen);
            }
        }
        if (bits & 512) {
            for (u32 w : wheels(r.cars[i]))
                if (const u32 g = ground(w)) std::memset(mem::host(g + kGroundA), 0, kGroundLen);
        }
        if (bits & 32) {
            if (to[i].pieces.size() == c.pieces.size()) {
                for (size_t k = 0; k < c.pieces.size(); k++) set_body_state(to[i].pieces[k], c.pieces[k].data());
            } else {
                for (u32 pb : to[i].pieces) {
                    std::memcpy(mem::host(pb + kBodyA), c.car.data(), kBodyALen);
                    std::memcpy(mem::host(pb + 0x140), c.car.data() + kBodyALen + 0x30, 0x20);
                    std::memset(mem::host(pb + 0x1B0), 0, 0x20);
                }
            }
        }
        if ((bits & 128) && to[i].nitro && c.nitro >= 0 && c.nitro <= 1.0001f) {
            u32 v;
            std::memcpy(&v, &c.nitro, 4);
            mem::w32(to[i].nitro + 0xBC, v);
        }
    }
    if (bits & 128) std::memcpy(mem::host(r.irs + kRaceA), f.race.data(), kRaceLen);
    achievements::add(achievements::kStatesLoaded);
    LOGI("save states: slot %d loaded: %s at %.2f s (%zu of %zu cars)", slot + 1, f.name_en.c_str(), f.race_time, n,
         f.cars.size());
    return Result::Loaded;
}

Result remove(int slot) {
    if (slot < 0 || slot >= kSlots) return Result::Failed;
    if (std::remove(file_path(slot).c_str()) != 0) return Result::Empty;
    std::lock_guard lk(g_slots_mutex);
    refresh_slot(slot);
    return Result::Deleted;
}

void debug_check(const char* tag) {
    Race r;
    if (!g_base || !current(r)) return;
    u32 body = 0, xform = 0;
    if (!car_parts(r.player, body, xform)) return;
    auto f = [&](u32 a) {
        float v;
        const u32 w = mem::r32(a);
        std::memcpy(&v, &w, 4);
        return v;
    };
    LOGI("state check %s: up %.2f %.2f %.2f pos %.1f %.1f %.1f vel %.1f %.1f %.1f", tag, f(body + 0x14), f(body + 0x24),
         f(body + 0x34), f(body + 0x40), f(body + 0x44), f(body + 0x48), f(body + 0x140), f(body + 0x144),
         f(body + 0x148));
}

const char* result_text(Result r) {
    switch (r) {
    case Result::Saved: return lang::tr("State saved.", "Estado guardado.");
    case Result::Loaded: return lang::tr("State loaded.", "Estado cargado.");
    case Result::Deleted: return lang::tr("State deleted.", "Estado borrado.");
    case Result::Empty: return lang::tr("This slot is empty.", "Esta ranura est\xC3\xA1 vac\xC3\xAD""a.");
    case Result::NotInRace: return lang::tr("Only during a race.", "Solo durante una carrera.");
    case Result::OtherEvent:
        return lang::tr("This state is from another event.", "Este estado es de otra prueba.");
    case Result::Incompatible:
        return lang::tr("This state cannot be loaded in this race.", "Este estado no se puede cargar en esta carrera.");
    case Result::Failed: return lang::tr("Could not do it, sorry.", "No se pudo hacer.");
    default: return "";
    }
}

Slot slot(int i) {
    if (!g_slots_read) read_slots();
    std::lock_guard lk(g_slots_mutex);
    Slot s = g_slots[std::clamp(i, 0, kSlots - 1)];
    Race r;
    s.same_event = s.used && g_base && current(r) && r.key == s.event_key;
    return s;
}

void request_picture() {
    if (g_base && g_irs) g_pic_wanted = true;
}

void capture_picture(int screen_w, int screen_h) {
    if (!g_pic_wanted.exchange(false)) return;
    Race r;
    if (!current(r)) return;
    const float k = hle::gl_output_scale();
    const int w = (int)std::lround(screen_w * k), h = (int)std::lround(screen_h * k);
    hle::glq::sync([w, h] { grab(w, h); });
    std::lock_guard lk(g_pic_mutex);
    g_pic_key = r.key;
}

}  // namespace game::states
