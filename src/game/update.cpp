#include "game/update.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

#include "core/common.h"
#include "game/lang.h"
#include "game/paths.h"
#include "game/update_core.h"
#include "platform/thread.h"

#if defined(__SWITCH__)
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <switch.h>
#include <unistd.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#ifndef NFSMW_VERSION
#define NFSMW_VERSION "0.0.0"
#endif

namespace game::update {

namespace {

constexpr const char* kReleases =
    "https://api.github.com/repos/SantiBros/NFSMostWanted2012-Android-Switch/releases?per_page=30";
constexpr const char* kUserAgent = "User-Agent: NFSMostWanted2012-Switch/" NFSMW_VERSION " (Nintendo Switch homebrew)";

std::mutex g_lock;
View g_view;
Release g_found;
std::string g_nro;  // the running .nro, replaced by an install
std::atomic<bool> g_busy{false}, g_done{false}, g_restart{false};
platform::ThreadHandle* g_worker = nullptr;

void Set(State s, const std::string& action, const std::string& status, int percent = -1) {
    std::lock_guard<std::mutex> lock(g_lock);
    g_view.state = s;
    g_view.action = action;
    g_view.status = status;
    g_view.percent = percent;
}

// English, or Spanish when the game is in Spanish (GAME SETTINGS > UPDATES).
std::string T(const char* en, const char* es) { return lang::spanish() ? es : en; }

std::string Mb(uint64_t bytes) {
    char b[32];
    std::snprintf(b, sizeof b, "%.1f MB", bytes / 1048576.0);
    return b;
}

#if defined(__SWITCH__)
// A TLS connection through the Switch's own ssl service: its trusted
// certificates and its check of the host name.
class Tls : public Stream {
public:
    ~Tls() override {
        if (conn_ok_) {
            if (ssl_fd_ >= 0) close(ssl_fd_);
            sslConnectionClose(&conn_);
        }
        if (ctx_ok_) sslContextClose(&ctx_);
        if (fd_ >= 0) close(fd_);
    }
    bool Open(const std::string& host, std::string& error) {
        addrinfo hints{}, *res = nullptr;
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        if (getaddrinfo(host.c_str(), "443", &hints, &res) || !res) {
            error = T("could not find ", "no se encontr\xC3\xB3 ") + host + T(" (is the Switch online?)", " (\xC2\xBF""est\xC3\xA1 la Switch conectada?)");
            return false;
        }
        fd_ = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
        const bool connected = fd_ >= 0 && connect(fd_, res->ai_addr, res->ai_addrlen) == 0;
        freeaddrinfo(res);
        if (!connected) {
            error = T("could not connect to ", "no se pudo conectar con ") + host;
            return false;
        }
        Result rc = sslCreateContext(&ctx_, SslVersion_Auto);
        ctx_ok_ = R_SUCCEEDED(rc);
        if (ctx_ok_) {
            rc = sslContextCreateConnection(&ctx_, &conn_);
            conn_ok_ = R_SUCCEEDED(rc);
        }
        if (!conn_ok_) {
            error = T("the Switch's TLS could not start (", "el TLS de la Switch no pudo arrancar (") + std::to_string(R_DESCRIPTION(rc)) + ")";
            return false;
        }
        ssl_fd_ = socketSslConnectionSetSocketDescriptor(&conn_, fd_);
        if (ssl_fd_ < 0 && errno != ENOENT) {
            error = T("the Switch's TLS could not take the connection", "el TLS de la Switch no pudo tomar la conexi\xC3\xB3n");
            return false;
        }
        rc = sslConnectionSetHostName(&conn_, host.c_str(), uint32_t(host.size()));
        if (R_SUCCEEDED(rc)) rc = sslConnectionDoHandshake(&conn_, nullptr, nullptr, nullptr, 0);
        if (R_FAILED(rc)) {
            error = T("no secure connection to ", "no hay conexi\xC3\xB3n segura con ") + host + " (" + std::to_string(R_MODULE(rc)) + "-" +
                    std::to_string(R_DESCRIPTION(rc)) + "): is the console's date right?";
            return false;
        }
        return true;
    }
    long Read(void* p, size_t n) override {
        u32 got = 0;
        const Result rc = sslConnectionRead(&conn_, p, uint32_t(std::min<size_t>(n, 0x10000)), &got);
        if (R_FAILED(rc)) return got ? long(got) : -1;
        return long(got);
    }
    bool Write(const void* p, size_t n) override {
        const uint8_t* b = static_cast<const uint8_t*>(p);
        while (n) {
            u32 put = 0;
            if (R_FAILED(sslConnectionWrite(&conn_, b, uint32_t(n), &put)) || !put) return false;
            b += put;
            n -= put;
        }
        return true;
    }

private:
    int fd_ = -1, ssl_fd_ = -1;
    SslContext ctx_{};
    SslConnection conn_{};
    bool ctx_ok_ = false, conn_ok_ = false;
};

std::unique_ptr<Stream> Connect(const std::string& host, std::string& error) {
    auto t = std::make_unique<Tls>();
    if (!t->Open(host, error)) return nullptr;
    return t;
}

// The network, the sockets and TLS, for one check or download (the port opens
// them for that alone).
struct Net {
    bool ok = false, nifm = false, sockets = false, ssl = false;
    std::string error;
    Net() {
        nifm = R_SUCCEEDED(nifmInitialize(NifmServiceType_User));
        NifmInternetConnectionType type;
        u32 strength = 0;
        NifmInternetConnectionStatus status = NifmInternetConnectionStatus(0);
        if (!nifm || R_FAILED(nifmGetInternetConnectionStatus(&type, &strength, &status)) ||
            status != NifmInternetConnectionStatus_Connected) {
            error = T("The Switch is not connected to the internet.", "La Switch no est\xC3\xA1 conectada a internet.");
            return;
        }
        sockets = R_SUCCEEDED(socketInitializeDefault());
        ssl = sockets && R_SUCCEEDED(sslInitialize(3));
        if (!ssl) {
            error = T("The Switch's network could not start here.", "La red de la Switch no pudo arrancar aqu\xC3\xAD.");
            return;
        }
        ok = true;
    }
    ~Net() {
        if (ssl) sslExit();
        if (sockets) socketExit();
        if (nifm) nifmExit();
    }
};
bool Available() { return true; }
#else
// A computer: plain HTTP to the local test server NFSMW_UPDATE_SERVER (a port
// on 127.0.0.1), whatever host is asked for.
struct Plain : Stream {
    int fd = -1;
    ~Plain() override {
        if (fd >= 0) close(fd);
    }
    long Read(void* p, size_t n) override { return long(::read(fd, p, n)); }
    bool Write(const void* p, size_t n) override { return ::write(fd, p, n) == long(n); }
};
std::unique_ptr<Stream> Connect(const std::string& host, std::string& error) {
    const char* port = std::getenv("NFSMW_UPDATE_SERVER");
    auto s = std::make_unique<Plain>();
    s->fd = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(uint16_t(port ? std::atoi(port) : 0));
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (s->fd < 0 || connect(s->fd, reinterpret_cast<sockaddr*>(&a), sizeof a)) {
        error = "could not connect to the test server for " + host;
        return nullptr;
    }
    return s;
}
struct Net {
    bool ok = true;
    std::string error;
};
bool Available() { return std::getenv("NFSMW_UPDATE_SERVER") != nullptr; }
#endif

std::string ReleasesUrl() {
#if !defined(__SWITCH__)
    if (const char* u = std::getenv("NFSMW_UPDATE_RELEASES")) return u;  // tests
#endif
    return kReleases;
}

void Check() {
    Set(State::Checking, T("Checking...", "Comprobando..."),
        T("Asking GitHub for the newest release of the port.", "Preguntando a GitHub por la versi\xC3\xB3n m\xC3\xA1s reciente del port."));
    Net net;
    if (!net.ok) {
        Set(State::Failed, T("Check again", "Comprobar otra vez"), net.error);
        return;
    }
    std::string json, error;
    const bool got = Get(Connect, ReleasesUrl(), {kUserAgent, "Accept: application/vnd.github+json"},
                         [&](const uint8_t* p, size_t n) {
                             json.append(reinterpret_cast<const char*>(p), n);
                             return json.size() < (4u << 20);
                         },
                         nullptr, error);
    Release r;
    if (!got || !NewestRelease(json, r, error)) {
        LOGW("update: the check failed: %s", error.c_str());
        Set(State::Failed, T("Check again", "Comprobar otra vez"), T("GitHub could not be asked: ", "No se pudo consultar GitHub: ") + error + ".");
        return;
    }
    LOGI("update: the newest release is %s (%s, %llu bytes, SHA-256 %s), this is %s", r.version.c_str(), r.tag.c_str(),
         (unsigned long long)r.size, r.sha256.empty() ? "not given" : r.sha256.c_str(), NFSMW_VERSION);
    {
        std::lock_guard<std::mutex> lock(g_lock);
        g_found = r;
        g_view.newest = r.version;
        g_view.newest_title = r.name;
        g_view.notes = PlainLines(WhatsNew(r.notes), 78, 7);
    }
    if (CompareVersions(r.version, NFSMW_VERSION) <= 0) {
        Set(State::UpToDate, T("Check again", "Comprobar otra vez"),
            T("This is the newest version (", "Esta es la versi\xC3\xB3n m\xC3\xA1s reciente (") + std::string(NFSMW_VERSION) + ").");
        return;
    }
    Set(State::Available, T("Download and install ", "Descargar e instalar ") + r.version,
        T("Version ", "Ya est\xC3\xA1 la versi\xC3\xB3n ") + r.version + T(" is out (", " (") + Mb(r.size) +
            T("). A downloads it from its GitHub release and installs it; your progress, saves and settings stay as "
              "they are.",
              "). A la descarga de su versi\xC3\xB3n en GitHub y la instala; tu progreso, tus partidas y tus ajustes se "
              "quedan como est\xC3\xA1n."));
}

void Install() {
    Release r;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        r = g_found;
    }
    const std::string what = T("Downloading ", "Descargando ") + r.version + " (" + Mb(r.size) + T(") from GitHub.", ") de GitHub.");
    Set(State::Downloading, T("Downloading...", "Descargando..."), what, 0);
    Net net;
    if (!net.ok) {
        Set(State::Available, T("Download and install ", "Descargar e instalar ") + r.version, net.error);
        return;
    }
    const std::string next = g_nro + ".new", old = g_nro + ".old";
    FILE* f = std::fopen(next.c_str(), "wb");
    if (!f) {
        Set(State::Failed, T("Check again", "Comprobar otra vez"),
            T("The SD card could not take the new .nro (", "La tarjeta SD no pudo guardar el nuevo .nro (") + paths::display(next) + ").");
        return;
    }
    static char buffer[1 << 16];
    std::setvbuf(f, buffer, _IOFBF, sizeof buffer);
    Sha256 sha;
    uint64_t written = 0;
    bool write_ok = true;
    int shown = -1;
    std::string error;
    bool ok = Get(Connect, r.url, {kUserAgent, "Accept: application/octet-stream"},
                  [&](const uint8_t* p, size_t n) {
                      if (written + n > r.size) {
                          error = T("the file is bigger than GitHub said", "el archivo es m\xC3\xA1s grande de lo que dijo GitHub");
                          return false;
                      }
                      sha.Update(p, n);
                      write_ok = std::fwrite(p, 1, n, f) == n;
                      written += n;
                      if (!write_ok) error = T("the SD card could not take the new .nro (is it full?)", "la tarjeta SD no pudo guardar el nuevo .nro (\xC2\xBF""est\xC3\xA1 llena?)");
                      return write_ok;
                  },
                  [&](uint64_t got, int64_t total) {
                      const uint64_t whole = total > 0 ? uint64_t(total) : r.size;
                      const int pct = whole ? int(got * 100 / whole) : -1;
                      if (pct == shown) return;
                      shown = pct;
                      Set(State::Downloading, T("Downloading ", "Descargando ") + std::to_string(pct) + "%", what, pct);
                  },
                  error);
    if (std::fclose(f) != 0 && ok) {
        ok = false;
        error = T("the SD card could not take the new .nro (is it full?)", "la tarjeta SD no pudo guardar el nuevo .nro (\xC2\xBF""est\xC3\xA1 llena?)");
    }
    // the checks: the whole file, its SHA-256, a .nro of this port and of this version
    if (ok && written != r.size) {
        ok = false;
        error = T("the download stopped at ", "la descarga se detuvo en ") + Mb(written) + T(" of ", " de ") + Mb(r.size);
    }
    if (ok) {
        const std::string digest = sha.HexDigest();
        if (!r.sha256.empty() && digest != r.sha256) {
            ok = false;
            error = T("the file is not the one the release lists (its SHA-256 differs)", "el archivo no es el que indica la versi\xC3\xB3n (su SHA-256 es otro)");
        } else if (r.sha256.empty()) {
            LOGW("update: GitHub gave no SHA-256 for %s: checked by its size and contents only (SHA-256 %s)",
                 r.version.c_str(), digest.c_str());
        }
    }
    if (ok) ok = CheckNro(next, r.version, error);
    if (!ok) {
        std::remove(next.c_str());
        LOGW("update: %s not installed: %s", r.version.c_str(), error.c_str());
        Set(State::Failed, T("Check again", "Comprobar otra vez"),
            T("The update stopped: ", "La actualizaci\xC3\xB3n se detuvo: ") + error + T(". Nothing was changed.", ". No se cambi\xC3\xB3 nada."));
        return;
    }
    // This .nro becomes .nro.old, the new one takes its name; put back if a rename fails.
    std::remove(old.c_str());
    if (std::rename(g_nro.c_str(), old.c_str()) != 0) {
        std::remove(next.c_str());
        Set(State::Failed, T("Check again", "Comprobar otra vez"),
            T("The running .nro could not be renamed. Nothing was changed.", "No se pudo renombrar el .nro en uso. No se cambi\xC3\xB3 nada."));
        return;
    }
    if (std::rename(next.c_str(), g_nro.c_str()) != 0) {
        std::rename(old.c_str(), g_nro.c_str());
        std::remove(next.c_str());
        Set(State::Failed, T("Check again", "Comprobar otra vez"),
            T("The new .nro could not take the old one's place. Nothing was changed.",
              "El nuevo .nro no pudo ocupar el lugar del anterior. No se cambi\xC3\xB3 nada."));
        return;
    }
    LOGI("update: %s installed as %s (%llu bytes, SHA-256 checked%s); the old version kept as %s", r.version.c_str(),
         paths::display(g_nro).c_str(), (unsigned long long)written, r.sha256.empty() ? " against nothing" : "",
         paths::display(old).c_str());
    Set(State::Installed, T("Restart with ", "Reiniciar con ") + r.version,
        r.version +
            T(" is installed. A closes the game and starts the new version: anything since the game last saved is "
              "lost, as when you quit. The old version is kept as ",
              " est\xC3\xA1 instalada. A cierra el juego y abre la nueva versi\xC3\xB3n: lo que no se haya guardado se pierde, "
              "como al salir. La versi\xC3\xB3n anterior se guarda como ") +
            paths::display(old) + ".");
}

void Run(void (*job)()) {
    if (g_busy.exchange(true)) return;
    g_done = false;
    g_worker = platform::spawn_thread(
        [job] {
            platform::set_thread_name("update");
            job();
            g_done = true;
        },
        512 << 10, -1);
    if (!g_worker) {
        g_busy = false;
        Set(State::Failed, T("Check again", "Comprobar otra vez"), T("The update could not start a thread.", "La actualizaci\xC3\xB3n no pudo crear un hilo."));
    }
}

}  // namespace

void init() {
    g_nro = paths::self_nro();
    if (!Available()) {
        Set(State::Off, "", T("Updates are checked on the Switch.", "Las actualizaciones se comprueban en la Switch."));
        return;
    }
    if (g_nro.size() < 4 || g_nro.compare(g_nro.size() - 4, 4, ".nro")) {
        Set(State::Off, "",
            T("The port was not started from its .nro (the Homebrew Menu passes it), so it cannot replace it. Update by "
              "copying the new release onto the SD card.",
              "El port no se abri\xC3\xB3 desde su .nro (el Homebrew Menu lo indica), as\xC3\xAD que no puede reemplazarlo. "
              "Actualiza copiando la nueva versi\xC3\xB3n en la tarjeta SD."));
        return;
    }
    // what an earlier download left behind when the console was turned off during it
    std::remove((g_nro + ".new").c_str());
    Set(State::Idle, T("Check for updates", "Buscar actualizaciones"),
        T("Asks GitHub whether a newer version of the port is out (the console must be online). Nothing is downloaded "
          "until you say so.",
          "Pregunta a GitHub si hay una versi\xC3\xB3n m\xC3\xA1s nueva del port (la consola debe estar conectada). No se "
          "descarga nada hasta que t\xC3\xBA lo digas."));
}

View view() {
    std::lock_guard<std::mutex> lock(g_lock);
    return g_view;
}

void act() {
    switch (view().state) {
        case State::Idle:
        case State::UpToDate:
        case State::Failed: Run(Check); break;
        case State::Available: Run(Install); break;
        case State::Installed:
            LOGI("update: restarting with the new version");
            g_restart = true;
            break;
        default: break;
    }
}

bool restart_requested() { return g_restart.load(); }

void start_next() {
    if (!g_restart || g_nro.empty()) return;
#if defined(__SWITCH__)
    if (!envHasNextLoad()) {
        LOGW("update: the homebrew loader cannot start the new version by itself: start it again from the menu");
        return;
    }
    const std::string args = "\"" + g_nro + "\"";
    const Result rc = envSetNextLoad(g_nro.c_str(), args.c_str());
    LOGI("update: %s starts next (%s)", paths::display(g_nro).c_str(), R_SUCCEEDED(rc) ? "set" : "refused");
#else
    LOGI("update: %s would start next", g_nro.c_str());
#endif
}

void frame() {
    if (g_worker && g_done.load()) {
        platform::join_thread(g_worker);
        g_worker = nullptr;
        g_busy = false;
    }
}

}  // namespace game::update
