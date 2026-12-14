#include "gfx/dk_glsl.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <set>

namespace dkglsl {

namespace {

// GL's type enums (GLES2/gl2.h)
constexpr uint32_t kFloat = 0x1406, kVec2 = 0x8B50, kVec3 = 0x8B51, kVec4 = 0x8B52, kInt = 0x1404, kIvec2 = 0x8B53,
                   kIvec3 = 0x8B54, kIvec4 = 0x8B55, kBool = 0x8B56, kBvec2 = 0x8B57, kBvec3 = 0x8B58, kBvec4 = 0x8B59,
                   kMat2 = 0x8B5A, kMat3 = 0x8B5B, kMat4 = 0x8B5C, kSampler2D = 0x8B5E, kSamplerCube = 0x8B60;
constexpr uint32_t kTexture2D = 0x0DE1, kTextureCube = 0x8513;

struct TypeInfo {
    const char* name;
    uint32_t gl;
    int comps, columns;
    uint32_t align, size;  // std140, one element
    bool integer;
};
const TypeInfo kTypes[] = {
    {"float", kFloat, 1, 1, 4, 4, false},   {"vec2", kVec2, 2, 1, 8, 8, false},     {"vec3", kVec3, 3, 1, 16, 12, false},
    {"vec4", kVec4, 4, 1, 16, 16, false},   {"int", kInt, 1, 1, 4, 4, true},        {"ivec2", kIvec2, 2, 1, 8, 8, true},
    {"ivec3", kIvec3, 3, 1, 16, 12, true},  {"ivec4", kIvec4, 4, 1, 16, 16, true},  {"bool", kBool, 1, 1, 4, 4, true},
    {"bvec2", kBvec2, 2, 1, 8, 8, true},    {"bvec3", kBvec3, 3, 1, 16, 12, true},  {"bvec4", kBvec4, 4, 1, 16, 16, true},
    {"mat2", kMat2, 4, 2, 16, 32, false},   {"mat3", kMat3, 9, 3, 16, 48, false},   {"mat4", kMat4, 16, 4, 16, 64, false},
};
const TypeInfo* FindType(const std::string& t) {
    for (const TypeInfo& i : kTypes)
        if (t == i.name) return &i;
    return nullptr;
}
bool IsPrecision(const std::string& w) { return w == "highp" || w == "mediump" || w == "lowp"; }
bool IsQualifier(const std::string& w) { return IsPrecision(w) || w == "invariant" || w == "flat" || w == "smooth"; }

bool IdentStart(char c) { return std::isalpha(uint8_t(c)) || c == '_'; }
bool IdentChar(char c) { return std::isalnum(uint8_t(c)) || c == '_'; }

// /* */ comments made spaces (their line breaks kept), so lines stay lines
std::string StripBlockComments(const std::string& s) {
    std::string out = s;
    for (size_t i = 0; i + 1 < out.size(); i++) {
        if (out[i] == '/' && out[i + 1] == '/') {
            while (i < out.size() && out[i] != '\n') i++;
            continue;
        }
        if (out[i] == '/' && out[i + 1] == '*') {
            size_t j = i;
            for (; j < out.size(); j++) {
                if (j > i + 1 && out[j - 1] == '*' && out[j] == '/') break;
                if (out[j] != '\n') out[j] = ' ';
            }
            if (j < out.size()) out[j] = ' ';
            i = j;
        }
    }
    return out;
}

// a line in words and single characters, the // comment left out
std::vector<std::string> Tokens(const std::string& line) {
    std::vector<std::string> t;
    size_t i = 0, n = line.size();
    while (i < n) {
        const char c = line[i];
        if (c == '/' && i + 1 < n && line[i + 1] == '/') break;
        if (std::isspace(uint8_t(c))) {
            i++;
            continue;
        }
        if (IdentChar(c) || c == '.') {
            size_t j = i;
            while (j < n && (IdentChar(line[j]) || line[j] == '.')) j++;
            t.push_back(line.substr(i, j - i));
            i = j;
            continue;
        }
        t.push_back(std::string(1, c));
        i++;
    }
    return t;
}

std::vector<std::string> Lines(const std::string& s) {
    std::vector<std::string> out;
    size_t at = 0;
    for (;;) {
        const size_t e = s.find('\n', at);
        if (e == std::string::npos) {
            out.push_back(s.substr(at));
            break;
        }
        out.push_back(s.substr(at, e - at));
        at = e + 1;
    }
    return out;
}

// Whole identifiers replaced outside comments; gl_FragData[0] counts as one.
std::string ReplaceIdents(const std::string& s, const std::map<std::string, std::string>& map, bool& used_frag) {
    std::string out;
    out.reserve(s.size() + 64);
    size_t i = 0, n = s.size();
    while (i < n) {
        if (s[i] == '/' && i + 1 < n && s[i + 1] == '/') {
            while (i < n && s[i] != '\n') out += s[i++];
            continue;
        }
        if (IdentStart(s[i]) && (i == 0 || !IdentChar(s[i - 1]))) {
            size_t j = i;
            while (j < n && IdentChar(s[j])) j++;
            const std::string w = s.substr(i, j - i);
            if (w == "gl_FragData") {
                size_t k = j;
                while (k < n && std::isspace(uint8_t(s[k]))) k++;
                if (k < n && s[k] == '[') {
                    size_t e = s.find(']', k);
                    if (e != std::string::npos) {
                        std::string idx = s.substr(k + 1, e - k - 1);
                        idx.erase(std::remove_if(idx.begin(), idx.end(), [](char c) { return std::isspace(uint8_t(c)); }),
                                  idx.end());
                        if (idx == "0") {
                            out += "dk_FragColor";
                            used_frag = true;
                            i = e + 1;
                            continue;
                        }
                    }
                }
            }
            auto it = map.find(w);
            if (it != map.end()) {
                out += it->second;
                if (w == "gl_FragColor") used_frag = true;
            } else {
                out += w;
            }
            i = j;
            continue;
        }
        out += s[i++];
    }
    return out;
}

const std::map<std::string, std::string>& Renames() {
    static const std::map<std::string, std::string> m = {
        {"texture2D", "texture"},
        {"texture2DProj", "textureProj"},
        {"texture2DLod", "textureLod"},
        {"texture2DProjLod", "textureProjLod"},
        {"textureCube", "texture"},
        {"textureCubeLod", "textureLod"},
        {"texture2DLodEXT", "textureLod"},
        {"texture2DProjLodEXT", "textureProjLod"},
        {"textureCubeLodEXT", "textureLod"},
        {"texture2DGradEXT", "textureGrad"},
        {"texture2DProjGradEXT", "textureProjGrad"},
        {"textureCubeGradEXT", "textureGrad"},
        {"gl_FragColor", "dk_FragColor"},
    };
    return m;
}

// "name [ N ]": the array size (1 when not an array), 0 when it can't be read
int ArraySize(const std::vector<std::string>& t, size_t at, const std::map<std::string, int>& defines) {
    if (at >= t.size() || t[at] != "[") return 1;
    if (at + 2 >= t.size() || t[at + 2] != "]") return 0;
    const std::string& v = t[at + 1];
    if (!v.empty() && std::isdigit(uint8_t(v[0]))) return std::atoi(v.c_str());
    auto it = defines.find(v);
    return it != defines.end() ? it->second : 0;
}

struct Decl {
    enum Kind { kNone, kAttribute, kVarying, kUniform } kind = kNone;
    std::string type, name;
    int count = 1;
    std::vector<std::string> qualifiers;  // precision and the like, before the type
};

// A top-level declaration line: [qualifiers] storage [qualifiers] type name [N] ;
bool ParseDecl(const std::vector<std::string>& t, const std::map<std::string, int>& defines, Decl& d, std::string& err) {
    size_t k = 0;
    std::vector<std::string> quals;
    while (k < t.size() && IsQualifier(t[k])) quals.push_back(t[k++]);
    if (k >= t.size()) return false;
    if (t[k] == "attribute") d.kind = Decl::kAttribute;
    else if (t[k] == "varying") d.kind = Decl::kVarying;
    else if (t[k] == "uniform") d.kind = Decl::kUniform;
    else return false;
    k++;
    while (k < t.size() && IsQualifier(t[k])) quals.push_back(t[k++]);
    if (k + 1 >= t.size()) {
        err = "a declaration it could not read";
        return true;
    }
    d.type = t[k];
    d.name = t[k + 1];
    d.qualifiers = quals;
    d.count = ArraySize(t, k + 2, defines);
    const size_t after = k + 2 + (d.count != 1 || (k + 2 < t.size() && t[k + 2] == "[") ? 3 : 0);
    if (d.count <= 0) err = "an array size it could not read (" + d.name + ")";
    else if (after >= t.size() || t[after] != ";") err = "more than one name on a declaration line (" + d.name + ")";
    else if (after + 1 != t.size()) err = "more than one statement on a declaration line (" + d.name + ")";
    return true;
}

int Slots(const std::string& type) {
    if (type == "mat2") return 2;
    if (type == "mat3") return 3;
    if (type == "mat4") return 4;
    return 1;
}

struct Stage {
    std::vector<std::string> lines;  // the body, declarations taken out or rewritten
    std::vector<Decl> decls;
    std::vector<size_t> decl_line;   // where each declaration was
    std::map<std::string, int> defines;
};

// One top-level statement a line: some shaders come as one long line (or with
// \r line ends), and declarations are read line by line. A ';' at brace depth
// 0 outside a preprocessor line ends the line there.
std::string OneStatementALine(const std::string& src) {
    std::string in;
    in.reserve(src.size());
    for (size_t i = 0; i < src.size(); i++) {
        if (src[i] == '\r') {
            if (i + 1 < src.size() && src[i + 1] == '\n') continue;
            in += '\n';
        } else {
            in += src[i];
        }
    }
    in = StripBlockComments(in);
    std::string out;
    out.reserve(in.size() + 256);
    int depth = 0;
    bool line_start = true, directive = false, comment = false;
    for (size_t i = 0; i < in.size(); i++) {
        const char c = in[i];
        if (c == '\n') {
            out += c;
            line_start = true;
            directive = comment = false;
            continue;
        }
        if (line_start && !std::isspace(uint8_t(c))) {
            line_start = false;
            directive = c == '#';
        }
        if (!directive && !comment && c == '/' && i + 1 < in.size() && in[i + 1] == '/') comment = true;
        out += c;
        if (directive || comment) continue;
        if (c == '{') depth++;
        if (c == '}') depth--;
        if (c == ';' && depth == 0) {
            out += '\n';
            line_start = true;
        }
    }
    return out;
}

Stage Scan(const std::string& src, std::string& err) {
    Stage s;
    s.lines = Lines(OneStatementALine(src));
    int depth = 0;
    for (size_t i = 0; i < s.lines.size(); i++) {
        std::vector<std::string> t = Tokens(s.lines[i]);
        const int start_depth = depth;
        for (const std::string& w : t) {
            if (w == "{") depth++;
            if (w == "}") depth--;
        }
        if (t.empty()) continue;
        if (t[0] == "#") {
            if (t.size() > 1 && (t[1] == "version" || t[1] == "extension")) s.lines[i] = "";
            else if (t.size() > 3 && t[1] == "define" && std::isdigit(uint8_t(t[3][0])) && t.size() == 4)
                s.defines[t[2]] = std::atoi(t[3].c_str());
            continue;
        }
        if (start_depth != 0) continue;
        Decl d;
        std::string e;
        if (ParseDecl(t, s.defines, d, e)) {
            if (!e.empty() && err.empty()) err = e;
            s.decls.push_back(d);
            s.decl_line.push_back(i);
        }
    }
    return s;
}

std::string Join(const std::vector<std::string>& lines) {
    std::string out;
    for (size_t i = 0; i < lines.size(); i++) {
        out += lines[i];
        if (i + 1 < lines.size()) out += '\n';
    }
    return out;
}

std::string QualText(const Decl& d) {
    std::string q;
    for (const std::string& w : d.qualifiers) q += w + " ";
    return q;
}

std::string ArrayText(const Decl& d) { return d.count > 1 ? "[" + std::to_string(d.count) + "]" : ""; }

}  // namespace

Program Rewrite(const std::string& vs_src, const std::string& fs_src, const std::map<std::string, int>& bound) {
    Program p;
    Stage vs = Scan(vs_src, p.error), fs = Scan(fs_src, p.error);
    if (!p.error.empty()) return p;

    // ---- attributes: glBindAttribLocation's first, then the lowest free ones
    {
        uint32_t used = 0;
        for (size_t i = 0; i < vs.decls.size(); i++) {
            const Decl& d = vs.decls[i];
            if (d.kind != Decl::kAttribute) continue;
            const TypeInfo* ti = FindType(d.type);
            if (!ti) {
                p.error = "an attribute of a type it doesn't know: " + d.type;
                return p;
            }
            Attrib a{d.name, ti->gl, -1, Slots(d.type)};
            auto it = bound.find(d.name);
            if (it != bound.end() && it->second >= 0 && it->second + a.slots <= kMaxAttribs) {
                a.location = it->second;
                for (int s = 0; s < a.slots; s++) used |= 1u << (a.location + s);
            }
            p.attribs.push_back(a);
        }
        for (Attrib& a : p.attribs) {
            if (a.location >= 0) continue;
            for (int l = 0; l + a.slots <= kMaxAttribs; l++) {
                bool free = true;
                for (int s = 0; s < a.slots; s++) free = free && !(used >> (l + s) & 1);
                if (!free) continue;
                a.location = l;
                for (int s = 0; s < a.slots; s++) used |= 1u << (l + s);
                break;
            }
            if (a.location < 0) {
                p.error = "more attributes than the GPU has";
                return p;
            }
        }
        size_t ai = 0;
        for (size_t i = 0; i < vs.decls.size(); i++) {
            const Decl& d = vs.decls[i];
            if (d.kind != Decl::kAttribute) continue;
            vs.lines[vs.decl_line[i]] = "layout(location = " + std::to_string(p.attribs[ai++].location) + ") in " +
                                        QualText(d) + d.type + " " + d.name + ArrayText(d) + ";";
        }
    }

    // ---- varyings: locations by name, the vertex shader's order first
    {
        std::map<std::string, int> at;
        int next = 0;
        auto place = [&](const Decl& d) {
            if (at.count(d.name)) return;
            at[d.name] = next;
            next += Slots(d.type) * std::max(d.count, 1);
        };
        for (const Decl& d : vs.decls)
            if (d.kind == Decl::kVarying) place(d);
        for (const Decl& d : fs.decls)
            if (d.kind == Decl::kVarying) place(d);
        for (Stage* st : {&vs, &fs}) {
            const char* dir = st == &vs ? "out" : "in";
            for (size_t i = 0; i < st->decls.size(); i++) {
                const Decl& d = st->decls[i];
                if (d.kind != Decl::kVarying) continue;
                st->lines[st->decl_line[i]] = "layout(location = " + std::to_string(at[d.name]) + ") " + dir + " " +
                                              QualText(d) + d.type + " " + d.name + ArrayText(d) + ";";
            }
        }
    }

    // ---- uniforms: samplers get bindings, the rest go into the block
    std::string block;
    {
        std::map<std::string, size_t> index;  // name -> p.uniforms
        int location = 0, binding = 0;
        uint32_t off = 0;
        for (Stage* st : {&vs, &fs}) {
            for (size_t i = 0; i < st->decls.size(); i++) {
                const Decl& d = st->decls[i];
                if (d.kind != Decl::kUniform) continue;
                std::string& line = st->lines[st->decl_line[i]];
                const bool sampler = d.type == "sampler2D" || d.type == "samplerCube";
                auto known = index.find(d.name);
                if (known != index.end()) {
                    const Uniform& u = p.uniforms[known->second];
                    if (u.count != d.count) {
                        p.error = "a uniform declared twice, differently: " + d.name;
                        return p;
                    }
                    if (sampler) {
                        line = "layout(binding = " + std::to_string(u.sampler) + ") uniform " + QualText(d) + d.type + " " +
                               d.name + ";";
                        if (st == &vs) p.vs_samplers = true;
                    } else {
                        line = "";
                    }
                    continue;
                }
                Uniform u;
                u.name = d.name;
                u.count = d.count;
                u.location = location;
                location += d.count;
                if (sampler) {
                    if (d.count != 1) {
                        p.error = "an array of samplers: " + d.name;
                        return p;
                    }
                    u.gl_type = d.type == "sampler2D" ? kSampler2D : kSamplerCube;
                    u.comps = 1;
                    u.integer = true;
                    u.sampler = binding++;
                    p.samplers.push_back(d.type == "sampler2D" ? kTexture2D : kTextureCube);
                    if (st == &vs) p.vs_samplers = true;
                    line = "layout(binding = " + std::to_string(u.sampler) + ") uniform " + QualText(d) + d.type + " " +
                           d.name + ";";
                } else {
                    const TypeInfo* ti = FindType(d.type);
                    if (!ti) {
                        p.error = "a uniform of a type it doesn't know: " + d.type + " " + d.name;
                        return p;
                    }
                    u.gl_type = ti->gl;
                    u.comps = ti->comps;
                    u.columns = ti->columns;
                    u.integer = ti->integer;
                    // std140: an array's elements (and a matrix's columns) are 16 bytes apart at least
                    const bool array = d.count > 1;
                    const uint32_t align = array ? std::max<uint32_t>(ti->align, 16) : ti->align;
                    u.stride = array ? (ti->size + 15) / 16 * 16 : ti->size;
                    off = (off + align - 1) / align * align;
                    u.offset = off;
                    off += array ? u.stride * uint32_t(d.count) : ti->size;
                    block += std::string("    ") + d.type + " " + d.name + ArrayText(d) + ";\n";
                    line = "";
                }
                index[d.name] = p.uniforms.size();
                p.uniforms.push_back(u);
            }
        }
        if (!block.empty()) {
            p.block_size = (off + 15) / 16 * 16;
            block = "layout(std140, binding = " + std::to_string(kLooseBinding) + ") uniform DkUniforms {\n" + block + "};\n";
        }
    }

    bool frag_vs = false, frag_fs = false;
    const std::string vs_body = ReplaceIdents(Join(vs.lines), Renames(), frag_vs);
    const std::string fs_body = ReplaceIdents(Join(fs.lines), Renames(), frag_fs);
    p.vs = "#version 450 core\n" + block + vs_body;
    p.fs = "#version 450 core\n" + std::string(frag_fs ? "layout(location = 0) out vec4 dk_FragColor;\n" : "") + block +
           fs_body;
    return p;
}

}  // namespace dkglsl
