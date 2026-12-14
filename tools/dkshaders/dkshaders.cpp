// dkshaders: every program the game links, made fit for deko3d (src/gfx/dk_glsl.cpp) and compiled with
// UAM, deko3d's shader compiler, as the Switch's deko3d renderer does on the console. Also the port's own
// overlay shaders (src/game/overlay.cpp). Built on the PC against a host libuam:
//
//   c++ -std=c++17 -O1 -Isrc -I<libuam>/source tools/dkshaders/dkshaders.cpp src/gfx/dk_glsl.cpp \
//       <libuam>/build-host/libuam.a -lpthread -o dkshaders
//   ./dkshaders <dump folder> src/game/overlay.cpp [-v]
//
// The dump folder comes from a PC session with NFSMW_DUMP_SHADERS=<folder> (shader_NNNN_<id>.glsl and
// programs.txt: "program shader shader"). It holds the game's own shaders: keep it to yourself.
// Prints each program that doesn't compile with UAM's messages; -v prints the rewritten text too.
#include <dirent.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "gfx/dk_glsl.h"
#include "libuam.h"

namespace {

std::string Read(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

bool Compile(DkStage stage, const std::string& glsl, size_t& size) {
    uam_compiler* c = uam_create_compiler(stage);
    if (!c) return false;
    const bool ok = uam_compile_dksh(c, glsl.c_str());
    size = ok ? uam_get_code_size(c) : 0;
    uam_free_compiler(c);
    return ok && size > 0;
}

// The C string literals assigned to `const char* name =` in a source file (concatenated).
std::map<std::string, std::string> Literals(const std::string& src) {
    std::map<std::string, std::string> out;
    size_t at = 0;
    while ((at = src.find("const char* ", at)) != std::string::npos) {
        at += 12;
        const size_t eq = src.find('=', at);
        // the statement's end: the first ';' outside a string literal
        size_t semi = std::string::npos;
        bool in_str = false;
        for (size_t i = at; i < src.size(); i++) {
            if (src[i] == '\\' && in_str) {
                i++;
                continue;
            }
            if (src[i] == '"') in_str = !in_str;
            if (src[i] == ';' && !in_str) {
                semi = i;
                break;
            }
        }
        if (eq == std::string::npos || semi == std::string::npos || eq > semi) continue;
        const std::string name = src.substr(at, src.find_first_of(" =", at) - at);
        std::string text;
        for (size_t i = eq; i < semi; i++) {
            if (src[i] != '"') continue;
            for (i++; i < semi && src[i] != '"'; i++) {
                if (src[i] == '\\' && i + 1 < semi) {
                    i++;
                    text += src[i] == 'n' ? '\n' : src[i];
                } else {
                    text += src[i];
                }
            }
        }
        if (text.find("void main") != std::string::npos) out[name] = text;
    }
    return out;
}

int g_programs = 0, g_failed = 0;
bool g_verbose = false;

void Check(const std::string& what, const std::string& vs, const std::string& fs) {
    g_programs++;
    dkglsl::Program p = dkglsl::Rewrite(vs, fs, {});
    size_t a = 0, b = 0;
    if (!p.error.empty()) {
        g_failed++;
        std::printf("FAIL %s: %s\n", what.c_str(), p.error.c_str());
        return;
    }
    const bool vok = Compile(DkStage_Vertex, p.vs, a), fok = Compile(DkStage_Fragment, p.fs, b);
    if (!vok || !fok) {
        g_failed++;
        std::printf("FAIL %s: the %s shader did not compile\n", what.c_str(), !vok ? "vertex" : "fragment");
    } else {
        std::printf("ok   %s: %zu + %zu bytes, %zu uniforms (block %u bytes), %zu samplers, %zu attributes\n", what.c_str(),
                    a, b, p.uniforms.size(), p.block_size, p.samplers.size(), p.attribs.size());
    }
    if (g_verbose) std::printf("---- vertex\n%s\n---- fragment\n%s\n----\n", p.vs.c_str(), p.fs.c_str());
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: dkshaders <dump folder> [overlay.cpp] [-v]\n");
        return 2;
    }
    std::string dir = argv[1], overlay;
    for (int i = 2; i < argc; i++) {
        if (!std::strcmp(argv[i], "-v")) g_verbose = true;
        else overlay = argv[i];
    }
    // the dumped shaders by their GL name (the last number in shader_NNNN_<id>.glsl; a later dump of the same
    // name wins, as glShaderSource replaces the text)
    std::map<unsigned, std::string> shaders;
    if (DIR* d = opendir(dir.c_str())) {
        std::vector<std::string> names;
        while (dirent* e = readdir(d)) names.push_back(e->d_name);
        closedir(d);
        std::sort(names.begin(), names.end());
        for (const std::string& n : names) {
            unsigned seq = 0, id = 0;
            if (std::sscanf(n.c_str(), "shader_%u_%u.glsl", &seq, &id) == 2) shaders[id] = Read(dir + "/" + n);
        }
    }
    std::ifstream progs(dir + "/programs.txt");
    std::string line;
    std::map<std::string, bool> seen;
    while (std::getline(progs, line)) {
        std::istringstream in(line);
        unsigned prog = 0, s1 = 0, s2 = 0;
        if (!(in >> prog >> s1 >> s2)) continue;
        if (!shaders.count(s1) || !shaders.count(s2)) continue;
        // which is which: the vertex shader writes gl_Position
        std::string vs = shaders[s1], fs = shaders[s2];
        if (vs.find("gl_Position") == std::string::npos) std::swap(vs, fs);
        const std::string key = vs + "\x01" + fs;
        if (seen[key]) continue;
        seen[key] = true;
        Check("program " + std::to_string(prog), vs, fs);
    }
    if (!overlay.empty()) {
        auto lit = Literals(Read(overlay));
        const char* pairs[][2] = {{"color_vs", "color_fs"}, {"vs", "text_fs"}, {"vs", "image_fs"}};
        for (auto& pr : pairs)
            if (lit.count(pr[0]) && lit.count(pr[1])) Check(std::string("overlay ") + pr[1], lit[pr[0]], lit[pr[1]]);
            else std::printf("FAIL overlay %s: not found in %s\n", pr[1], overlay.c_str()), g_failed++, g_programs++;
    }
    std::printf("%d programs, %d failed\n", g_programs, g_failed);
    return g_failed ? 1 : 0;
}
