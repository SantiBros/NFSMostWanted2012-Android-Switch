#include "game/settings_page.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "game/achievements.h"
#include "game/custom_music.h"
#include "game/lang.h"
#include "game/overlay.h"
#include "game/perf.h"
#include "game/port_draw.h"
#include "game/prefs.h"
#include "game/setting_item.h"
#include "game/update.h"
#include "hle/hle.h"

#ifndef NFSMW_VERSION
#define NFSMW_VERSION "0.0.0"
#endif

namespace game::settings_page {

namespace {
using namespace overlay;
using namespace port_draw;
using prefs::Values;
using setting::Choice;
using setting::fmt;
using setting::Item;
using setting::Kind;
using setting::mhz_text;
using platform::InputState;

constexpr const char* kMenu = "game settings";  // for the log

std::string T(const char* en, const char* es) { return lang::spanish() ? es : en; }

enum Tab { kGraphics, kPerformance, kControls, kUpdates, kTabs };
std::string tab_name(int t) {
    switch (t) {
    case kGraphics: return T("GRAPHICS", "GR\xC3\x81""FICOS");
    case kPerformance: return T("PERFORMANCE", "RENDIMIENTO");
    case kControls: return T("CONTROLS & SOUND", "CONTROLES Y SONIDO");
    default: return T("UPDATES", "ACTUALIZACIONES");
    }
}

std::string tier_text(int tier) {
    static const char* const en[] = {"Highest", "High", "Medium", "Low"};
    static const char* const es[] = {"M\xC3\xA1ximo", "Alto", "Medio", "Bajo"};
    tier = std::clamp(tier, 0, 3);
    return lang::spanish() ? es[tier] : en[tier];
}

int g_tab = kGraphics;
int g_sel = 0;
std::vector<Item> g_items;
std::string g_flash;
s64 g_flash_until = 0, g_now = 0;

struct Repeat {
    bool held = false;
    s64 next = 0;
    bool fire(bool down, s64 now) {
        if (!down) return held = false;
        if (!held) return held = true, next = now + 350, true;
        if (now >= next) return next = now + 110, true;
        return false;
    }
} g_rep[4];

// The last drawn frame, for the touch screen.
Rect g_tab_rects[kTabs], g_tab_prev, g_tab_next, g_back, g_a_button;
std::vector<Rect> g_rows, g_values;

// ---- the settings ------------------------------------------------------------------------
void graphics_items(std::vector<Item>& out) {
    Item q{Kind::Setting, T("Detail level", "Nivel de detalle")};
    q.field_int = &Values::quality;
    q.restart = true;
    q.choices = {{prefs::kQualityHighest, T("Highest", "M\xC3\xA1ximo"),
                  T("Adds a speed-blur pass; needs the most CPU time and GL calls.",
                    "A\xC3\xB1""ade un desenfoque de velocidad; es el que m\xC3\xA1s tiempo de CPU y llamadas GL necesita.")},
                 {prefs::kQualityHigh, T("High", "Alto"),
                  T("Like Highest without the speed blur; about as much CPU time.",
                    "Como M\xC3\xA1ximo sin el desenfoque de velocidad; casi el mismo tiempo de CPU.")},
                 {prefs::kQualityMedium, T("Medium", "Medio"), ""},
                 {prefs::kQualityLow, T("Low", "Bajo"), ""}};
    q.help = T("The game's own detail level, the one it gives phones by their speed. Medium and Low draw about a "
               "quarter fewer objects per frame, which saves CPU time. Running now: ",
               "El nivel de detalle del propio juego, el que da a los m\xC3\xB3viles seg\xC3\xBAn su velocidad. Medio y Bajo dibujan "
               "cerca de una cuarta parte menos de objetos por fotograma, lo que ahorra tiempo de CPU. Ahora: ") +
             tier_text(perf::startup_tier()) + ".";
    out.push_back(q);

    Item fx{Kind::Setting, T("Phone effects", "Efectos de m\xC3\xB3vil")};
    fx.field_int = &Values::effects;
    fx.restart = true;
    fx.choices = {{prefs::kEffectsGame, T("Off", "No"), ""},
                  {prefs::kEffectsHigh, T("High-end phones", "M\xC3\xB3viles de gama alta"), ""},
                  {prefs::kEffectsHighest, T("Top phones", "M\xC3\xB3viles tope de gama"),
                   T("Adds detail level Highest's live car reflections and brake lights: about a quarter more CPU "
                     "time per frame, like High.",
                     "A\xC3\xB1""ade los reflejos en vivo de los coches y las luces de freno del nivel M\xC3\xA1ximo: cerca de una "
                     "cuarta parte m\xC3\xA1s de tiempo de CPU por fotograma, como Alto.")}};
    fx.help = T("Effects the game gives only fast phones: haze in the distance, wet shiny roads, reflections on cars, "
                "smoke, engine echo in tunnels. Added to detail level Medium without detail level High's extra "
                "objects, which are what cost CPU time.",
                "Efectos que el juego solo da a los m\xC3\xB3viles r\xC3\xA1pidos: bruma a lo lejos, carreteras mojadas y brillantes, "
                "reflejos en los coches, humo, eco del motor en los t\xC3\xBAneles. Se a\xC3\xB1""aden al nivel de detalle Medio sin "
                "los objetos de m\xC3\xA1s del nivel Alto, que son los que cuestan tiempo de CPU.");
    out.push_back(fx);

    Item res{Kind::Setting, T("3D resolution", "Resoluci\xC3\xB3n 3D")};
    res.field_int = &Values::scene_scale;
    int ow, oh;
    perf::output_size(ow, oh);  // the real screen (it changes when docking / undocking)
    for (int pct : {100, 90, 80, 75, 67, 50})
        res.choices.push_back({pct,
                               fmt("%d%%  (%dx%d)", pct, (int)std::lround(ow * pct / 100.0),
                                   (int)std::lround(oh * pct / 100.0)),
                               pct <= 67 ? T("Noticeably blurrier 3D scene.", "Escena 3D bastante m\xC3\xA1s borrosa.") : ""});
    res.help = T("Resolution of the race scene. Lower = less work for the GPU; menus and the HUD stay sharp. Works at "
                 "detail level Highest, the level that draws the scene off-screen for its speed blur.",
                 "Resoluci\xC3\xB3n de la escena de la carrera. M\xC3\xA1s baja = menos trabajo para la GPU; los men\xC3\xBAs y el HUD "
                 "siguen n\xC3\xADtidos. Funciona con el nivel de detalle M\xC3\xA1ximo, el que dibuja la escena fuera de pantalla "
                 "para su desenfoque de velocidad.");
    out.push_back(res);

    Item aa{Kind::Setting, T("Anti-aliasing", "Antialiasing")};
    aa.field_int = &Values::msaa;
    aa.choices = {{0, T("Off", "No"), ""},
                  {2, "2x MSAA",
                   T("Costs GPU time; watch the frame rate (a higher GPU clock helps).",
                     "Cuesta tiempo de GPU; vigila los fotogramas por segundo (una GPU m\xC3\xA1s r\xC3\xA1pida ayuda).")},
                  {4, "4x MSAA",
                   T("Costs more GPU time, most of all docked; watch the frame rate.",
                     "Cuesta m\xC3\xA1s tiempo de GPU, sobre todo en modo TV; vigila los fotogramas por segundo.")}};
    aa.help = T("Smoother edges on cars, roads and buildings. The game has this for phones but it was switched off on "
                "Android; the port does it itself. No effect at detail level Highest, which draws the race "
                "off-screen.",
                "Bordes m\xC3\xA1s suaves en coches, carreteras y edificios. El juego lo tiene para m\xC3\xB3viles, pero estaba "
                "desactivado en Android; el port lo hace por su cuenta. Sin efecto con el nivel de detalle M\xC3\xA1ximo, "
                "que dibuja la carrera fuera de pantalla.");
    out.push_back(aa);

    Item af{Kind::Setting, T("Anisotropic filtering", "Filtrado anisotr\xC3\xB3pico")};
    af.field_int = &Values::anisotropy;
    af.choices = {{1, T("Off", "No"), ""}, {2, "2x", ""}, {4, "4x", ""}, {8, "8x", ""},
                  {16, "16x", T("The most the GPU can do; a little more GPU time.",
                                "Lo m\xC3\xA1ximo que puede la GPU; un poco m\xC3\xA1s de tiempo de GPU.")}};
    af.help = T("Keeps textures sharp when seen at a slant: the road ahead, building walls, the track on the map. "
                "Cheap for the GPU.",
                "Mantiene n\xC3\xADtidas las texturas vistas en \xC3\xA1ngulo: la carretera de delante, las paredes de los "
                "edificios, el trazado en el mapa. Barato para la GPU.");
    out.push_back(af);
}

void performance_items(std::vector<Item>& out, bool docked) {
    Item fps{Kind::Setting, T("Frame rate limit", "L\xC3\xADmite de fotogramas")};
    fps.field_int = &Values::fps_limit;
    fps.choices = {{30, "30 FPS", ""},
                   {60, "60 FPS",
                    T("Only smoother when the game really reaches 60; otherwise motion gets uneven.",
                      "Solo es m\xC3\xA1s fluido si el juego llega de verdad a 60; si no, el movimiento va a tirones.")},
                   {0, T("Off", "No"),
                    T("Frames come as fast as they can, so motion is uneven.",
                      "Los fotogramas salen tan r\xC3\xA1pido como pueden, as\xC3\xAD que el movimiento va a tirones.")}};
    fps.help = T("The game is made for 30 FPS. Below 30 it does not skip ahead but slows down, so a steady 30 matters "
                 "most.",
                 "El juego est\xC3\xA1 hecho para 30 FPS. Por debajo de 30 no salta, sino que se ralentiza, as\xC3\xAD que lo que m\xC3\xA1s "
                 "importa es un 30 estable.");
    out.push_back(fps);

    Item vs{Kind::Setting, "VSync"};
    vs.field_bool = &Values::vsync;
    vs.choices = {{1, T("On", "S\xC3\xAD"), ""},
                  {0, T("Off", "No"),
                   T("The picture can tear (a visible line where two frames meet).",
                     "La imagen puede cortarse (una l\xC3\xADnea visible donde se juntan dos fotogramas).")}};
    vs.help = T("Shows each frame at the screen's refresh. Off can lower input delay a little, but tears.",
                "Muestra cada fotograma al refrescarse la pantalla. Sin ella el retraso de los controles puede bajar "
                "un poco, pero la imagen se corta.");
    out.push_back(vs);

    Item cpu{Kind::Setting, T("CPU clock", "Frecuencia de la CPU")};
    cpu.field_int = &Values::cpu_khz;
    cpu.switch_only = true;
    const std::string above = T("Above the console's normal clock: more heat and battery use.",
                                "Por encima de la frecuencia normal de la consola: m\xC3\xA1s calor y m\xC3\xA1s bater\xC3\xAD""a.");
    cpu.choices = {{prefs::kClockAuto, "Auto  (" + mhz_text((int)perf::governor_khz()) + T(" now)", " ahora)"), ""},
                   {prefs::kClockStock, T("Stock (1020 MHz)", "De serie (1020 MHz)"), ""},
                   {1224000, "1224 MHz",
                    T("A clock some Switch games use; slightly more battery use.",
                      "Una frecuencia que usan algunos juegos de Switch; algo m\xC3\xA1s de bater\xC3\xAD""a.")},
                   {1428000, "1428 MHz", above},
                   {1581000, "1581 MHz", above},
                   {1785000, "1785 MHz", above}};
    cpu.help = T("The translated game code runs on the CPU. Auto keeps the console's own 1020 MHz while that holds 30 "
                 "FPS and goes one step up only while the game needs more, then back down. A fixed clock stays as "
                 "chosen.",
                 "El c\xC3\xB3""digo traducido del juego corre en la CPU. Auto mantiene los 1020 MHz de la propia consola "
                 "mientras as\xC3\xAD se sostienen 30 FPS y sube un paso solo mientras el juego necesita m\xC3\xA1s; luego vuelve a "
                 "bajar. Una frecuencia fija se queda como la elijas.");
    out.push_back(cpu);

    Item gpu{Kind::Setting, T("GPU clock", "Frecuencia de la GPU")};
    gpu.field_int = &Values::gpu_khz;
    gpu.switch_only = true;
    const std::string hot = docked ? "" : T("Above Nintendo's handheld limit: more heat and battery drain.",
                                            "Por encima del l\xC3\xADmite port\xC3\xA1til de Nintendo: m\xC3\xA1s calor y m\xC3\xA1s gasto de "
                                            "bater\xC3\xAD""a.");
    const std::string above_hh = docked ? "" : T("Above the normal handheld clock: more battery use.",
                                                 "Por encima de la frecuencia port\xC3\xA1til normal: m\xC3\xA1s bater\xC3\xAD""a.");
    const std::string low = docked ? T("Below the normal docked clock: slower graphics.",
                                       "Por debajo de la frecuencia normal en modo TV: gr\xC3\xA1""ficos m\xC3\xA1s lentos.")
                                   : "";
    gpu.choices = {{prefs::kClockAuto,
                    docked ? T("Auto  (stock when docked)", "Auto  (de serie en modo TV)")
                           : T("Auto  (460.8 MHz handheld)", "Auto  (460.8 MHz port\xC3\xA1til)"),
                    ""},
                   {prefs::kClockStock,
                    docked ? T("Stock (768 MHz)", "De serie (768 MHz)") : T("Stock (307.2 MHz)", "De serie (307.2 MHz)"),
                    ""},
                   {307200, "307.2 MHz", low},
                   {384000, "384 MHz", docked ? low : above_hh},
                   {460800, "460.8 MHz", docked ? low : above_hh},
                   {614400, "614.4 MHz", docked ? low : hot},
                   {768000, "768 MHz", hot}};
    gpu.help = T("The game is light on the GPU. Auto uses 460.8 MHz in handheld mode (the highest handheld clock "
                 "Nintendo uses) and the normal clock when docked. Anti-aliasing needs more of it.",
                 "El juego exige poco a la GPU. Auto usa 460.8 MHz en modo port\xC3\xA1til (la frecuencia port\xC3\xA1til m\xC3\xA1s alta "
                 "que usa Nintendo) y la normal en modo TV. El antialiasing necesita m\xC3\xA1s.");
    out.push_back(gpu);

    Item mem{Kind::Setting, T("Memory clock", "Frecuencia de la memoria")};
    mem.field_int = &Values::mem_khz;
    mem.switch_only = true;
    mem.choices = {{prefs::kClockStock,
                    docked ? T("Stock (1600 MHz)", "De serie (1600 MHz)") : T("Stock (1331.2 MHz)", "De serie (1331.2 MHz)"),
                    ""},
                   {1331200, "1331.2 MHz",
                    T("Slower memory: a lower frame rate in busy scenes.",
                      "Memoria m\xC3\xA1s lenta: menos fotogramas por segundo en escenas cargadas.")},
                   {1600000, "1600 MHz", docked ? "" : above_hh}};
    mem.help = T("1600 MHz is the docked memory clock; Nintendo also uses it in handheld mode.",
                 "1600 MHz es la frecuencia de la memoria en modo TV; Nintendo tambi\xC3\xA9n la usa en modo port\xC3\xA1til.");
    out.push_back(mem);

    Item lb{Kind::Setting, T("CPU boost while loading", "CPU al m\xC3\xA1ximo al cargar")};
    lb.field_bool = &Values::loading_boost;
    lb.switch_only = true;
    lb.choices = {{1, T("On", "S\xC3\xAD"), ""},
                  {0, T("Off", "No"),
                   T("Loading screens and cars in the garage take longer.",
                     "Las pantallas de carga y los coches del garaje tardan m\xC3\xA1s.")}};
    lb.help = T("While the game loads (loading screens, a car in the garage) the CPU runs at 1785 MHz, as official "
                "Switch games do, then goes back to the clock above. Most of a load is CPU work.",
                "Mientras el juego carga (pantallas de carga, un coche en el garaje), la CPU va a 1785 MHz, como en "
                "los juegos oficiales de Switch, y luego vuelve a la frecuencia de arriba. Casi toda una carga es "
                "trabajo de la CPU.");
    out.push_back(lb);

    Item ov{Kind::Setting, T("Frame-rate counter", "Contador de fotogramas")};
    ov.field_int = &Values::overlay;
    ov.choices = {{prefs::kOverlayOff, T("Off", "No"), ""},
                  {prefs::kOverlayFps, "FPS", ""},
                  {prefs::kOverlayFull, T("Full", "Completo"), ""}};
    ov.help = T("Shows the frame rate in the top-left corner. Full adds frame times, clocks and resolution.",
                "Muestra los fotogramas por segundo en la esquina superior izquierda. Completo a\xC3\xB1""ade los tiempos por "
                "fotograma, las frecuencias y la resoluci\xC3\xB3n.");
    out.push_back(ov);
}

void controls_items(std::vector<Item>& out) {
    Item gy{Kind::Setting, T("Tilt steering", "Girar inclinando")};
    gy.field_bool = &Values::gyro_steering;
    gy.choices = {{0, T("Off", "No"), ""}, {1, T("On", "S\xC3\xAD"), ""}};
    gy.help = T("Steer by tilting the console (or the controller) like a steering wheel; the left stick still steers "
                "and wins while it is pushed. Also in the game: Options > Controls > TILT TO STEER.",
                "Gira inclinando la consola (o el mando) como un volante; el stick izquierdo sigue girando y manda "
                "mientras lo mueves. Tambi\xC3\xA9n en el juego: Opciones > Controles > INCLINA PARA GIRAR.");
    out.push_back(gy);

    Item ga{Kind::Setting, T("Tilt for full lock", "Inclinaci\xC3\xB3n para girar a tope")};
    ga.field_float = &Values::gyro_max_angle;
    for (int deg : {15, 20, 25, 30, 40, 50, 60})
        ga.choices.push_back({deg, fmt("%d %s", deg, lang::spanish() ? "grados" : "degrees"),
                              deg <= 15 ? T("Very sensitive: small hand movements steer.",
                                            "Muy sensible: peque\xC3\xB1os movimientos de las manos ya giran.")
                                        : ""});
    ga.help = T("How far to tilt for full steering lock. Smaller = more sensitive.",
                "Cu\xC3\xA1nto inclinar para girar a tope. Menos = m\xC3\xA1s sensible.");
    out.push_back(ga);

    Item gi{Kind::Setting, T("Invert tilt", "Invertir inclinaci\xC3\xB3n")};
    gi.field_bool = &Values::gyro_invert;
    gi.choices = {{0, T("Off", "No"), ""}, {1, T("On", "S\xC3\xAD"), ""}};
    gi.help = T("Turn on if the car steers the wrong way when you tilt.",
                "Act\xC3\xADvalo si el coche gira hacia el otro lado al inclinar.");
    out.push_back(gi);

    Item vib{Kind::Setting, T("Vibration", "Vibraci\xC3\xB3n")};
    vib.field_int = &Values::vibration;
    vib.choices = {{prefs::kVibrationOff, T("Off", "No"), ""},
                   {prefs::kVibrationLow, T("Low", "Baja"), ""},
                   {prefs::kVibrationNormal, "Normal", ""},
                   {prefs::kVibrationStrong, T("Strong", "Fuerte"), ""}};
    vib.help = T("The controller rumbles in races: crashes, takedowns, nitro. The Android game has no vibration; the "
                 "port takes it from the game's own camera shakes.",
                 "El mando vibra en las carreras: choques, takedowns, nitro. El juego de Android no tiene vibraci\xC3\xB3n; el "
                 "port la saca de las sacudidas de c\xC3\xA1mara del propio juego.");
    out.push_back(vib);

    Item snd{Kind::Setting, T("Sound volume", "Volumen del sonido")};
    snd.field_int = &Values::sound_volume;
    for (int pct : {100, 90, 80, 70, 60, 50})
        snd.choices.push_back({pct, std::to_string(pct) + "%",
                               pct > 70 ? T("Loud moments are cut off and crackle (more the higher).",
                                            "Los momentos fuertes se recortan y crujen (m\xC3\xA1s cuanto m\xC3\xA1s alto).")
                                        : ""});
    snd.help = T("Volume of the game's sound mix. The game mixes so loud that loud moments (engines, crashes, music) "
                 "are cut off and crackle; a lower value leaves room for them. Turn the console's volume up instead.",
                 "Volumen de la mezcla de sonido del juego. El juego mezcla tan alto que los momentos fuertes "
                 "(motores, choques, m\xC3\xBAsica) se recortan y crujen; un valor m\xC3\xA1s bajo les deja sitio. Mejor sube el "
                 "volumen de la consola.");
    out.push_back(snd);

    Item mus{Kind::Setting, T("Your songs", "Tus canciones")};
    mus.field_int = &Values::custom_music;
    mus.restart = true;
    mus.choices = {{custom_music::kMix, T("With the game's", "Con las del juego"), ""},
                   {custom_music::kOnly, T("Only yours", "Solo las tuyas"), ""},
                   {custom_music::kOff, T("Off", "No"), ""}};
    mus.help = fmt(lang::spanish() ? "Los MP3 y FLAC de la carpeta music, junto al .nro, suenan en las carreras y en la "
                                     "lista de canciones del men\xC3\xBA de pausa (%d ahora)."
                                   : "MP3 and FLAC files in the music folder beside the .nro play in the races, in the "
                                     "pause menu's song list (%d now).",
                   custom_music::added());
    out.push_back(mus);

    Item ach{Kind::Setting, T("Achievement notices", "Avisos de logros")};
    ach.field_bool = &Values::achievement_notices;
    ach.choices = {{0, T("Off", "No"), ""}, {1, T("On", "S\xC3\xAD"), ""}};
    ach.help = fmt(lang::spanish() ? "Un aviso arriba en la pantalla cuando se desbloquea uno (%zu de %zu hasta "
                                     "ahora). La lista: Opciones > LOGROS."
                                   : "A notice at the top of the screen when one unlocks (%zu of %zu so far). The "
                                     "list: Options > ACHIEVEMENTS.",
                   achievements::unlocked(), achievements::count());
    out.push_back(ach);
}

void update_items(std::vector<Item>& out) {
    const update::View v = update::view();
    auto info = [&](const std::string& label, const std::string& value) {
        Item it{Kind::Info, label};
        it.value = value;
        it.help = v.status;
        out.push_back(it);
    };
    info(T("This version", "Esta versi\xC3\xB3n"), NFSMW_VERSION);
    info(T("On GitHub", "En GitHub"),
         v.newest.empty()                    ? T("not checked yet", "sin comprobar todav\xC3\xAD""a")
         : v.state == update::State::UpToDate ? v.newest + T("  (the newest)", "  (la m\xC3\xA1s reciente)")
                                              : v.newest + (v.newest_title.empty() ? "" : "  " + v.newest_title));
    if (!v.action.empty()) {
        Item a{Kind::Action, v.action};
        a.percent = v.percent;
        a.help = v.status;
        out.push_back(a);
    }
    if (!v.notes.empty() && (v.state == update::State::Available || v.state == update::State::Downloading ||
                             v.state == update::State::Installed || v.state == update::State::UpToDate)) {
        info(T("What's new", "Novedades"), "");
        for (size_t i = 0; i < v.notes.size() && i < 6; i++) {
            Item n{Kind::Info, ""};
            n.value = v.notes[i];
            n.note = true;
            n.help = v.status;
            out.push_back(n);
        }
    }
}

void build() {
    g_items.clear();
    switch (g_tab) {
    case kGraphics: graphics_items(g_items); break;
    case kPerformance: performance_items(g_items, platform::is_docked()); break;
    case kControls: controls_items(g_items); break;
    default: update_items(g_items); break;
    }
    if (g_tab != kUpdates) {
        Item rs{Kind::Restore, T("Restore recommended settings", "Restaurar los ajustes recomendados")};
        rs.help = T("Every setting on the GRAPHICS and PERFORMANCE pages, and the sound volume, back to the "
                    "recommended values. Tilt steering, vibration, your songs and the notices stay as they are.",
                    "Todos los ajustes de GR\xC3\x81""FICOS y RENDIMIENTO, y el volumen del sonido, vuelven a los valores "
                    "recomendados. La inclinaci\xC3\xB3n, la vibraci\xC3\xB3n, tus canciones y los avisos se quedan como est\xC3\xA1n.");
        g_items.push_back(rs);
    }
}

bool selectable(const Item& it) { return it.kind != Kind::Info; }

void fix_selection(int dir) {
    const int n = (int)g_items.size();
    if (n == 0) return void(g_sel = 0);
    g_sel = std::clamp(g_sel, 0, n - 1);
    for (int k = 0; k < n && !selectable(g_items[g_sel]); k++) g_sel = (g_sel + (dir < 0 ? n - 1 : 1)) % n;
}

void move(int d) {
    const int n = (int)g_items.size();
    for (int k = 0; k < n; k++) {
        g_sel = (g_sel + d + n) % n;
        if (selectable(g_items[g_sel])) break;
    }
}

void go_tab(int t) {
    t = (t % kTabs + kTabs) % kTabs;
    if (t == g_tab) return;
    g_tab = t;
    g_sel = 0;
    build();
    fix_selection(+1);
}

void flash(const std::string& s) {
    g_flash = s;
    g_flash_until = g_now + 2500;
}

void restore() {
    Values& v = prefs::get();
    const Values d = prefs::defaults();
    // Graphics, performance and the sound volume; tilt steering, vibration,
    // your songs and the notices stay as they are, and so do the debug menu's
    // technical settings (graphics API, GL thread, direct memory).
    v.quality = d.quality;
    v.effects = d.effects;
    v.scene_scale = d.scene_scale;
    v.msaa = d.msaa;
    v.anisotropy = d.anisotropy;
    v.fps_limit = d.fps_limit;
    v.vsync = d.vsync;
    v.cpu_khz = d.cpu_khz;
    v.gpu_khz = d.gpu_khz;
    v.mem_khz = d.mem_khz;
    v.loading_boost = d.loading_boost;
    v.overlay = d.overlay;
    v.sound_volume = d.sound_volume;
    prefs::save();
    perf::apply();
    LOGI("%s: recommended settings restored", kMenu);
    flash(T("Recommended settings restored.", "Ajustes recomendados restaurados."));
}

void activate(Item& it) {
    switch (it.kind) {
    case Kind::Setting: setting::step(it, +1, true, kMenu); break;
    case Kind::Restore: restore(); break;
    case Kind::Action:
        update::act();
        build();
        break;
    default: break;
    }
}

bool restart_pending() {
    const Values &v = prefs::get(), &s = prefs::at_startup();
    return v.quality != s.quality || v.effects != s.effects || v.custom_music != s.custom_music;
}

}  // namespace

void opened() {
    g_tab = kGraphics;
    g_sel = 0;
    g_flash.clear();
    g_flash_until = 0;
    for (auto& r : g_rep) r = Repeat{};
    build();
    fix_selection(+1);
}

bool update(const InputState& s, const InputState& prev, s64 now) {
    g_now = now;
    auto pressed = [&](unsigned b) { return (s.buttons & b) && !(prev.buttons & b); };
    if (pressed(platform::BTN_B) || pressed(platform::BTN_PLUS)) return false;
    // Built again each frame: "Auto (1020 MHz now)", the update's progress.
    build();
    fix_selection(+1);
    if (pressed(platform::BTN_L)) go_tab(g_tab - 1);
    if (pressed(platform::BTN_R)) go_tab(g_tab + 1);
    if (g_items.empty()) return true;
    const float t = 0.6f;
    const bool dir[4] = {(s.buttons & platform::BTN_UP) || s.ly < -t, (s.buttons & platform::BTN_DOWN) || s.ly > t,
                         (s.buttons & platform::BTN_LEFT) || s.lx < -t, (s.buttons & platform::BTN_RIGHT) || s.lx > t};
    if (g_rep[0].fire(dir[0], now)) move(-1);
    if (g_rep[1].fire(dir[1], now)) move(+1);
    Item& cur = g_items[std::clamp(g_sel, 0, (int)g_items.size() - 1)];
    if (selectable(cur)) {
        if (g_rep[2].fire(dir[2], now)) setting::step(cur, -1, false, kMenu);
        if (g_rep[3].fire(dir[3], now)) setting::step(cur, +1, false, kMenu);
        if (pressed(platform::BTN_A)) activate(cur);
    }
    return true;
}

bool tap(float x, float y) {
    if (g_back.in(x, y)) return false;
    if (g_tab_prev.in(x, y)) return go_tab(g_tab - 1), true;
    if (g_tab_next.in(x, y)) return go_tab(g_tab + 1), true;
    for (int t = 0; t < kTabs; t++)
        if (g_tab_rects[t].in(x, y)) return go_tab(t), true;
    const int n = std::min<int>((int)g_rows.size(), (int)g_items.size());
    for (int i = 0; i < n; i++) {
        if (!g_rows[i].in(x, y) || !selectable(g_items[i])) continue;
        g_sel = i;
        Item& it = g_items[i];
        if (it.kind != Kind::Setting) activate(it);
        else if (g_values[i].in(x, y)) setting::step(it, x < (g_values[i].x0 + g_values[i].x1) / 2 ? -1 : +1, false, kMenu);
        return true;
    }
    if (g_a_button.in(x, y) && g_sel < (int)g_items.size()) activate(g_items[g_sel]);
    return true;
}

void draw(float u, float x0, float y0, float x1, float y1) {
    if (g_items.empty()) build();
    const bool clocks = platform::clocks_supported();
    const Color row_top{0.15f, 0.16f, 0.18f, 0.96f}, row_bottom{0.09f, 0.10f, 0.11f, 0.96f},
        row_top_on{0.21f, 0.22f, 0.24f, 0.98f}, row_bottom_on{0.13f, 0.13f, 0.15f, 0.98f},
        light{0.85f, 0.86f, 0.88f, 1};

    // Title, as the game's screens have it: red capitals.
    text(x0 + 40 * u, y0 + 62 * u, 44 * u, T("GAME SETTINGS", "AJUSTES DEL JUEGO"), kRed);
    text(x1 - 40 * u, y0 + 58 * u, 16 * u,
         T("Saved as you change them  -  port ", "Se guardan al cambiarlos  -  port ") + std::string(NFSMW_VERSION),
         kGrey, Align::Right);

    // The categories: L and R at the ends, as the game's own bar has them.
    {
        const float ty0 = y0 + 82 * u, ty1 = y0 + 118 * u, cy = (ty0 + ty1) / 2;
        const float tx0 = x0 + 84 * u, tx1 = x1 - 84 * u, gap = 8 * u, tw = (tx1 - tx0 - gap * (float)(kTabs - 1)) / (float)kTabs;
        badge(x0 + 56 * u, cy, u, "L");
        badge(x1 - 56 * u, cy, u, "R");
        g_tab_prev = {x0 + 36 * u, ty0, tx0, ty1};
        g_tab_next = {tx1, ty0, x1 - 36 * u, ty1};
        for (int t = 0; t < kTabs; t++) {
            const float a = tx0 + t * (tw + gap), b = a + tw;
            const bool on = t == g_tab;
            plate(a, ty0, b, ty1, 10 * u, on ? kRed : Color{1, 1, 1, 0.08f},
                  on ? Color{0.6f, 0.04f, 0.06f, 1} : Color{1, 1, 1, 0.04f});
            text((a + b) / 2, cy + 6 * u, 16 * u, tab_name(t), on ? kWhite : kGrey, Align::Center);
            g_tab_rects[t] = {a, ty0, b, ty1};
        }
    }
    rect(x0 + 40 * u, y0 + 130 * u, x1 - 40 * u, y0 + 131 * u + std::max(0.f, u - 1), {1, 1, 1, 0.12f});

    // The rows.
    const int n = (int)g_items.size();
    const float rx0 = x0 + 40 * u, rx1 = x1 - 40 * u;
    float y = y0 + 142 * u;
    g_rows.assign(n, Rect{});
    g_values.assign(n, Rect{});
    Rect sel_rect;
    bool have_sel = false;
    for (int i = 0; i < n; i++) {
        const Item& it = g_items[i];
        const bool on = i == g_sel && selectable(it);
        if (it.kind == Kind::Info) {
            const float h = it.note ? 25 * u : 34 * u;
            if (it.note) {
                text(rx0 + 40 * u, y + 18 * u, 16 * u, it.value, light);
            } else {
                text(rx0 + 20 * u, y + 24 * u, 18 * u, it.label, kGrey);
                text(rx0 + 250 * u, y + 24 * u, 18 * u, it.value, kWhite);
            }
            g_rows[i] = {rx0, y, rx1, y + h};
            y += h;
            continue;
        }
        if (it.kind == Kind::Restore) y += 8 * u;  // a little apart from the settings
        const float ry0 = y, ry1 = y + 40 * u, base = ry0 + 27 * u;
        plate(rx0, ry0, rx1, ry1, 8 * u, on ? row_top_on : row_top, on ? row_bottom_on : row_bottom);
        g_rows[i] = {rx0, ry0, rx1, ry1};
        if (on) sel_rect = g_rows[i], have_sel = true;
        if (it.kind == Kind::Setting) {
            rect(rx0 + 8 * u, ry0, rx0 + 12 * u, ry1, on ? kRed : Color{1, 1, 1, 0.10f});
            text(rx0 + 26 * u, base, 20 * u, it.label, on ? kWhite : light);
            const float tag_x = rx0 + 26 * u + text_width(it.label, 20 * u) + 12 * u;
            if (it.restart) text(tag_x, base - 1 * u, 13 * u, T("NEXT START", "AL REINICIAR"), kGrey);
            else if (it.switch_only && !clocks) text(tag_x, base - 1 * u, 13 * u, T("SWITCH ONLY", "SOLO EN SWITCH"), kGrey);
            // The value, as the game's own selectors (its LANGUAGE row): a
            // white plate when selected, arrows at its ends.
            const float vx0 = rx1 - 470 * u, vx1 = rx1 - 14 * u, vy0 = ry0 + 5 * u, vy1 = ry1 - 5 * u;
            g_values[i] = {vx0, ry0, vx1, ry1};
            plate(vx0, vy0, vx1, vy1, 7 * u, on ? Color{0.97f, 0.97f, 0.98f, 1} : Color{0.26f, 0.27f, 0.29f, 1},
                  on ? Color{0.80f, 0.81f, 0.83f, 1} : Color{0.19f, 0.20f, 0.22f, 1});
            const int idx = setting::current_index(it);
            const std::string v = setting::value_text(it, T("degrees", "grados"));
            const bool dim = it.switch_only && !clocks;
            text((vx0 + vx1) / 2, base, 19 * u, v, on ? kInk : (dim ? kGrey : kWhite), Align::Center);
            if (on) {
                const bool l = idx != 0, r = idx != (int)it.choices.size() - 1;
                text(vx0 + 26 * u, base + 1 * u, 22 * u, "<", l ? kRed : Color{0.6f, 0.6f, 0.62f, 1}, Align::Center);
                text(vx1 - 26 * u, base + 1 * u, 22 * u, ">", r ? kRed : Color{0.6f, 0.6f, 0.62f, 1}, Align::Center);
            }
        } else {  // Restore, Action
            text(rx0 + 26 * u, base, 20 * u, it.label, on ? kWhite : kBright);
            if (it.percent >= 0) {  // the download's progress
                const float bx0 = rx1 - 470 * u, bx1 = rx1 - 14 * u, by0 = ry0 + 13 * u, by1 = ry1 - 13 * u;
                rect(bx0, by0, bx1, by1, {1, 1, 1, 0.12f});
                rect(bx0, by0, bx0 + (bx1 - bx0) * std::clamp(it.percent, 0, 100) / 100.f, by1, kRed);
            }
        }
        y = ry1 + 6 * u;
    }
    if (have_sel) {
        SelectionLook look;
        look.pulse = 0.5f + 0.5f * std::sin(g_now / 400.0f);
        selection(sel_rect.x0, sel_rect.y0, sel_rect.x1, sel_rect.y1, u, look);
    }

    // Help for the selected row, then what the chosen value does.
    const float help_px = 16 * u, help_w = rx1 - rx0 - 20 * u;
    std::vector<std::pair<std::string, Color>> help;
    if (n > 0) {
        const Item& cur = g_items[std::clamp(g_sel, 0, n - 1)];
        std::string h = cur.help;
        if (cur.kind == Kind::Setting) {
            const int r = setting::recommended_index(cur);
            if (r >= 0) h += T("  Recommended: ", "  Recomendado: ") + cur.choices[r].text + ".";
        }
        for (auto& l : setting::wrap(h, help_px, help_w)) help.push_back({l, light});
        if (cur.kind == Kind::Setting) {
            const int idx = setting::current_index(cur);
            if (idx >= 0 && !cur.choices[idx].note.empty())
                for (auto& l : setting::wrap(cur.choices[idx].note, help_px, help_w)) help.push_back({l, kOrange});
            if (cur.switch_only && !clocks)
                help.push_back({T("Only has an effect on the Switch.", "Solo tiene efecto en la Switch."), kGrey});
            if (cur.field_int == &Values::scene_scale && perf::startup_tier() != prefs::kQualityHighest)
                help.push_back({T("No effect at the detail level the game is running now.",
                                  "Sin efecto con el nivel de detalle con el que corre ahora el juego."),
                                kGrey});
            if (cur.field_int == &Values::effects && perf::startup_tier() != prefs::kQualityMedium &&
                !(perf::startup_tier() == prefs::kQualityHigh && prefs::get().effects == prefs::kEffectsHighest))
                help.push_back({T("Has an effect at detail level Medium (Top phones: also at High).",
                                  "Tiene efecto con el nivel de detalle Medio (M\xC3\xB3viles tope de gama: tambi\xC3\xA9n con Alto)."),
                                kGrey});
            if (cur.field_int == &Values::msaa && prefs::get().msaa > 1 && hle::gl_msaa_samples() == 0)
                help.push_back({T("Not available with this GPU driver.", "No disponible con este controlador de GPU."),
                                kOrange});
        }
    }
    if (g_now < g_flash_until) help.push_back({g_flash, kWhite});
    else if (restart_pending())
        help.push_back({T("Settings marked NEXT START apply when the game starts again (close it from HOME).",
                          "Los ajustes marcados AL REINICIAR se aplican al volver a iniciar el juego (ci\xC3\xA9rralo desde "
                          "HOME)."),
                        kOrange});
    const float hy = std::max(y + 26 * u, y1 - 150 * u);
    for (size_t i = 0; i < help.size() && i < 4; i++) text(rx0 + 4 * u, hy + i * 21 * u, help_px, help[i].first, help[i].second);

    // Along the bottom: what the buttons do (also for the touch screen).
    const float by = y1 - 22 * u;
    float hx = rx0;
    const Item* cur = n > 0 ? &g_items[std::clamp(g_sel, 0, n - 1)] : nullptr;
    const bool can_a = cur && selectable(*cur);
    hx = hint(hx, by, u, "A",
              cur && cur->kind == Kind::Setting ? T("CHANGE", "CAMBIAR") : T("SELECT", "ELEGIR"), can_a, &g_a_button);
    hx = hint(hx, by, u, "B", T("BACK", "VOLVER"), true, &g_back);
    hint(hx, by, u, "L", T("L / R: CATEGORY", "L / R: CATEGOR\xC3\x8D""A"), true, nullptr);
    if (g_tab == kGraphics || g_tab == kPerformance) {
        const auto& st = perf::stats();
        text(rx1, by, 15 * u, fmt(lang::spanish() ? "Ahora: %.1f FPS" : "Now: %.1f FPS", st.fps), kGrey, Align::Right);
    }
}

}  // namespace game::settings_page
