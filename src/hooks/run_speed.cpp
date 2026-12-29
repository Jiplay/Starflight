// Run speed (Options > Multipliers, [title] run_speed in settings.toml, 1x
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
// game's own speed.
//
// In multiplayer the host's value applies to everyone (battle_multipliers.h).
// Each machine is sent where the other players are (0x021941FC), walks their
// characters on by itself with the same function, pulls them towards the
// place sent (0x020332BC) and puts them there when over 4096 away. So their
// steps are scaled here too, or they would trail behind and jump.
//
// The Starflight Express takes its steps through the same function. It goes
// twice as fast while R, its whistle and smoke, is held, whatever the run
// speed is. Its carriages are pulled along at a fixed distance (0x020ADDB4).
//
// The game blows the smoke for 90 VBlanks a press, however long the button is
// down. Here it lasts as long as the button: a burst for a tap, a stream while
// it is held. The effect (ev999993320) is made to run on: it lets out a
// particle every few VBlanks, all alike, until its time is past its end, and
// those already out fade by themselves.
//
// The whistle that comes with it is one recording of 2.5 seconds with no loop
// (wave 71 of the sound effects' archive 107). It is rewritten in memory to
// loop (train_whistle.h) before it first plays, and the sound is faded out with
// the game's own function when the smoke ends.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "battle_multipliers.h"
#include "dq9_scene.h"
#include "title_hooks.h"
#include "title_settings.h"
#include "run_speed.h"
#include "train_whistle.h"

namespace {

constexpr const char* kChoices[] = {"1x", "1.5x", "2x", "2.5x", "3x"};
constexpr int kValues[] = {100, 150, 200, 250, 300};
constexpr size_t kChoiceCount = sizeof(kChoices) / sizeof(kChoices[0]);
static_assert(kChoiceCount == sizeof(kValues) / sizeof(kValues[0]), "choices");

constexpr NdsTitleSetting kRunSpeed = {
    "run_speed", "Run speed",
    "How fast the party runs.",
    100, 300, 1, kChoices, kChoiceCount, kValues, 100};

const int kRunSpeedId = nds_title_setting_register(&kRunSpeed);

constexpr uint32_t kComm = 0x020FEFECu;   // nonzero while multiplayer is on
constexpr uint32_t kGame = 0x020F33D8u;
constexpr uint32_t kActors = kGame + 8u;  // the actors by id
constexpr uint32_t kOwnId = kGame + 0x397Cu;  // u8, the player's own actor
constexpr uint32_t kActorId = 4u;         // actor+: s16
constexpr uint32_t kLeader = 0x1CAu;      // actor+: s8, the player it belongs to
constexpr uint32_t kControl = 0x252u;     // hero+: u8, the player moves it
constexpr uint32_t kPartySlots = 4u;      // ids 0..3
constexpr uint32_t kGuest = 206u;         // a story guest walking along
// Two halves of this are still within the walls' reach (2048), for a frame
// that took long.
constexpr int32_t kMaxStep = 4000;

constexpr uint32_t kTrain = kActors + 4u * 202u;  // the Starflight Express
constexpr uint32_t kTrainState = 0x13Cu;   // train+: 0 = in flight, else landing
constexpr uint32_t kTrainControl = 0x19Cu; // train+: u8, the player steers it
constexpr uint32_t kFieldTasks = 14076u;   // field+: the queue, its head first
constexpr uint32_t kPadHeld = 0x02114E30u;
constexpr uint16_t kPadR = 0x100u;
constexpr uint32_t kTrainBoost = 2u;

// The train's smoke (0x021D82FC, stepped by 0x020DA32C).
constexpr uint32_t kSmokeFlags = 13u;    // u8
constexpr uint8_t kSmokeOn = 0x10u;      // blowing: set by a press of R
constexpr uint32_t kSmokeSteps = 15u;    // u8, since the press; over at 0x55
constexpr uint32_t kSmokeStarted = 16u;  // u8, the effect was (re)started
constexpr uint32_t kEffectSlot = 12u;    // effects+: the first one, the smoke
constexpr uint32_t kEffectTime = 4u, kEffectEnd = 8u;  // VBlanks
constexpr uint8_t kSmokeHeldSteps = 0x40u;
constexpr uint8_t kShortestBurst = 6u;

// The whistle: sequence 1 of the archive loaded for the train, bank 160.
constexpr uint32_t kSound = 0x02108760u;     // its player, with a handle
constexpr uint32_t kSoundFiles = 0x88u;      // sound+: the files' addresses
constexpr uint32_t kSoundInfo = 0x90u;       // sound+: the SDAT's INFO block
constexpr uint32_t kWhistleBank = 160u;
constexpr uint32_t kWhistleWave = 71u;
constexpr uint32_t kSoundReturn = 0x020DA750u;  // after the game's play call
constexpr uint32_t kWhistleFade = 12u;
// The wave's header: u8 format, u8 loops, u16 rate, then a u16 timer, u16 loop
// start and u32 length, in words.
constexpr uint32_t kWaveFormatRate = 0x7FD80002u;  // ADPCM, 32728 Hz
constexpr uint32_t kWaveLoops = 0x100u;
constexpr uint32_t kWaveStart = 1u, kWaveLength = 0x2869u;

// `actor` walks for a player, not for a script.
bool PlayerWalks(uint32_t actor) {
    if (dq9::FieldCutscene()) return false;
    const uint32_t own = bus_read_u8(kOwnId);
    if (own >= kPartySlots) return false;
    // Another player's: only their machine knows whether they have control.
    if (bus_read_u32(kComm) != 0 && bus_read_u8(actor + kLeader) != own)
        return true;
    const uint32_t hero = bus_read_u32(kActors + 4u * own);
    return hero != 0 && bus_read_u8(hero + kControl) != 0;
}

// The player flies the train with R held: the game's own conditions for the
// whistle (0x020ADA08), but for as long as the button is down.
bool TrainWhistles(uint32_t train) {
    if (!(bus_read_u16(kPadHeld) & kPadR)) return false;
    if (bus_read_u32(train + kTrainState) != 0 ||
        bus_read_u8(train + kTrainControl) == 0)
        return false;
    const uint32_t field = dq9::FieldLoaded() ? dq9::FieldObject() : 0;
    const uint32_t tasks = field ? bus_read_u32(field + kFieldTasks) : 0;
    return tasks != 0 && bus_read_u32(tasks) == 0;
}

bool InRam(uint32_t address) {
    return address >= 0x02000000u && address < 0x02400000u;
}

// The whistle's wave in memory, or 0 when it is not the one expected.
uint32_t WhistleWave() {
    const uint32_t files = bus_read_u32(kSound + kSoundFiles);
    const uint32_t info = bus_read_u32(kSound + kSoundInfo);
    if (!InRam(files) || !InRam(info)) return 0;
    const uint32_t banks = bus_read_u32(info + 16u);
    if (!banks || bus_read_u32(info + banks) <= kWhistleBank) return 0;
    const uint32_t entry = bus_read_u32(info + banks + 4u + 4u * kWhistleBank);
    if (!entry) return 0;
    const uint32_t file = bus_read_u32(info + entry);
    if (file >= bus_read_u32(files + 8u)) return 0;
    const uint32_t bank = bus_read_u32(files + 16u * file + 20u);
    if (!InRam(bank)) return 0;
    const uint32_t waves = bus_read_u32(bank + 24u);
    if (!InRam(waves) || bus_read_u32(waves + 56u) <= kWhistleWave) return 0;
    uint32_t wave = bus_read_u32(waves + 60u + 4u * kWhistleWave);
    if (wave && wave < 0x02000000u) wave += waves;
    if (!InRam(wave) ||
        (bus_read_u32(wave) & ~kWaveLoops) != kWaveFormatRate)
        return 0;
    const uint32_t start = bus_read_u16(wave + 6u);
    const uint32_t length = bus_read_u32(wave + 8u);
    const bool plain = start == kWaveStart && length == kWaveLength;
    const bool looped = start == dq9::whistle::kLoopStart &&
                        length == dq9::whistle::kLoopLength;
    return plain || looped ? wave : 0;
}

// Makes the whistle in memory loop, once: the copy goes when the party leaves
// the sky, and nothing else plays this wave.
void LoopWhistle() {
    const uint32_t wave = WhistleWave();
    if (!wave) {
        static bool told = false;
        if (!told) std::fprintf(stderr, "[train] whistle's wave not found\n");
        told = true;
        return;
    }
    if (bus_read_u32(wave) & kWaveLoops) return;
    std::vector<uint8_t> data(4u * (kWaveStart + kWaveLength));
    const uint32_t from = wave + 12u;
    for (uint32_t i = 0; i < data.size(); ++i) data[i] = bus_read_u8(from + i);
    if (!dq9::whistle::Sustain(&data)) return;
    for (uint32_t i = 0; i < data.size(); ++i) bus_write_u8(from + i, data[i]);
    bus_write_u32(wave, kWaveFormatRate | kWaveLoops);
    bus_write_u16(wave + 6u, static_cast<uint16_t>(dq9::whistle::kLoopStart));
    bus_write_u32(wave + 8u, dq9::whistle::kLoopLength);
}

}  // namespace

int dq9::RunSpeedSetting() { return nds_title_setting_value(kRunSpeedId); }

int dq9::RunSpeedInUse() {
    // The host's last word, kept while its messages do not get through.
    static int host = 100;
    if (!VisitingAnotherWorld()) {
        host = 100;
        return RunSpeedSetting();
    }
    const int value = HostRunSpeed();
    if (value >= 0) host = value;
    return host;
}

// Before `mov r4, r0` at 0x02033630 (r0 = the frame's distance, r8 = actor).
NDS_TITLE_HOOK void Dq9RunSpeed(uint32_t* distance, uint32_t* actor) {
    if (*actor == bus_read_u32(kTrain)) {
        if (static_cast<int32_t>(*distance) > 0 && TrainWhistles(*actor))
            *distance *= kTrainBoost;
        return;
    }
    const uint32_t id = bus_read_u16(*actor + kActorId);
    if (id >= kPartySlots && id != kGuest) return;
    const int percent = dq9::RunSpeedInUse();
    if (percent == 100) return;
    const int32_t step = static_cast<int32_t>(*distance);
    if (step <= 0 || !PlayerWalks(*actor)) return;
    const int32_t limit = step > kMaxStep ? step : kMaxStep;
    const int64_t scaled = static_cast<int64_t>(step) * percent / 100;
    *distance = static_cast<uint32_t>(scaled > limit ? limit : scaled);
}

// Before the smoke's step at 0x020DA660 (r7 = smoke, r4 = effects, r5 = train).
// True: on to the call set up in r0-r2 and lr, which stops the whistle and
// comes back to the end of the step.
NDS_TITLE_HOOK bool Dq9TrainSmoke(uint32_t* smoke, uint32_t* effects,
                                  uint32_t* train, uint32_t* r0, uint32_t* r1,
                                  uint32_t* r2, uint32_t* lr) {
    const uint32_t at = *smoke;
    const uint8_t flags = bus_read_u8(at + kSmokeFlags);
    const uint8_t steps = bus_read_u8(at + kSmokeSteps);
    const bool started = bus_read_u8(at + kSmokeStarted) != 0;
    const bool held = TrainWhistles(*train);
    if (!(flags & kSmokeOn)) {
        // R was already down when the player got the train.
        if (held && !started && steps == 0) {
            bus_write_u8(at + kSmokeFlags, flags | kSmokeOn);
            LoopWhistle();
        }
        return false;
    }
    if (!started) {  // the game starts the smoke and the whistle in this step
        LoopWhistle();
        return false;
    }
    if (held) {
        const uint32_t effect = bus_read_u32(*effects + kEffectSlot);
        if (effect) bus_write_u32(effect + kEffectTime, 1u);
        if (steps > kSmokeHeldSteps)
            bus_write_u8(at + kSmokeSteps, kSmokeHeldSteps);
        return false;
    }
    if (steps < kShortestBurst) return false;
    const uint32_t effect = bus_read_u32(*effects + kEffectSlot);
    if (effect)
        bus_write_u32(effect + kEffectTime,
                      bus_read_u32(effect + kEffectEnd) + 1u);
    // Ready for the next press. The code returned to adds 1 to `started`.
    bus_write_u8(at + kSmokeFlags, flags & ~kSmokeOn);
    bus_write_u8(at + kSmokeSteps, 0u);
    bus_write_u8(at + kSmokeStarted, 0xFFu);
    *r0 = kSound;
    *r1 = 0u;
    *r2 = kWhistleFade;
    *lr = kSoundReturn;
    return true;
}
