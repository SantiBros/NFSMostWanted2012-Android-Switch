#pragma once
// OpenGL ES 2.0 on deko3d (0.4.0), the Switch's own graphics API: the game's
// GL calls (through src/hle/gles.cpp's wrappers, on the GL thread) and the
// port's own (overlay, anti-aliasing) answered without Mesa's driver in
// between, for much less work on the CPU per draw. Textures, buffers,
// framebuffers, programs and the draw state are kept as GLES has them and
// turned into deko3d's images, memory, command lists and state at each draw.
// The game's GLSL ES is rewritten for deko3d (gfx/dk_glsl.cpp) and compiled on
// the console by libuam, deko3d's shader compiler; the compiled programs are
// kept in a cache file between runs. Adapted from the GL layer of the
// Spider-Man 2 port (SantiBros/SpiderMan2-2004-NX, gl/dk_gl.cpp, MIT).
// Switch only. One thread at a time (the GL thread).
#include <cstdint>
#include <string>

namespace dkgles {

// The device, its queue and the window's swapchain at w x h; false and why
// when deko3d can't start (OpenGL is used then).
bool Init(int w, int h, std::string& why);
// The GL functions by name, for gl_proc; a logging no-op for anything else.
void* GetProcAddress(const char* name);
// The window's framebuffer (0) onto the screen.
void SwapBuffers();
void SwapInterval(int blanks);
// Docked / handheld: the window at its new size (everything waits for the GPU).
bool Resize(int w, int h);
// Where the compiled programs are kept between runs; before the first program.
void SetShaderCache(const std::string& path);
// The GPU reported an error: nothing more goes to it.
bool Failed();
// One line for log.txt's perf lines: memory, draws and programs (any thread;
// the figures are approximate there).
std::string Stats();
void Shutdown();

}  // namespace dkgles
