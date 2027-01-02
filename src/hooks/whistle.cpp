// Whistle on grotto floors with the wandering-monster bug, where the area's
// memory ran out before every species got its field data. Whistle rolls one
// species of the zone and gives up when that one has none, and its failure
// leaves the field ignoring every monster but a whistled one, until a battle
// or another map. See config/hooks/dq9_arm9_ov017.toml.
#include <cstdint>

#include "io.h"
#include "title_hooks.h"

namespace {

constexpr uint32_t kAreaFieldData = 0x304u;    // list: s16 species, next at +16
constexpr uint32_t kFieldWhistled = 0x42E8u;   // u8, only whistled ones touch

bool has_field_data(uint32_t area, uint32_t species) {
    for (uint32_t node = bus_read_u32(area + kAreaFieldData); node != 0u;
         node = bus_read_u32(node + 16u)) {
        if (bus_read_u16(node) == species) return true;
    }
    return false;
}

// Whether a roll of the zone can give a species that can appear.
bool zone_can_spawn(uint32_t area, uint32_t zone) {
    const uint32_t count = bus_read_u16(zone + 2u);
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t symbol = bus_read_u16(zone + 8u + 4u * i);
        if (((symbol >> 12) & 7u) != 0u && has_field_data(area, symbol & 0xFFFu))
            return true;
    }
    return false;
}

}  // namespace

// After the roll (r0 = the species, -1 none): true rolls again, r0 = the zone.
NDS_TITLE_HOOK bool Dq9WhistleRoll(uint32_t* species, uint32_t* area,
                                   uint32_t* sp) {
    if (static_cast<int32_t>(*species) < 0 || has_field_data(*area, *species))
        return false;
    const uint32_t zone = bus_read_u32(*sp + 0x18u);
    if (!zone_can_spawn(*area, zone)) return false;
    *species = zone;
    return true;
}

// Nothing came: monsters can be touched again.
NDS_TITLE_HOOK void Dq9WhistleFailed(uint32_t* field) {
    bus_write_u8(*field + kFieldWhistled, 0u);
}
