// The wireless signal icon the game shows while a multiplayer session is open
// (the Rapportal). It is a sprite at the corner of the touchscreen in the
// field and of the other LCD in battle, so it ended up on the map or on the
// scaled commands. The runner shows it in the window's own corner instead
// (status_icon.h), and only while the link is less than perfect.
//
// arm9 0x02094664 draws it, called every frame by 0x02093F78: one 16x16
// 16-color sprite at (0, 0), palette 15. Its four pictures, one per signal
// level, are the last 0xA00 bytes of the engine's OBJ VRAM but for the last
// 0x800. The hook sits past WM_GetLinkLevel (0x020D4AD8), before the sprite
// is written, and always skips that.
//
// The level is 0..3. The ARM7 averages the last 32 frames' signal strength;
// the runner's is always full, but a frame with nothing received counts as a
// very weak one, so the level tells the frames that did not make it in time.
#include <cstdint>

#include "status_icon.h"
#include "title_hooks.h"

namespace {

constexpr uint32_t kPerfect = 3;
// Past the last bad frame: a level going back and forth does not flicker.
constexpr int kShowMs = 1000;

// The SDK's WM work area: +4 its status, u16 state (9 parent, 10 child, 11
// child in data sharing) and +386 u16 the parent's connected children.
constexpr uint32_t kWmWork = 0x021142E4u;

bool InMainRam(uint32_t address) {
    return address >= 0x02000000u && address < 0x02FFF000u;
}

// Another player is connected. A host waiting for guests has level 0 too,
// with no link to be bad.
bool Linked() {
    const uint32_t work = bus_read_u32(kWmWork);
    if (!InMainRam(work)) return false;
    const uint32_t status = bus_read_u32(work + 4);
    if (!InMainRam(status)) return false;
    switch (bus_read_u16(status)) {
        case 9: return bus_read_u16(status + 386) != 0;
        case 10: case 11: return true;
        default: return false;
    }
}

uint32_t Argb(uint16_t bgr555) {
    const auto channel = [bgr555](int shift) {
        const uint32_t c = (bgr555 >> shift) & 31u;
        return (c << 3) | (c >> 2);
    };
    return 0xFF000000u | (channel(0) << 16) | (channel(5) << 8) | channel(10);
}

}  // namespace

// r0 = the level, r4 = the object (+0x3C8 bit 7: on engine B), r5 = the
// pictures' offset in the engine's OBJ VRAM.
NDS_TITLE_HOOK void Dq9LinkIcon(uint32_t* level, uint32_t* object,
                                uint32_t* pictures) {
    if (*level >= kPerfect || !Linked()) return;
    const bool engine_b = (bus_read_u8(*object + 0x3C8) & 0x80) != 0;
    const uint32_t tiles =
        (engine_b ? 0x06600000u : 0x06400000u) + *pictures + *level * 128;
    const uint32_t palette = (engine_b ? 0x05000600u : 0x05000200u) + 15 * 32;
    uint32_t colors[16] = {};  // 0 is transparent
    for (uint32_t i = 1; i < 16; ++i)
        colors[i] = Argb(bus_read_u16(palette + 2 * i));
    // Four 8x8 tiles, 4 bits a pixel, the left one in the low bits.
    uint32_t pixels[kNdsStatusIconPixels];
    for (uint32_t y = 0; y < 16; ++y) {
        for (uint32_t x = 0; x < 16; x += 4) {
            const uint32_t tile = y / 8 * 2 + x / 8;
            const uint16_t four =
                bus_read_u16(tiles + tile * 32 + y % 8 * 4 + x % 8 / 2);
            for (uint32_t i = 0; i < 4; ++i)
                pixels[y * 16 + x + i] = colors[(four >> (4 * i)) & 15u];
        }
    }
    nds_status_icon_show(pixels, kShowMs);
}
