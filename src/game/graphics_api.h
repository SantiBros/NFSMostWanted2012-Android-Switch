// The graphics API the port draws with (0.4.0): deko3d, the Switch's own, or
// OpenGL through Mesa, the backup (platform::gl_choose / gl_init).
//
// deko3d is the default. OpenGL is used instead:
//  - for one start, when ZL is held while the port starts;
//  - when deko3d does not start (gl_init falls back at once);
//  - from the next start on, when a start on deko3d stopped before the game had
//    drawn for half a minute (a crash, a freeze, closed from HOME): a check file
//    in cache/ is written before deko3d starts and removed after that half
//    minute; found at a start, settings.ini gets deko3d_failed=yes;
//  - from the next start on, after deko3d reported a GPU error (the port then
//    says so and closes: nothing more can be drawn).
// Choosing deko3d again in the debug menu (GRAPHICS > Graphics API) clears
// deko3d_failed.
#pragma once

namespace game::graphics_api {

// Before platform::gl_init.
void choose();
// After platform::gl_init: the start check begins when deko3d runs.
void started();
// Once per frame on the main thread; game_drawing: the game is past its splash.
void frame(bool game_drawing);

}  // namespace game::graphics_api
