// The in-game updater's own parts (src/game/update_core.cpp) on a computer: version order, the newest release in
// GitHub's JSON, SHA-256, the release notes as plain text, the checks of a downloaded .nro, and HTTP through
// redirects and chunks against tools/tests/update_test_server.py. Run by tools/tests/update_test.sh.
//   update_test <port of the test server> <the file it serves> <a built .nro> [GitHub's releases JSON]
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "game/update_core.h"

using namespace game::update;

namespace {

int g_failed = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) g_failed++;
}

std::vector<uint8_t> ReadFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}
void WriteFile(const std::string& path, const std::vector<uint8_t>& d) {
    std::ofstream f(path, std::ios::binary);
    f.write(reinterpret_cast<const char*>(d.data()), std::streamsize(d.size()));
}
std::string Sha(const std::vector<uint8_t>& d) {
    Sha256 s;
    s.Update(d.data(), d.size());
    return s.HexDigest();
}

int g_port = 0;
struct Plain : Stream {
    int fd = -1;
    ~Plain() override {
        if (fd >= 0) close(fd);
    }
    long Read(void* p, size_t n) override { return long(::read(fd, p, n)); }
    bool Write(const void* p, size_t n) override { return ::write(fd, p, n) == long(n); }
};
std::vector<std::string> g_hosts;  // the hosts asked for, in order
std::unique_ptr<Stream> Connect(const std::string& host, std::string& error) {
    g_hosts.push_back(host);
    auto s = std::make_unique<Plain>();
    s->fd = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(uint16_t(g_port));
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(s->fd, reinterpret_cast<sockaddr*>(&a), sizeof a)) {
        error = "no test server";
        return nullptr;
    }
    return s;
}

bool Download(const std::string& path, std::vector<uint8_t>& out, std::string& error, int64_t* total = nullptr) {
    out.clear();
    return Get(Connect, "https://github.test" + path, {"User-Agent: test"},
               [&](const uint8_t* p, size_t n) {
                   out.insert(out.end(), p, p + n);
                   return true;
               },
               [&](uint64_t, int64_t t) {
                   if (total) *total = t;
               },
               error);
}

std::string Asset(const std::string& name, uint64_t size, const std::string& digest, const std::string& tag) {
    return "{\"name\":\"" + name + "\",\"size\":" + std::to_string(size) +
           (digest.empty() ? "" : ",\"digest\":\"sha256:" + digest + "\"") +
           ",\"browser_download_url\":\"https://github.com/SantiBros/NFSMostWanted2012-Android-Switch/releases/download/" +
           tag + "/" + name + "\"}";
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: update_test <port> <served file> <built .nro> [releases.json]\n");
        return 2;
    }
    g_port = std::atoi(argv[1]);
    const std::vector<uint8_t> served = ReadFile(argv[2]);
    const std::string nro = argv[3];

    // versions
    Check(CompareVersions("0.4.1", "0.4.0") > 0, "0.4.1 is newer than 0.4.0");
    Check(CompareVersions("0.4.10", "0.4.9") > 0, "0.4.10 is newer than 0.4.9");
    Check(CompareVersions("v0.4.0", "0.4.0") == 0, "the tag v0.4.0 names 0.4.0");
    Check(CompareVersions("0.4", "0.4.0") == 0, "0.4 is 0.4.0");
    Check(CompareVersions("0.3.2", "0.4.0") < 0, "0.3.2 is older than 0.4.0");

    // SHA-256 (FIPS 180-2's examples)
    {
        Sha256 a;
        Check(a.HexDigest() == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "SHA-256 of nothing");
        Sha256 b;
        b.Update("abc", 3);
        Check(b.HexDigest() == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256 of abc");
        Sha256 c;
        const std::string m(1000000, 'a');
        for (size_t i = 0; i < m.size(); i += 777) c.Update(m.data() + i, std::min<size_t>(777, m.size() - i));
        Check(c.HexDigest() == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0",
              "SHA-256 of a million a's, fed in odd parts");
    }

    // GitHub's list of releases
    {
        const std::string d1 = std::string(64, 'a'), d2 = std::string(64, 'b');
        const std::string json =
            "[{\"tag_name\":\"v0.4.9\",\"draft\":true,\"prerelease\":false,\"name\":\"draft\",\"body\":\"\",\"assets\":[" +
            Asset("NFSMostWanted2012-0.4.9.nro", 100, d1, "v0.4.9") + "]}," +
            "{\"tag_name\":\"v0.4.8\",\"draft\":false,\"prerelease\":true,\"name\":\"beta\",\"body\":\"\",\"assets\":[" +
            Asset("NFSMostWanted2012-0.4.8.nro", 100, d1, "v0.4.8") + "]}," +
            "{\"tag_name\":\"v0.4.7\",\"draft\":false,\"prerelease\":false,\"name\":\"wrong file\",\"body\":\"\",\"assets\":[" +
            Asset("NFSMostWanted2012-0.4.65.nro", 100, d1, "v0.4.7") + "]}," +
            "{\"tag_name\":\"v0.4.6\",\"draft\":false,\"prerelease\":false,\"name\":\"0.4.6 \\u2014 deko3d\","
            "\"html_url\":\"https://github.com/x/y/releases/tag/v0.4.6\",\"body\":\"## What's new\\r\\n- **deko3d** draws "
            "the game\\r\\n| file | SHA-256 |\\r\\n\",\"assets\":[" +
            Asset("NFSMostWanted2012-0.4.6.zip", 5000, "", "v0.4.6") + "," + Asset("NFSMostWanted2012-0.4.6.nro", 1234, d2, "v0.4.6") +
            "]}," + "{\"tag_name\":\"v0.4.5\",\"draft\":false,\"prerelease\":false,\"name\":\"old\",\"body\":\"| NFSMostWanted2012-0.4.5.nro | `" +
            d1 + "` |\",\"assets\":[" + Asset("NFSMostWanted2012-0.4.5.nro", 99, "", "v0.4.5") + "]}]";
        Release r;
        std::string error;
        Check(NewestRelease(json, r, error), "a release is found in a made-up list");
        Check(r.version == "0.4.6", "the newest real release is 0.4.6, not a draft, a pre-release or a mismatched file (" + r.version + ")");
        Check(r.size == 1234 && r.sha256 == d2, "its .nro's size and the SHA-256 from GitHub's digest");
        Check(r.name == "0.4.6 \xe2\x80\x94 deko3d", "its title, with a \\u escape");
        Check(r.url.find("/v0.4.6/NFSMostWanted2012-0.4.6.nro") != std::string::npos, "its download link");
        const std::string only_old = "[{\"tag_name\":\"0.4.5\",\"draft\":false,\"prerelease\":false,\"body\":\"| NFSMostWanted2012-0.4.5.nro | `" +
                                     d1 + "` |\",\"assets\":[" + Asset("NFSMostWanted2012-0.4.5.nro", 99, "", "0.4.5") + "]}]";
        Check(NewestRelease(only_old, r, error) && r.sha256 == d1, "without a digest, the SHA-256 the description lists");
        bool ok = !NewestRelease("[]", r, error);
        Check(ok, "no release in an empty list: " + error);
        ok = !NewestRelease("{\"message\":\"API rate limit exceeded\"}", r, error) && error.find("rate limit") != std::string::npos;
        Check(ok, "GitHub's error message is passed on: " + error);
        Check(!NewestRelease("[{\"tag_name\":", r, error), "a cut-off answer is refused");
        if (argc > 4) {
            const std::vector<uint8_t> real = ReadFile(argv[4]);
            const std::string text(real.begin(), real.end());
            const bool any = NewestRelease(text, r, error);
            std::printf("     GitHub's real list (%zu bytes): %s\n", text.size(),
                        any ? ("newest with a .nro: " + r.version).c_str() : error.c_str());
            Check(any || error.find("no release") != std::string::npos, "GitHub's real list of releases is read");
        }
    }

    // the notes as plain text
    {
        const auto lines = PlainLines("## What's new\r\n\r\n- **deko3d**, the Switch's own [graphics API](https://x.y), "
                                      "draws the game\n| a | b |\n<img src=x>\n```\ncode\n```\n* `settings.ini` kept\n",
                                      40, 10);
        Check(!lines.empty() && lines[0] == "What's new", "a heading as text (" + (lines.empty() ? "" : lines[0]) + ")");
        Check(lines.size() >= 3 && lines[1].rfind("- deko3d, the Switch's own graphics", 0) == 0,
              "a bullet without emphasis or the link's address (" + (lines.size() > 1 ? lines[1] : "") + ")");
        bool table = false, code = false;
        for (const auto& l : lines) table |= l.find('|') != std::string::npos, code |= l.find("code") != std::string::npos;
        Check(!table && !code, "tables, HTML and code blocks left out");
        Check(lines.back() == "- settings.ini kept", "the last bullet (" + lines.back() + ")");
        Check(PlainLines(std::string(500, 'x'), 40, 3).size() == 3, "at most the lines asked for");
        const std::string notes = "**One line**\r\n\r\n## Which file do I download?\r\n| a | b |\r\n\r\n## What's new in 0.4.0\r\n\r\n- **deko3d**\r\n## Known issues\r\n";
        const auto wn = PlainLines(WhatsNew(notes), 60, 10);
        Check(!wn.empty() && wn[0] == "- deko3d", "the notes start at their What's new section (" + (wn.empty() ? "" : wn[0]) + ")");
        Check(WhatsNew("- just a list\n") == "- just a list\n", "notes without that heading are shown whole");
    }

    // HTTP
    {
        std::vector<uint8_t> got;
        std::string error;
        int64_t total = -2;
        Check(Download("/sized", got, error, &total) && got == served && total == int64_t(served.size()), "a sized answer");
        Check(Download("/chunked", got, error) && got == served, "a chunked answer");
        g_hosts.clear();
        Check(Download("/download/v0.4.6/NFSMostWanted2012-0.4.6.nro", got, error) && got == served,
              "a release download redirected to another host");
        Check(g_hosts.size() == 2 && g_hosts[1] == "release-assets.example.test", "the redirect's host is asked");
        Check(Download("/redirect-relative", got, error) && got == served, "a relative redirect");
        bool ok = !Download("/missing", got, error) && error.find("404") != std::string::npos;
        Check(ok, "a 404: " + error);
        ok = !Download("/loop", got, error) && error == "too many redirects";
        Check(ok, "endless redirects: " + error);
        ok = !Download("/cut", got, error) && error.find("broke off") != std::string::npos;
        Check(ok, "a cut download: " + error);
        Check(!Get(Connect, "http://github.test/sized", {}, [](const uint8_t*, size_t) { return true; }, nullptr, error),
              "plain http is refused");
    }

    // the checks of a downloaded .nro
    {
        std::vector<uint8_t> n = ReadFile(nro);
        std::string error, version;
        Check(n.size() > 0x4000 && std::memcmp(n.data() + 0x10, "NRO0", 4) == 0, "the built .nro is read");
        // its version from its NACP: what a release of it would be
        const uint32_t nro_size = n[0x18] | n[0x19] << 8 | n[0x1A] << 16 | uint32_t(n[0x1B]) << 24;
        uint64_t nacp = 0;
        std::memcpy(&nacp, n.data() + nro_size + 8 + 16, 8);
        version = reinterpret_cast<const char*>(n.data() + nro_size + nacp + 0x3060);
        bool ok = CheckNro(nro, version, error);
        Check(ok, "the built .nro passes as version " + version + (ok ? "" : ": " + error));
        ok = !CheckNro(nro, "9.9.9", error);
        Check(ok, "another version is refused: " + error);
        const std::string t = "/tmp/nfsmw_update_test.nro";
        WriteFile(t, std::vector<uint8_t>(n.begin(), n.end() - 1000));
        ok = !CheckNro(t, version, error);
        Check(ok, "a cut-off .nro is refused: " + error);
        std::vector<uint8_t> other = n;
        std::memcpy(other.data() + nro_size + nacp + 0x200, "Somebody", 9);
        WriteFile(t, other);
        ok = !CheckNro(t, version, error);
        Check(ok, "another author's .nro is refused: " + error);
        std::vector<uint8_t> junk(n.size(), 0x5A);
        WriteFile(t, junk);
        ok = !CheckNro(t, version, error);
        Check(ok, "a file that is no .nro is refused: " + error);
        std::remove(t.c_str());
        Check(Sha(n).size() == 64, "the .nro's SHA-256: " + Sha(n));
    }

    std::printf("%s\n", g_failed ? "SOME TESTS FAILED" : "all tests passed");
    return g_failed ? 1 : 0;
}
