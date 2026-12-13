// The language of the port's own pages and notices (0.4.0): Spanish when the
// game's text is Spanish (its Options > Settings > Language, kept by the game
// in save/settings/locale), English otherwise.
#pragma once

namespace game::lang {

bool spanish();
// The text for the current language.
inline const char* tr(const char* en, const char* es) { return spanish() ? es : en; }

}  // namespace game::lang
