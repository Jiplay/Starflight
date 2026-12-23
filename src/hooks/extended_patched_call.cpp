// The one instruction of the game DQ9 Extended rewrites while it runs: see
// config/hooks/dq9_arm9_ov032.toml.
#include "state.h"
#include "title_hooks.h"

namespace {

constexpr uint32_t kExtendedFn = 0x022A0E58u;  // ov32, instead of 0x0206DFC0
constexpr uint32_t kExtendedFnFirst = 0xE92D401Cu;  // push {r2, r3, r4, lr}
constexpr uint32_t kReturn = 0x0206D58Cu;

}  // namespace

// Before Extended's test of the instruction it rewrites: skips the write.
NDS_TITLE_HOOK void Dq9ExtendedKeepCode() {}

// At the call Extended redirects. Its function does what the game's does,
// except for its own quests. Only while overlay 32 is there.
NDS_TITLE_HOOK bool Dq9ExtendedPatchedCall(uint32_t* r12, uint32_t* lr) {
    if (bus_read_u32(kExtendedFn) != kExtendedFnFirst) return false;
    *r12 = kExtendedFn;
    *lr = kReturn;
    return true;
}
