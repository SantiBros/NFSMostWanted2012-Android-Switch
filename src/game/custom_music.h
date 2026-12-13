// The player's own songs in the races (0.4.0).
//
// MP3 and FLAC files put in the music/ folder beside the .nro
// (sd:/switch/NFSMostWanted2012/music/, subfolders too) join the game's race
// playlist: the game plays them as it plays its own tracks, one after the
// other, and the pause menu's song button shows and changes them with the
// artist and title from the file's tags (ID3 or Vorbis comments), else from
// its name ("Artist - Title.mp3").
//
// The game reads its songs from the OBB (published/sounds/music/*.mp3) and
// its playlists from published/sounds/music/playlists.sb, played by FMOD Ex
// in the game's own code, which decodes MP3 and FLAC. So the songs become
// entries of the OBB as the game sees it (game/obb_patch.cpp): new zip
// entries whose data is read from the card through the OBB cache
// (hle/file_cache.h, a file piece of the tail), and the InRace playlist gets
// a track for each. Nothing is written to the card or to the game's files.
//
// Every file is checked before it is added: an MP3 must be MPEG audio frames
// from start to end (after its ID3 tag), with no more than a little damage; a
// FLAC must have a valid stream header and first frame. A file that is not
// (another format renamed, a cut download, an empty file) is left out and
// the log says why; the game never sees it. The results are kept in
// cache/custom_music.txt so unchanged files are not read again at the next
// start.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace game::custom_music {

struct Track {
    std::string path;      // on the card
    std::string zip_name;  // the name the game knows it by in the OBB
    std::string artist, title;
    uint64_t size = 0;
    uint32_t crc = 0;      // CRC-32 of the file (the zip entry's)
    bool flac = false;
    double seconds = 0;
};

// <port folder>/music
std::string folder();

// Look for songs, check them and return the ones the game can play (at most
// kMaxTracks, in the order of their paths). Run on the OBB patch thread,
// before the game reads its playlists. Logs what it found.
constexpr size_t kMaxTracks = 500;
std::vector<Track> scan();

// The songs found by scan() (empty before it ran).
const std::vector<Track>& tracks();
// How many of them the game got (set by the OBB patch).
void set_added(int n);
int added();

// Settings: custom_music = mix (the game's songs and the player's), only (the
// player's alone, when there are any) or off.
enum Mode : int { kOff = 0, kMix, kOnly };

// The song the game started playing (MusicManager::PlayTrack), for the log
// and the achievements: true when it is one of the player's.
void install_hook();
bool playing_custom();
int custom_songs_played();  // since the start

// Checks used by scan(), also for tests: the result and, if it is not usable,
// why ("not MP3 or FLAC", "damaged after 2:13"...).
struct Check {
    bool ok = false;
    bool flac = false;
    double seconds = 0;
    std::string why;
    std::string artist, title;
};
Check check_file(const std::string& path, uint32_t* crc_out = nullptr);

}  // namespace game::custom_music
