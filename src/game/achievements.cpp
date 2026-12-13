#include "game/achievements.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <deque>
#include <mutex>

#include "core/common.h"
#include "core/cpu.h"
#include "core/elf.h"
#include "core/hook.h"
#include "core/memory.h"
#include "core/thunks.h"
#include "game/achievement_icons.h"
#include "game/custom_music.h"
#include "game/lang.h"
#include "game/motion.h"
#include "game/overlay.h"
#include "game/paths.h"
#include "game/prefs.h"

namespace game::achievements {

namespace {

// The game's counters, by their place in its list (libapp.so 0x9d78c4:
// DriftTotalMetres, DriftContinuousMetres, MaxSpeedMPH, ...).
enum Metric {
    kDriftTotal = 0, kDriftLongest = 1, kTakedownCop = 3, kNitroFinish = 4, kUniqueComplete = 6,
    kUniqueSilver = 7, kUniqueWon = 8, kRacesWon = 9, kSpeedRunWon = 10, kRoadRaceWon = 11, kHotRideWon = 12,
    kTimeTrialWon = 13, kTutorial = 14, kRivals = 15, kWinNoDamage = 17, kJumpTotal = 19, kJumpLongest = 20,
    kRaceWithMods = 22, kBillboards = 24, kCollectCar = 26, kCollectAllFirst = 27, kCollectAllLast = 35,
    kRepaint = 42,
};
// Where an achievement's progress comes from.
enum Source { kMetric, kAnyCollectAll, kStat };
struct Def {
    Info info;
    Source src;
    int which;  // the metric or the stat
};

const Def kDefs[] = {
    {{"keys_to_the_city", {"Keys to the City", "Las llaves de la ciudad"},
      {"Finish the opening race in Fairhaven.", "Termina la carrera inicial en Fairhaven."}, 1, 0}, kMetric, kTutorial},
    {{"hat_trick", {"Hat Trick", "Triplete"}, {"Take gold in 3 events.", "Gana el oro en 3 pruebas."}, 3, 0},
     kMetric, kRacesWon},
    {{"gold_rush", {"Gold Rush", "Fiebre del oro"}, {"Take gold in 15 events.", "Gana el oro en 15 pruebas."}, 15, 0},
     kMetric, kRacesWon},
    {{"untouchable", {"Untouchable", "Intocable"}, {"Take gold in 75 events.", "Gana el oro en 75 pruebas."}, 75, 0},
     kMetric, kRacesWon},
    {{"sightseer", {"Sightseer", "Turista"},
      {"Finish 15 different events.", "Termina 15 pruebas distintas."}, 15, 0}, kMetric, kUniqueComplete},
    {{"silver_lining", {"Silver Lining", "No todo es oro"},
      {"Take silver or better in 25 different events.", "Gana la plata o el oro en 25 pruebas distintas."}, 25, 0},
     kMetric, kUniqueSilver},
    {{"city_champion", {"City Champion", "Campe\xC3\xB3n de la ciudad"},
      {"Take gold in 40 different events.", "Gana el oro en 40 pruebas distintas."}, 40, 0}, kMetric, kUniqueWon},
    {{"radar_buster", {"Radar Buster", "Burlarradares"},
      {"Take gold in 3 Speed Run events.", "Gana el oro en 3 pruebas Speed Run."}, 3, 0}, kMetric, kSpeedRunWon},
    {{"street_king", {"Street King", "Rey de la calle"},
      {"Take gold in 3 Street Race events.", "Gana el oro en 3 carreras callejeras."}, 3, 0}, kMetric, kRoadRaceWon},
    {{"hot_seat", {"Hot Seat", "Asiento caliente"},
      {"Take gold in 3 Hot Ride events.", "Gana el oro en 3 pruebas Hot Ride."}, 3, 0}, kMetric, kHotRideWon},
    {{"against_the_clock", {"Against the Clock", "Contrarreloj"},
      {"Take gold in 3 Checkpoint events.", "Gana el oro en 3 pruebas de puntos de control."}, 3, 0}, kMetric,
     kTimeTrialWon},
    {{"on_the_list", {"On the List", "En la lista"},
      {"Beat your first Most Wanted racer.", "Vence a tu primer piloto Most Wanted."}, 1, 0}, kMetric, kRivals},
    {{"halfway_up", {"Halfway Up", "A mitad de camino"},
      {"Beat 5 Most Wanted racers.", "Vence a 5 pilotos Most Wanted."}, 5, 0}, kMetric, kRivals},
    {{"top_of_fairhaven", {"Top of Fairhaven", "Lo m\xC3\xA1s alto de Fairhaven"},
      {"Beat all 10 Most Wanted racers.", "Vence a los 10 pilotos Most Wanted."}, 10, 0}, kMetric, kRivals},
    {{"sideways", {"Sideways", "De lado"}, {"Drift 2 km in total.", "Derrapa 2 km en total."}, 2000, 1}, kMetric,
     kDriftTotal},
    {{"smoke_show", {"Smoke Show", "Cortina de humo"}, {"Drift 25 km in total.", "Derrapa 25 km en total."}, 25000, 1},
     kMetric, kDriftTotal},
    {{"rubber_burner", {"Rubber Burner", "Quemagomas"},
      {"Drift 100 km in total.", "Derrapa 100 km en total."}, 100000, 1}, kMetric, kDriftTotal},
    {{"long_slide", {"One Long Slide", "Un derrape eterno"},
      {"Drift 400 m in one go.", "Derrapa 400 m seguidos."}, 400, 2}, kMetric, kDriftLongest},
    {{"frequent_flyer", {"Frequent Flyer", "Viajero frecuente"},
      {"Jump 1 km in total.", "Salta 1 km en total."}, 1000, 1}, kMetric, kJumpTotal},
    {{"big_air", {"Big Air", "Gran salto"}, {"Jump 80 m in one go.", "Salta 80 m de una vez."}, 80, 2}, kMetric,
     kJumpLongest},
    {{"badge_breaker", {"Badge Breaker", "Rompeplacas"},
      {"Take down 10 police cars.", "Derriba 10 coches de polic\xC3\xAD""a."}, 10, 0}, kMetric, kTakedownCop},
    {{"precinct_nightmare", {"Precinct Nightmare", "Pesadilla de comisar\xC3\xAD""a"},
      {"Take down 60 police cars.", "Derriba 60 coches de polic\xC3\xAD""a."}, 60, 0}, kMetric, kTakedownCop},
    {{"nitro_finish", {"Nitro Photo Finish", "Final con nitro"},
      {"Win 3 events with nitrous across the line.", "Gana 3 pruebas cruzando la meta con nitro."}, 3, 0}, kMetric,
     kNitroFinish},
    {{"not_a_scratch", {"Not a Scratch", "Ni un rasgu\xC3\xB1o"},
      {"Win 3 events without taking damage.", "Gana 3 pruebas sin recibir da\xC3\xB1os."}, 3, 0}, kMetric,
     kWinNoDamage},
    {{"ad_blocker", {"Ad Blocker", "Bloqueador de anuncios"},
      {"Smash 10 billboards.", "Rompe 10 vallas publicitarias."}, 10, 0}, kMetric, kBillboards},
    {{"growing_garage", {"Growing Garage", "Garaje en marcha"}, {"Own 3 cars.", "Ten 3 coches."}, 3, 0}, kMetric,
     kCollectCar},
    {{"collector", {"Collector", "Coleccionista"}, {"Own 15 cars.", "Ten 15 coches."}, 15, 0}, kMetric, kCollectCar},
    {{"showroom", {"Showroom", "Concesionario"}, {"Own 40 cars.", "Ten 40 coches."}, 40, 0}, kMetric, kCollectCar},
    {{"full_set", {"Full Set", "Colecci\xC3\xB3n completa"},
      {"Own every car of one class.", "Ten todos los coches de una clase."}, 1, 0}, kAnyCollectAll, 0},
    {{"fresh_paint", {"Fresh Paint", "Pintura fresca"}, {"Repaint a car.", "Pinta un coche."}, 1, 0}, kMetric,
     kRepaint},
    {{"tuned_in", {"Tuned In", "A punto"},
      {"Race 25 events with mods fitted.", "Corre 25 pruebas con mejoras instaladas."}, 25, 0}, kMetric,
     kRaceWithMods},
    {{"crumple_zone", {"Crumple Zone", "Zona de deformaci\xC3\xB3n"},
      {"Crash 100 times.", "Choca 100 veces."}, 100, 0}, kStat, kCrashes},
    {{"nitro_junkie", {"Nitro Junkie", "Adicto al nitro"},
      {"Fire your nitrous 250 times.", "Usa el nitro 250 veces."}, 250, 0}, kStat, kNitro},
    {{"steady_hands", {"Steady Hands", "Pulso firme"},
      {"Take gold with tilt steering on.", "Gana el oro con la direcci\xC3\xB3n por inclinaci\xC3\xB3n."}, 1, 0}, kStat,
     kGyroWins},
    {{"second_chance", {"Second Chance", "Segunda oportunidad"},
      {"Load a save state during a race.", "Carga un estado guardado en una carrera."}, 1, 0}, kStat, kStatesLoaded},
    {{"mixtape", {"Mixtape", "Tu propia mezcla"},
      {"Race to one of your own songs.", "Corre con una de tus canciones."}, 1, 0}, kStat, kSongsHeard},
    {{"long_haul", {"Long Haul", "Largo recorrido"},
      {"Play for 10 hours.", "Juega 10 horas."}, 36000, 3}, kStat, kPlaySeconds},
};
constexpr size_t kCount = sizeof kDefs / sizeof kDefs[0];

std::mutex g_mutex;  // g_entries, g_notices, the file
Entry g_entries[kCount];
std::atomic<int64_t> g_stats[kStats];
bool g_loaded = false, g_dirty = false;
float g_play_unsaved = 0;
std::atomic<u32> g_metrics{0};  // the game's metrics object (guest), once seen
bool g_first_check = true;
int g_last_wins = -1;
float g_since_check = 0, g_since_save = 0;

struct Notice {
    std::vector<size_t> which;  // one achievement, or several unlocked together
    float age = 0;
};
std::deque<Notice> g_notices;

std::string file_path() { return paths::root() + "/achievements.txt"; }

// ---- the game's counters --------------------------------------------------------------
bool guest(u32 a, u32 n) { return a >= mem::NULL_GUARD_END && (u64)a + n <= mem::g_size; }

// The metrics object keeps the counters in an eastl hash_map<int, int>:
// buckets at +0x64, their count at +0x68, nodes {key, value, next}. A counter
// the game never touched is not in it (0). False if the object does not look
// like one (any more).
bool metrics_ok(u32 obj) {
    if (!guest(obj, 0x6C)) return false;
    const u32 buckets = mem::r32(obj + 0x64), n = mem::r32(obj + 0x68);
    return n > 0 && n <= 4096 && guest(buckets, n * 4);
}
bool metric(u32 obj, u32 key, int& out) {
    out = 0;
    if (!metrics_ok(obj)) return false;
    const u32 buckets = mem::r32(obj + 0x64), n = mem::r32(obj + 0x68);
    u32 node = mem::r32(buckets + (key % n) * 4);
    for (int i = 0; node && i < 64; i++) {
        if (!guest(node, 12)) return false;
        if (mem::r32(node) == key) {
            out = (int)mem::r32(node + 4);
            return true;
        }
        node = mem::r32(node + 8);
    }
    return true;
}

void on_metric(u32 obj) {
    if (g_metrics.exchange(obj) != obj) LOGI("achievements: the game's counters at %08X", obj);
}

// ---- file ---------------------------------------------------------------------------
const char* const kStatNames[kStats] = {"crashes", "nitro", "play_seconds", "states_loaded", "songs_heard",
                                        "gyro_wins"};

void load_file() {
    FILE* f = std::fopen(file_path().c_str(), "rb");
    if (!f) return;
    char line[256];
    while (std::fgets(line, sizeof line, f)) {
        char key[64] = {}, val[64] = {};
        if (line[0] == '#') continue;
        if (std::sscanf(line, " stat %63[^= ] = %63s", key, val) == 2) {
            for (int s = 0; s < kStats; s++)
                if (!std::strcmp(key, kStatNames[s])) g_stats[s] = std::strtoll(val, nullptr, 10);
            continue;
        }
        long long when = 0;
        if (std::sscanf(line, " %63[^= ] = unlocked %lld", key, &when) == 2)
            for (size_t i = 0; i < kCount; i++)
                if (!std::strcmp(key, kDefs[i].info.id)) g_entries[i].unlocked = true, g_entries[i].when = when;
    }
    std::fclose(f);
}

void save_file() {  // under g_mutex
    const std::string tmp = file_path() + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) {
        LOGW("achievements: cannot write %s", paths::display(file_path()).c_str());
        return;
    }
    std::fprintf(f, "# NFS Most Wanted 2012 (Switch port): achievements. id = unlocked <time> (seconds since 1970)\n");
    std::fprintf(f, "# and the port's own counters. Deleting this file starts them again.\n");
    for (size_t i = 0; i < kCount; i++)
        if (g_entries[i].unlocked)
            std::fprintf(f, "%s = unlocked %lld\n", kDefs[i].info.id, (long long)g_entries[i].when);
    for (int s = 0; s < kStats; s++) std::fprintf(f, "stat %s = %lld\n", kStatNames[s], (long long)g_stats[s].load());
    std::fclose(f);
    std::remove(file_path().c_str());
    std::rename(tmp.c_str(), file_path().c_str());
    g_dirty = false;
}

// ---- checks ---------------------------------------------------------------------------
void check() {
    const u32 obj = g_metrics;
    int m[48] = {};
    bool have = false;
    if (obj && metrics_ok(obj)) {
        have = true;
        for (int k = 0; k < 46 && have; k++) have = metric(obj, (u32)k, m[k]);
    }
    // A race won with tilt steering: the wins counter went up while it was on.
    if (have) {
        if (g_last_wins >= 0 && m[kRacesWon] > g_last_wins && motion::enabled()) add(kGyroWins);
        g_last_wins = m[kRacesWon];
    }
    if (custom_music::playing_custom() && g_stats[kSongsHeard] == 0) add(kSongsHeard);
    std::vector<size_t> fresh;
    const int64_t now = (int64_t)std::time(nullptr);
    {
        std::lock_guard lk(g_mutex);
        for (size_t i = 0; i < kCount; i++) {
            const Def& d = kDefs[i];
            int progress = 0;
            bool known = true;
            switch (d.src) {
            case kMetric: progress = m[d.which], known = have; break;
            case kAnyCollectAll:
                for (int k = kCollectAllFirst; k <= kCollectAllLast; k++) progress = std::max(progress, m[k] > 0 ? 1 : 0);
                known = have;
                break;
            case kStat: progress = (int)std::min<int64_t>(g_stats[d.which], 1 << 30); break;
            }
            if (!known) continue;
            g_entries[i].progress = std::max(0, progress);
            if (!g_entries[i].unlocked && progress >= d.info.goal) {
                g_entries[i].unlocked = true;
                g_entries[i].when = now;
                g_dirty = true;
                fresh.push_back(i);
                LOGI("achievements: unlocked \"%s\"", d.info.name[0]);
            }
        }
        if (!fresh.empty() && prefs::get().achievement_notices) {
            // The first look at a career that already has some: one notice for all.
            if (g_first_check && fresh.size() > 1) g_notices.push_back({fresh, 0});
            else
                for (size_t i : fresh) g_notices.push_back({{i}, 0});
        }
        if (g_dirty) save_file();
    }
    if (have && g_first_check) {
        g_first_check = false;
        LOGI("achievements: %zu of %zu unlocked; the game's counters: drift %d m (longest %d), jumps %d m (longest "
             "%d), wins %d, events finished %d, cops %d, rivals %d, cars %d, billboards %d",
             unlocked(), kCount, m[kDriftTotal], m[kDriftLongest], m[kJumpTotal], m[kJumpLongest], m[kRacesWon],
             m[kUniqueComplete], m[kTakedownCop], m[kRivals], m[kCollectCar], m[kBillboards]);
    }
}

std::string fmt_progress(const Info& in, int p) {
    char b[64];
    const bool es = lang::spanish();
    p = std::min(p, in.goal);
    switch (in.unit) {
    case 1:
        std::snprintf(b, sizeof b, "%.1f / %d km", p / 1000.0, in.goal / 1000);
        if (es)
            for (char* c = b; *c; c++)
                if (*c == '.') *c = ',';
        break;
    case 2: std::snprintf(b, sizeof b, "%d / %d m", p, in.goal); break;
    case 3: std::snprintf(b, sizeof b, "%d / %d h", p / 3600, in.goal / 3600); break;
    default: std::snprintf(b, sizeof b, "%d / %d", p, in.goal); break;
    }
    return b;
}

}  // namespace

void install() {
    {
        std::lock_guard lk(g_mutex);
        if (!g_loaded) {
            g_loaded = true;
            load_file();
        }
    }
    elf::Module* m = elf::find("libapp.so");
    if (!m) return;
    // The game's metric functions, Add(metric, n) and Set(metric, value):
    // their `this` is the object with the counters. The game adds 0 to one of
    // them at start-up, so it is known before the first race.
    struct {
        u32 off, w0, w1;
    } const kFns[] = {{0x228764, 0xE92D4BF0, 0xE28DB018}, {0x228da0, 0xE92D4C70, 0xE28DB010}};
    int hooked = 0;
    for (const auto& fn : kFns) {
        const u32 f = m->base + fn.off;
        if (mem::r32(f) != fn.w0 || mem::r32(f + 4) != fn.w1) continue;
        const u32 stub = thunks::add("achievements_metric_" + std::to_string(fn.off),
                                     [](cpu::GuestThread& t) { on_metric(t.regs()[0]); });
        if (hook::inline_pre(f, stub)) hooked++;
    }
    if (hooked != 2)
        LOGW("achievements: the game's counters are not where expected; only the port's own achievements count");
    LOGI("achievements: %zu of %zu unlocked (%s)", unlocked(), kCount, paths::display(file_path()).c_str());
}

void tick(float seconds) {
    seconds = std::clamp(seconds, 0.f, 0.25f);
    g_play_unsaved += seconds;
    if (g_play_unsaved >= 1.f) {
        const int whole = (int)g_play_unsaved;
        g_stats[kPlaySeconds] += whole;
        g_play_unsaved -= (float)whole;
    }
    g_since_check += seconds;
    g_since_save += seconds;
    if (g_since_check >= 1.f) {
        g_since_check = 0;
        check();
    }
    // The counters are written now and then even when nothing unlocks.
    if (g_since_save >= 60.f) {
        g_since_save = 0;
        std::lock_guard lk(g_mutex);
        save_file();
    }
    std::lock_guard lk(g_mutex);
    if (!g_notices.empty()) g_notices.front().age += seconds;
    if (!g_notices.empty() && g_notices.front().age > 4.5f) g_notices.pop_front();
}

void add(Stat s, int n) {
    if (s >= 0 && s < kStats) g_stats[s] += n;
}

size_t count() { return kCount; }
const Info& info(size_t i) { return kDefs[std::min(i, kCount - 1)].info; }
Entry entry(size_t i) {
    std::lock_guard lk(g_mutex);
    return g_entries[std::min(i, kCount - 1)];
}
size_t unlocked() {
    size_t n = 0;
    for (const Entry& e : g_entries) n += e.unlocked;
    return n;
}

std::string icon_image(const char* id) {
    const std::string name = std::string("icon_") + id;
    if (overlay::has_image(name)) return name;
    for (const icons::Icon& ic : icons::kIcons)
        if (!std::strcmp(ic.id, id)) {
            uint32_t px[256];
            for (int k = 0; k < 256; k++) px[k] = icons::kPalette[ic.px[k]];
            overlay::set_image(name, 16, 16, px);
            return name;
        }
    return name;
}

std::string progress_text(size_t i) {
    const Info& in = info(i);
    return fmt_progress(in, entry(i).progress);
}

void draw_notices(int W, int H) {
    Notice n;
    {
        std::lock_guard lk(g_mutex);
        if (g_notices.empty()) return;
        n = g_notices.front();
    }
    using namespace overlay;
    const float u = H / 720.f;
    // Slides down from the top, stays, slides up again.
    const float t = n.age, in = std::min(1.f, t / 0.3f), out = std::min(1.f, std::max(0.f, (4.5f - t) / 0.3f));
    const float k = std::min(in, out), ease = 1 - (1 - k) * (1 - k);
    const bool es = lang::spanish();
    const std::string head = n.which.size() > 1
                                 ? std::to_string(n.which.size()) + (es ? " LOGROS DESBLOQUEADOS" : " ACHIEVEMENTS UNLOCKED")
                                 : (es ? "LOGRO DESBLOQUEADO" : "ACHIEVEMENT UNLOCKED");
    const Info& first = info(n.which.front());
    const std::string name = n.which.size() > 1 ? (es ? "Mira la lista en Opciones > LOGROS" : "See them in Options > ACHIEVEMENTS")
                                                : first.name[es ? 1 : 0];
    if (!begin(W, H)) return;
    const float w = std::max(text_width(head, 15 * u), text_width(name, 24 * u)) + 130 * u, h = 84 * u;
    const float x0 = (W - w) / 2, y0 = -h + (h + 14 * u) * ease, x1 = x0 + w, y1 = y0 + h;
    const float a = ease;
    // The game's style: a dark slanted plate, a red edge, white capitals.
    const float s = 14 * u;  // slant
    const float plate[8] = {x0 + s, y0, x1, y0, x1 - s, y1, x0, y1};
    const Color dark{0.10f, 0.11f, 0.12f, 0.94f * a}, darker{0.05f, 0.05f, 0.06f, 0.94f * a};
    const Color cols[4] = {dark, dark, darker, darker};
    glow(x0 + s / 2, y0, x1 - s / 2, y1, 10 * u, {0.f, 0.f, 0.f, 0.35f * a});
    quad4(plate, cols);
    const float edge[8] = {x0 + s, y0, x1, y0, x1 - 0.06f * s, y0 + 4 * u, x0 + s - 0.06f * s, y0 + 4 * u};
    const Color red{kGameRed.r, kGameRed.g, kGameRed.b, a};
    const Color reds[4] = {red, red, red, red};
    quad4(edge, reds);
    // The icon on a tile.
    const float ts = 60 * u, tx = x0 + s + 6 * u, ty = y0 + (h - ts) / 2 + 2 * u;
    rect(tx, ty, tx + ts, ty + ts, {0.22f, 0.24f, 0.27f, a});
    frame(tx, ty, tx + ts, ty + ts, std::max(1.f, std::round(u)), {1.f, 1.f, 1.f, 0.15f * a});
    const std::string icon = n.which.size() > 1 ? icon_image("untouchable") : icon_image(first.id);
    image(tx + 6 * u, ty + 6 * u, tx + ts - 6 * u, ty + ts - 6 * u, icon, a);
    const float lx = tx + ts + 16 * u;
    text(lx, y0 + 34 * u, 15 * u, head, {kGameRed.r + 0.1f, kGameRed.g + 0.15f, kGameRed.b + 0.15f, a});
    text(lx, y0 + 64 * u, 24 * u, name, {1.f, 1.f, 1.f, a});
    end();
}

}  // namespace game::achievements
