// Walk speed (Options > Multipliers, [title] walk_speed in settings.toml, 1x
// by default): how far the player and the party that follows them go in a
// frame on the map. Values are hundredths (100 = 1x).
//
// Every actor walks through 0x0203349C(actor): its speed (+0xB2, eased towards
// +0xB4) times the frame's VBlanks is the distance added to its position. The
// hook scales that distance, not the speed, which the followers and the
// scripts set again and again from the game's own values. See
// config/hooks/dq9_arm9.toml.
//
// Past 0x333 in a frame the hero's step (0x0218E210) is checked against the
// walls in two halves: at 30 images a second a half is a normal step (786) at
// 2x and 1179 at 3x, still within the walls' reach (2048). The followers' step
// is checked whole, but they go along the hero's trail: a point is left every
// 2048 or more, one a frame at most, and they take one a frame too.
//
// Only while the player has control: a script that walks the hero expects the
// game's own speed. In multiplayer it stays at 1x, as the other machines move
// this player's character at the game's speed.
#include <cstdint>

#include "dq9_scene.h"
#include "title_hooks.h"
#include "title_settings.h"

namespace {

constexpr const char* kChoices[] = {"1x", "1.5x", "2x", "2.5x", "3x"};
constexpr int kValues[] = {100, 150, 200, 250, 300};
constexpr size_t kChoiceCount = sizeof(kChoices) / sizeof(kChoices[0]);
static_assert(kChoiceCount == sizeof(kValues) / sizeof(kValues[0]), "choices");

constexpr NdsTitleSetting kWalkSpeed = {
    "walk_speed", "Walk speed",
    "How fast the party walks. Always 1x in multiplayer.",
    100, 300, 1, kChoices, kChoiceCount, kValues, 100};

const int kWalkSpeedId = nds_title_setting_register(&kWalkSpeed);

constexpr uint32_t kComm = 0x020FEFECu;   // nonzero while multiplayer is on
constexpr uint32_t kGame = 0x020F33D8u;
constexpr uint32_t kActors = kGame + 8u;  // the actors by id
constexpr uint32_t kOwnId = kGame + 0x397Cu;  // u8, the player's own actor
constexpr uint32_t kActorId = 4u;         // actor+: s16
constexpr uint32_t kControl = 0x252u;     // hero+: u8, the player moves it
constexpr uint32_t kPartySlots = 4u;      // ids 0..3
constexpr uint32_t kGuest = 206u;         // a story guest walking along
// Two halves of this are still within the walls' reach (2048), for a frame
// that took long.
constexpr int32_t kMaxStep = 4000;

bool PlayerWalks() {
    if (bus_read_u32(kComm) != 0) return false;
    const uint32_t own = bus_read_u8(kOwnId);
    if (own >= kPartySlots) return false;
    const uint32_t hero = bus_read_u32(kActors + 4u * own);
    return hero != 0 && bus_read_u8(hero + kControl) != 0 &&
           !dq9::FieldCutscene();
}

}  // namespace

// Before `mov r4, r0` at 0x02033630 (r0 = the frame's distance, r8 = actor).
NDS_TITLE_HOOK void Dq9WalkSpeed(uint32_t* distance, uint32_t* actor) {
    const int percent = nds_title_setting_value(kWalkSpeedId);
    if (percent == 100) return;
    const uint32_t id = bus_read_u16(*actor + kActorId);
    if (id >= kPartySlots && id != kGuest) return;
    const int32_t step = static_cast<int32_t>(*distance);
    if (step <= 0 || !PlayerWalks()) return;
    const int32_t limit = step > kMaxStep ? step : kMaxStep;
    const int64_t scaled = static_cast<int64_t>(step) * percent / 100;
    *distance = static_cast<uint32_t>(scaled > limit ? limit : scaled);
}
