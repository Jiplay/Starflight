// The church's save tune plays to its end.
//
// The priest's save (ov3 0x02159D94) asks for tune 60 (ME_011) in place of
// the church's music, saves once it plays, and stops it as soon as the save
// is done: on the DS the save is the longer of the two, here it takes a few
// frames (Dq9BackupRead/Write, close_guard.cpp). So the priest goes on at
// once, but the stop waits until the last note is over. The tune never ends
// by itself: its first track loops on a rest. The music then comes back the
// game's own way (0x0209C850, state 3).
#include "io.h"
#include "title_hooks.h"

namespace {

// The music object: +0xCE s16 = the tune asked for (-1 none), +0xC9 u8 = its
// state, 3 = playing.
constexpr uint32_t kMusic = 0x02109BF4u;
constexpr uint32_t kTune = 0xCEu;
constexpr uint32_t kTuneState = 0xC9u;
constexpr uint32_t kSaveTune = 60u;
constexpr uint32_t kTunePlaying = 3u;

// The last note ends 5.38 s in (322 frames); the rest is its release.
constexpr uint64_t kTuneFrames = 340u;

bool g_playing = false;    // the save tune was playing the last frame
bool g_stop_held = false;  // the game asked to stop it
uint64_t g_started = 0;

// Follows the tune; true while it still has notes to play.
bool TuneUnfinished() {
    if (bus_read_u16(kMusic + kTune) != kSaveTune ||
        bus_read_u8(kMusic + kTuneState) != kTunePlaying) {
        g_playing = g_stop_held = false;
        return false;
    }
    const uint64_t now = nds_event_counts().vblank9;
    // A savestate can take the count back.
    if (!g_playing || now < g_started) g_started = now;
    g_playing = true;
    return now - g_started < kTuneFrames;
}

}  // namespace

// ov3 0x0215A134, the priest's `bl 0x0209C80C` (stop the tune) once saved.
// True: skip it, the tune is stopped later.
NDS_TITLE_HOOK bool Dq9SaveTuneStop() {
    if (!TuneUnfinished()) return false;
    g_stop_held = true;
    return true;
}

// The entry of 0x0209C850, the music object's step, every field pass (r0 =
// the object). True: go to 0x0209C80C (same r0) instead, the held stop.
NDS_TITLE_HOOK bool Dq9SaveTuneStep() {
    if (TuneUnfinished() || !g_stop_held) return false;
    g_stop_held = false;
    return true;
}
