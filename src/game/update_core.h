// The parts of the in-game updater (game/update.cpp, 0.4.0) that are not the
// Switch's own, so they are tested on a computer too (tools/tests/update_test.cpp):
// HTTP over a byte stream, GitHub's list of releases, versions, SHA-256, and the
// checks that a downloaded .nro is this port's, of the release's version.
// Adapted from the Spider-Man 2 port's updater (SantiBros/SpiderMan2-2004-NX,
// switch/update_core.cpp, MIT), as is its use: the newest release's file is
// downloaded through its browser_download_url, the link a browser uses, so
// GitHub counts the download.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace game::update {

// A connection to a host's port 443: the Switch's TLS on the console, a plain
// local connection in the tests.
struct Stream {
    virtual ~Stream() = default;
    virtual long Read(void* p, size_t n) = 0;  // bytes read, 0 at the end, below 0 an error
    virtual bool Write(const void* p, size_t n) = 0;
};
using Connector = std::function<std::unique_ptr<Stream>(const std::string& host, std::string& error)>;

// GET an https:// address, following up to 5 redirects. Each header line is sent
// as given ("User-Agent: ..."). The body goes to sink as it comes (false from
// sink stops it); progress gets the bytes so far and the whole size (-1 when the
// server does not say).
bool Get(const Connector& connect, const std::string& url, const std::vector<std::string>& headers,
         const std::function<bool(const uint8_t*, size_t)>& sink, const std::function<void(uint64_t, int64_t)>& progress,
         std::string& error);

// "0.4.10" against "0.4.9", part by part: below 0, 0 or above 0.
int CompareVersions(const std::string& a, const std::string& b);

// A release of the port with its .nro (the asset NFSMostWanted2012-<version>.nro).
struct Release {
    std::string version;    // from the asset's name; the release's tag names it too
    std::string tag;        // "v0.4.0"
    std::string name;       // the release's title
    std::string notes;      // its description, as plain text
    std::string url;        // the .nro's browser_download_url
    std::string page;       // the release's page (html_url)
    uint64_t size = 0;      // the .nro's size
    std::string sha256;     // the .nro's SHA-256 (64 hex digits) from GitHub's "digest", or the description; may be empty
};
// The newest release in the JSON of GitHub's list of releases
// (GET /repos/<owner>/<repo>/releases): not a draft or a pre-release, with the
// .nro asset, whose tag names the same version. False and why when there is none.
bool NewestRelease(const std::string& json, Release& out, std::string& error);

// The part of a release description under its first "What's new" heading (the
// port's release notes start with the download table), or all of it.
std::string WhatsNew(const std::string& markdown);

// Markdown made readable as plain text: headings, emphasis, links, tables and
// HTML left out; at most max_lines lines of at most width characters.
std::vector<std::string> PlainLines(const std::string& markdown, size_t width, size_t max_lines);

// SHA-256, fed in parts.
class Sha256 {
public:
    Sha256();
    void Update(const void* p, size_t n);
    std::string HexDigest();  // 64 lowercase hex digits; the object is used up

private:
    void Block(const uint8_t* p);
    uint32_t h_[8];
    uint8_t buf_[64];
    size_t used_ = 0;
    uint64_t total_ = 0;
};

// A downloaded .nro checked before it takes the running one's place: an NRO
// ("NRO0"), complete (the size its header and its assets give), with the
// NACP of this port (its title starts with "NFS Most Wanted 2012", its author is
// SantiBros) and of the expected version. False and why otherwise.
bool CheckNro(const std::string& path, const std::string& version, std::string& error);

}  // namespace game::update
