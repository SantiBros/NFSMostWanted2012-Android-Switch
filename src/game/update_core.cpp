#include "game/update_core.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace game::update {

namespace {

// ---- HTTP -------------------------------------------------------------------------------------

// A stream read ahead: lines for the headers and chunk sizes, the rest as it comes.
class Reader {
public:
    explicit Reader(Stream& s) : s_(s) {}
    long Some(uint8_t* out, size_t n) {  // up to n bytes: 0 at the end
        if (pos_ == buf_.size() && !Fill()) return eof_ ? 0 : -1;
        const size_t k = std::min(n, buf_.size() - pos_);
        std::memcpy(out, buf_.data() + pos_, k);
        pos_ += k;
        return long(k);
    }
    bool Line(std::string& line) {
        for (;;) {
            const size_t nl = buf_.find("\r\n", pos_);
            if (nl != std::string::npos) {
                line = buf_.substr(pos_, nl - pos_);
                pos_ = nl + 2;
                return true;
            }
            if (buf_.size() - pos_ > 8192 || !Fill()) return false;
        }
    }

private:
    bool Fill() {
        if (pos_) {
            buf_.erase(0, pos_);
            pos_ = 0;
        }
        char b[16384];
        const long n = s_.Read(b, sizeof b);
        if (n <= 0) {
            eof_ = n == 0;
            return false;
        }
        buf_.append(b, size_t(n));
        return true;
    }
    Stream& s_;
    std::string buf_;
    size_t pos_ = 0;
    bool eof_ = false;
};

std::string Lower(std::string s) {
    for (char& c : s) c = char(std::tolower(uint8_t(c)));
    return s;
}

// ---- JSON (what GitHub's list of releases needs) ------------------------------------------------

struct Json {
    enum Type { kNull, kBool, kNumber, kString, kArray, kObject } type = kNull;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<Json> items;                             // array
    std::vector<std::pair<std::string, Json>> members;   // object, in order
    const Json* Get(const char* key) const {
        for (const auto& m : members)
            if (m.first == key) return &m.second;
        return nullptr;
    }
    std::string Str(const char* key) const {
        const Json* v = Get(key);
        return v && v->type == kString ? v->s : std::string();
    }
    bool Bool(const char* key) const {
        const Json* v = Get(key);
        return v && v->type == kBool && v->b;
    }
    double Num(const char* key) const {
        const Json* v = Get(key);
        return v && v->type == kNumber ? v->n : 0;
    }
};

class Parser {
public:
    explicit Parser(const std::string& t) : t_(t) {}
    bool Parse(Json& out) {
        if (!Value(out, 0)) return false;
        Space();
        return p_ == t_.size();
    }

private:
    void Space() {
        while (p_ < t_.size() && (t_[p_] == ' ' || t_[p_] == '\t' || t_[p_] == '\n' || t_[p_] == '\r')) p_++;
    }
    bool Literal(const char* w) {
        const size_t n = std::strlen(w);
        if (t_.compare(p_, n, w)) return false;
        p_ += n;
        return true;
    }
    static void Utf8(uint32_t c, std::string& out) {
        if (c < 0x80) out += char(c);
        else if (c < 0x800) out += char(0xC0 | c >> 6), out += char(0x80 | (c & 0x3F));
        else if (c < 0x10000) out += char(0xE0 | c >> 12), out += char(0x80 | (c >> 6 & 0x3F)), out += char(0x80 | (c & 0x3F));
        else
            out += char(0xF0 | c >> 18), out += char(0x80 | (c >> 12 & 0x3F)), out += char(0x80 | (c >> 6 & 0x3F)),
                out += char(0x80 | (c & 0x3F));
    }
    bool Hex4(uint32_t& v) {
        if (p_ + 4 > t_.size()) return false;
        v = 0;
        for (int i = 0; i < 4; i++) {
            const char c = t_[p_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= uint32_t(c - '0');
            else if (c >= 'a' && c <= 'f') v |= uint32_t(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= uint32_t(c - 'A' + 10);
            else return false;
        }
        return true;
    }
    bool String(std::string& out) {
        if (p_ >= t_.size() || t_[p_] != '"') return false;
        p_++;
        while (p_ < t_.size()) {
            const char c = t_[p_++];
            if (c == '"') return true;
            if (c != '\\') {
                out += c;
                continue;
            }
            if (p_ >= t_.size()) return false;
            const char e = t_[p_++];
            switch (e) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': {
                    uint32_t c1;
                    if (!Hex4(c1)) return false;
                    if (c1 >= 0xD800 && c1 < 0xDC00 && t_.compare(p_, 2, "\\u") == 0) {
                        p_ += 2;
                        uint32_t c2;
                        if (!Hex4(c2)) return false;
                        c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
                    }
                    Utf8(c1, out);
                    break;
                }
                default: out += e; break;  // \" \\ \/
            }
        }
        return false;
    }
    bool Value(Json& v, int depth) {
        if (depth > 64) return false;
        Space();
        if (p_ >= t_.size()) return false;
        const char c = t_[p_];
        if (c == '{') {
            v.type = Json::kObject;
            p_++;
            Space();
            if (p_ < t_.size() && t_[p_] == '}') return p_++, true;
            for (;;) {
                Space();
                std::string key;
                if (!String(key)) return false;
                Space();
                if (p_ >= t_.size() || t_[p_++] != ':') return false;
                v.members.emplace_back(std::move(key), Json{});
                if (!Value(v.members.back().second, depth + 1)) return false;
                Space();
                if (p_ >= t_.size()) return false;
                if (t_[p_] == ',') {
                    p_++;
                    continue;
                }
                if (t_[p_] == '}') return p_++, true;
                return false;
            }
        }
        if (c == '[') {
            v.type = Json::kArray;
            p_++;
            Space();
            if (p_ < t_.size() && t_[p_] == ']') return p_++, true;
            for (;;) {
                v.items.emplace_back();
                if (!Value(v.items.back(), depth + 1)) return false;
                Space();
                if (p_ >= t_.size()) return false;
                if (t_[p_] == ',') {
                    p_++;
                    continue;
                }
                if (t_[p_] == ']') return p_++, true;
                return false;
            }
        }
        if (c == '"') {
            v.type = Json::kString;
            return String(v.s);
        }
        if (Literal("true")) return v.type = Json::kBool, v.b = true, true;
        if (Literal("false")) return v.type = Json::kBool, v.b = false, true;
        if (Literal("null")) return v.type = Json::kNull, true;
        const char* start = t_.c_str() + p_;
        char* end = nullptr;
        v.n = std::strtod(start, &end);
        if (end == start) return false;
        v.type = Json::kNumber;
        p_ += size_t(end - start);
        return true;
    }
    const std::string& t_;
    size_t p_ = 0;
};

bool IsHex64(const std::string& s) {
    return s.size() == 64 && std::all_of(s.begin(), s.end(), [](char c) { return std::isxdigit(uint8_t(c)); });
}

// A SHA-256 in the release's description, on the line that names the file (the port's
// descriptions list each file's SHA-256).
std::string ShaInNotes(const std::string& notes, const std::string& file) {
    size_t at = 0;
    while ((at = notes.find(file, at)) != std::string::npos) {
        const size_t line_end = notes.find('\n', at);
        const std::string line = notes.substr(at, line_end == std::string::npos ? std::string::npos : line_end - at);
        for (size_t i = 0; i + 64 <= line.size(); i++) {
            const std::string w = line.substr(i, 64);
            if (IsHex64(w) && (i + 64 == line.size() || !std::isxdigit(uint8_t(line[i + 64]))) &&
                (i == 0 || !std::isxdigit(uint8_t(line[i - 1]))))
                return Lower(w);
        }
        at += file.size();
    }
    return {};
}

}  // namespace

bool Get(const Connector& connect, const std::string& url, const std::vector<std::string>& headers,
         const std::function<bool(const uint8_t*, size_t)>& sink, const std::function<void(uint64_t, int64_t)>& progress,
         std::string& error) {
    std::string at = url;
    for (int hop = 0; hop < 6; hop++) {
        const std::string scheme = "https://";
        if (at.compare(0, scheme.size(), scheme)) {
            error = "not an https address: " + at;
            return false;
        }
        const size_t slash = at.find('/', scheme.size());
        const std::string host = at.substr(scheme.size(), slash == std::string::npos ? std::string::npos : slash - scheme.size());
        const std::string path = slash == std::string::npos ? "/" : at.substr(slash);
        std::unique_ptr<Stream> s = connect(host, error);
        if (!s) return false;
        std::string req = "GET " + path + " HTTP/1.1\r\nHost: " + host + "\r\n";
        for (const std::string& h : headers) req += h + "\r\n";
        req += "Connection: close\r\n\r\n";
        if (!s->Write(req.data(), req.size())) {
            error = "could not send the request to " + host;
            return false;
        }
        Reader r(*s);
        std::string line;
        if (!r.Line(line) || line.compare(0, 5, "HTTP/")) {
            error = host + " gave no answer";
            return false;
        }
        const size_t sp = line.find(' ');
        const int status = sp == std::string::npos ? 0 : std::atoi(line.c_str() + sp + 1);
        std::string location;
        int64_t length = -1;
        bool chunked = false;
        for (;;) {
            if (!r.Line(line)) {
                error = host + "'s answer was cut off";
                return false;
            }
            if (line.empty()) break;
            const size_t colon = line.find(':');
            if (colon == std::string::npos) continue;
            std::string name = Lower(line.substr(0, colon)), value = line.substr(colon + 1);
            value.erase(0, value.find_first_not_of(" \t"));
            if (name == "location") location = value;
            else if (name == "content-length") length = std::strtoll(value.c_str(), nullptr, 10);
            else if (name == "transfer-encoding") chunked = Lower(value).find("chunked") != std::string::npos;
        }
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            if (location.empty()) {
                error = host + " redirected nowhere";
                return false;
            }
            at = location[0] == '/' ? scheme + host + location : location;
            continue;
        }
        if (status != 200) {
            error = host + " answered " + std::to_string(status) +
                    (status == 403 ? " (GitHub's limit of requests: try again in an hour)" : "");
            return false;
        }
        uint64_t got = 0;
        uint8_t b[16384];
        auto take = [&](uint64_t want) {  // want bytes of the body, or to the end when ~0
            while (want) {
                const long n = r.Some(b, size_t(std::min<uint64_t>(want, sizeof b)));
                if (n == 0 && want == ~0ull) return true;
                if (n <= 0) {
                    error = "the download from " + host + " broke off";
                    return false;
                }
                if (!sink(b, size_t(n))) {
                    if (error.empty()) error = "the download was stopped";
                    return false;
                }
                got += uint64_t(n);
                if (want != ~0ull) want -= uint64_t(n);
                if (progress) progress(got, length);
            }
            return true;
        };
        if (!chunked) return take(length >= 0 ? uint64_t(length) : ~0ull);
        for (;;) {
            if (!r.Line(line)) {
                error = "the download from " + host + " broke off";
                return false;
            }
            const uint64_t size = std::strtoull(line.c_str(), nullptr, 16);
            if (!size) return true;  // the trailer is not needed: the connection closes
            if (!take(size) || !r.Line(line)) return false;
        }
    }
    error = "too many redirects";
    return false;
}

int CompareVersions(const std::string& a, const std::string& b) {
    size_t i = 0, j = 0;
    // "v0.4.0" (a tag) is 0.4.0
    while (i < a.size() && !std::isdigit(uint8_t(a[i]))) i++;
    while (j < b.size() && !std::isdigit(uint8_t(b[j]))) j++;
    while (i < a.size() || j < b.size()) {
        long x = 0, y = 0;
        while (i < a.size() && std::isdigit(uint8_t(a[i]))) x = x * 10 + (a[i++] - '0');
        while (j < b.size() && std::isdigit(uint8_t(b[j]))) y = y * 10 + (b[j++] - '0');
        if (x != y) return x < y ? -1 : 1;
        while (i < a.size() && !std::isdigit(uint8_t(a[i]))) i++;
        while (j < b.size() && !std::isdigit(uint8_t(b[j]))) j++;
    }
    return 0;
}

bool NewestRelease(const std::string& json, Release& out, std::string& error) {
    Json root;
    if (!Parser(json).Parse(root) || root.type != Json::kArray) {
        error = root.type == Json::kObject && !root.Str("message").empty() ? "GitHub said: " + root.Str("message")
                                                                             : "GitHub's answer could not be read";
        return false;
    }
    const std::string prefix = "NFSMostWanted2012-", suffix = ".nro";
    bool found = false;
    for (const Json& rel : root.items) {
        if (rel.type != Json::kObject || rel.Bool("draft") || rel.Bool("prerelease")) continue;
        const Json* assets = rel.Get("assets");
        if (!assets || assets->type != Json::kArray) continue;
        const std::string tag = rel.Str("tag_name");
        for (const Json& a : assets->items) {
            const std::string name = a.Str("name");
            if (name.size() <= prefix.size() + suffix.size() || name.compare(0, prefix.size(), prefix) ||
                name.compare(name.size() - suffix.size(), suffix.size(), suffix))
                continue;
            const std::string version = name.substr(prefix.size(), name.size() - prefix.size() - suffix.size());
            if (version.empty() || !std::isdigit(uint8_t(version[0])) || version.find_first_not_of("0123456789.") != std::string::npos)
                continue;
            // the release's tag names the same version ("v0.4.0" or "0.4.0"): the file is that release's
            if (CompareVersions(tag, version) != 0 || tag.find_first_of("0123456789") == std::string::npos) continue;
            if (found && CompareVersions(version, out.version) <= 0) continue;
            Release r;
            r.version = version;
            r.tag = tag;
            r.name = rel.Str("name");
            r.notes = rel.Str("body");
            r.page = rel.Str("html_url");
            r.url = a.Str("browser_download_url");
            r.size = uint64_t(a.Num("size"));
            const std::string digest = a.Str("digest");
            if (digest.compare(0, 7, "sha256:") == 0 && IsHex64(digest.substr(7))) r.sha256 = Lower(digest.substr(7));
            else r.sha256 = ShaInNotes(r.notes, name);
            if (r.url.compare(0, 8, "https://") || !r.size) continue;
            out = r;
            found = true;
        }
    }
    if (!found) error = "GitHub lists no release with the port's .nro file";
    return found;
}

std::string WhatsNew(const std::string& md) {
    const std::string low = Lower(md);
    size_t at = 0;
    while ((at = low.find("what's new", at)) != std::string::npos) {
        const size_t line = low.rfind('\n', at) == std::string::npos ? 0 : low.rfind('\n', at) + 1;
        if (low.find_first_not_of(" \t", line) != std::string::npos && low[low.find_first_not_of(" \t", line)] == '#') {
            const size_t end = md.find('\n', at);
            return end == std::string::npos ? std::string() : md.substr(end + 1);
        }
        at += 10;
    }
    return md;
}

std::vector<std::string> PlainLines(const std::string& md, size_t width, size_t max_lines) {
    std::vector<std::string> out;
    if (width < 8) width = 8;
    // text wrapped at width: the first line starts with first, the others with more
    auto add_wrapped = [&](std::string text, const std::string& first, const std::string& more) {
        bool head = true;
        while (!text.empty() && out.size() < max_lines) {
            const std::string& pre = head ? first : more;
            const size_t room = width - pre.size();
            if (text.size() <= room) {
                out.push_back(pre + text);
                return;
            }
            size_t cut = text.rfind(' ', room);
            if (cut == std::string::npos || cut == 0) cut = room;
            out.push_back(pre + text.substr(0, cut));
            text.erase(0, cut);
            text.erase(0, text.find_first_not_of(' ') == std::string::npos ? text.size() : text.find_first_not_of(' '));
            head = false;
        }
    };
    size_t at = 0;
    bool in_code = false;
    while (at < md.size() && out.size() < max_lines) {
        size_t nl = md.find('\n', at);
        if (nl == std::string::npos) nl = md.size();
        std::string line = md.substr(at, nl - at);
        at = nl + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t s0 = line.find_first_not_of(" \t");
        if (s0 == std::string::npos) continue;
        line = line.substr(s0);
        if (line.compare(0, 3, "```") == 0) {
            in_code = !in_code;
            continue;
        }
        if (in_code || line[0] == '|' || line[0] == '<' || line.compare(0, 3, "---") == 0 || line[0] == '>') continue;
        bool bullet = false;
        if (line[0] == '#') {
            line.erase(0, line.find_first_not_of('#'));
        } else if ((line[0] == '-' || line[0] == '*' || line[0] == '+') && line.size() > 1 && line[1] == ' ') {
            line = line.substr(2);
            bullet = true;
        }
        // links [text](url) as their text; images, emphasis and code marks left out
        std::string t;
        for (size_t i = 0; i < line.size(); i++) {
            const char c = line[i];
            if ((c == '[' || (c == '!' && i + 1 < line.size() && line[i + 1] == '['))) {
                const size_t open = c == '!' ? i + 1 : i;
                const size_t close = line.find("](", open);
                const size_t end = close == std::string::npos ? close : line.find(')', close);
                if (end != std::string::npos) {
                    if (c == '[') t += line.substr(open + 1, close - open - 1);
                    i = end;
                    continue;
                }
            }
            if (c == '*' || c == '`') continue;
            if (c == '_' && (i == 0 || line[i - 1] == ' ' || i + 1 == line.size() || line[i + 1] == ' ' ||
                             line[i + 1] == '.' || line[i + 1] == ',')) continue;
            t += c;
        }
        const size_t b = t.find_first_not_of(' ');
        if (b == std::string::npos) continue;
        t = t.substr(b);
        while (!t.empty() && t.back() == ' ') t.pop_back();
        if (bullet) add_wrapped(t, "- ", "  ");
        else add_wrapped(t, "", "");
    }
    return out;
}

// ---- SHA-256 ----------------------------------------------------------------------------------

namespace {
constexpr uint32_t kK[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
    0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
    0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
    0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08,
    0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
    0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
inline uint32_t Rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
}  // namespace

Sha256::Sha256() : h_{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19} {}

void Sha256::Block(const uint8_t* p) {
    uint32_t w[64];
    for (int i = 0; i < 16; i++) w[i] = uint32_t(p[i * 4]) << 24 | uint32_t(p[i * 4 + 1]) << 16 | uint32_t(p[i * 4 + 2]) << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; i++) {
        const uint32_t s0 = Rotr(w[i - 15], 7) ^ Rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const uint32_t s1 = Rotr(w[i - 2], 17) ^ Rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3], e = h_[4], f = h_[5], g = h_[6], h = h_[7];
    for (int i = 0; i < 64; i++) {
        const uint32_t t1 = h + (Rotr(e, 6) ^ Rotr(e, 11) ^ Rotr(e, 25)) + ((e & f) ^ (~e & g)) + kK[i] + w[i];
        const uint32_t t2 = (Rotr(a, 2) ^ Rotr(a, 13) ^ Rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g, g = f, f = e, e = d + t1, d = c, c = b, b = a, a = t1 + t2;
    }
    h_[0] += a, h_[1] += b, h_[2] += c, h_[3] += d, h_[4] += e, h_[5] += f, h_[6] += g, h_[7] += h;
}

void Sha256::Update(const void* data, size_t n) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    total_ += n;
    if (used_) {
        const size_t k = std::min(n, 64 - used_);
        std::memcpy(buf_ + used_, p, k);
        used_ += k, p += k, n -= k;
        if (used_ < 64) return;
        Block(buf_);
        used_ = 0;
    }
    for (; n >= 64; p += 64, n -= 64) Block(p);
    std::memcpy(buf_, p, n);
    used_ = n;
}

std::string Sha256::HexDigest() {
    const uint64_t bits = total_ * 8;
    const uint8_t one = 0x80, zero = 0;
    Update(&one, 1);
    while (used_ != 56) Update(&zero, 1);
    uint8_t len[8];
    for (int i = 0; i < 8; i++) len[i] = uint8_t(bits >> (56 - 8 * i));
    Update(len, 8);
    char out[65];
    for (int i = 0; i < 8; i++) std::snprintf(out + i * 8, 9, "%08x", h_[i]);
    return std::string(out, 64);
}

// ---- the .nro ---------------------------------------------------------------------------------

bool CheckNro(const std::string& path, const std::string& version, std::string& error) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        error = "the downloaded file could not be read";
        return false;
    }
    auto read_at = [&](uint64_t off, void* p, size_t n) {
        return std::fseek(f, long(off), SEEK_SET) == 0 && std::fread(p, 1, n, f) == n;
    };
    auto u32 = [](const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; };
    auto u64 = [&](const uint8_t* p) { return uint64_t(u32(p)) | uint64_t(u32(p + 4)) << 32; };
    std::fseek(f, 0, SEEK_END);
    const uint64_t file_size = uint64_t(std::ftell(f));
    uint8_t head[0x80];
    bool ok = false;
    do {
        if (!read_at(0, head, sizeof head) || std::memcmp(head + 0x10, "NRO0", 4)) {
            error = "the downloaded file is not a Switch .nro";
            break;
        }
        const uint32_t nro_size = u32(head + 0x18);
        uint8_t aset[0x38];
        if (nro_size < 0x80 || nro_size >= file_size || !read_at(nro_size, aset, sizeof aset) || std::memcmp(aset, "ASET", 4)) {
            error = "the downloaded .nro is incomplete (no assets)";
            break;
        }
        uint64_t end = 0;
        for (int i = 0; i < 3; i++) end = std::max(end, u64(aset + 8 + i * 16) + u64(aset + 16 + i * 16));
        const uint64_t nacp_off = nro_size + u64(aset + 8 + 16), nacp_size = u64(aset + 16 + 16);
        if (nro_size + end != file_size) {
            error = "the downloaded .nro is incomplete";
            break;
        }
        std::vector<uint8_t> nacp(0x4000);
        if (nacp_size < 0x4000 || !read_at(nacp_off, nacp.data(), nacp.size())) {
            error = "the downloaded .nro has no title information";
            break;
        }
        // the American English entry (the first)
        const std::string title(reinterpret_cast<const char*>(nacp.data()), strnlen(reinterpret_cast<const char*>(nacp.data()), 0x200));
        const std::string author(reinterpret_cast<const char*>(nacp.data() + 0x200),
                                 strnlen(reinterpret_cast<const char*>(nacp.data() + 0x200), 0x100));
        const std::string shown(reinterpret_cast<const char*>(nacp.data() + 0x3060),
                                strnlen(reinterpret_cast<const char*>(nacp.data() + 0x3060), 0x10));
        if (title.compare(0, 20, "NFS Most Wanted 2012") || author != "SantiBros") {
            error = "the downloaded .nro is not this port (" + title + " by " + author + ")";
            break;
        }
        if (shown != version) {
            error = "the downloaded .nro is version " + shown + ", not " + version;
            break;
        }
        ok = true;
    } while (false);
    std::fclose(f);
    return ok;
}

}  // namespace game::update
