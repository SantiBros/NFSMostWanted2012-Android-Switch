#pragma once
// The game's GLSL ES 1.00 made fit for deko3d's shader compiler (UAM, GLSL 4.50).
// UAM compiles each stage on its own, with no linking and no GL around it, so
// what a GLES driver works out when a program links is written into the text:
// - the version becomes 4.50: attribute/varying become in/out with locations
//   (attributes at glBindAttribLocation's or the next free one, varyings by
//   name so both stages meet), texture2D/textureCube become texture, and
//   gl_FragColor an output of our own;
// - samplers get bindings 0, 1, ... in the order they are declared (the same
//   name in both stages shares one); glUniform1i then says which texture unit
//   each binding reads;
// - every other uniform goes into one std140 block at kLooseBinding, the same
//   in both stages, which glUniform* writes into and the draw sends.
// Plain C++ with no deko3d in it: the PC test (tools/dkshaders) checks every
// program the game makes with the same code.
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace dkglsl {

constexpr int kLooseBinding = 0;  // the uniform block's binding (both stages)
constexpr int kMaxAttribs = 16;

// A uniform, as glGetUniformLocation / glUniform* / glGetActiveUniform see it.
struct Uniform {
    std::string name;
    uint32_t gl_type = 0;     // GL_FLOAT_VEC4, GL_FLOAT_MAT4, GL_SAMPLER_2D...
    int count = 1;            // array size (1: not an array)
    int location = 0;         // its first location; element i is location + i
    int comps = 4;            // floats (or ints) one element holds: vec3 3, mat4 16
    int columns = 1;          // matrices: columns (each column takes 16 bytes)
    uint32_t offset = 0;      // in the block (bytes), std140
    uint32_t stride = 16;     // between array elements (bytes)
    bool integer = false;     // int, ivecN and bool
    int sampler = -1;         // a sampler's binding (-1: not a sampler)
};

struct Attrib {
    std::string name;
    uint32_t gl_type = 0;
    int location = 0;
    int slots = 1;  // mat4: 4
};

struct Program {
    std::string vs, fs;              // the text to compile
    std::vector<Uniform> uniforms;   // in the order of their locations
    std::vector<Attrib> attribs;
    uint32_t block_size = 0;         // the uniform block's size, a multiple of 16 (0: no block)
    std::vector<uint32_t> samplers;  // by binding: GL_TEXTURE_2D or GL_TEXTURE_CUBE_MAP
    bool vs_samplers = false;        // the vertex stage samples textures
    std::string error;               // empty when it went well
};

// bound: glBindAttribLocation's names and locations for this program.
Program Rewrite(const std::string& vs, const std::string& fs, const std::map<std::string, int>& bound);

}  // namespace dkglsl
