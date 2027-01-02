// The MAC address the DQVC's daily stock is picked by (wfc_downloads.cpp):
// that of the console the save was first kept on, in a block after the save's
// own bytes (title_save.h). It goes where the save goes, so two devices that
// share a save through the companion's cloud get the same stock.
#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

#include "io.h"
#include "title_save.h"

namespace dq9 {

inline constexpr char kDqvcMacBlock[] = "dq9.dqvc_mac";
inline constexpr uint32_t kFirmwareMac = 0x36;

// The running save's, or this console's while the save has none.
inline bool DqvcMac(uint8_t mac[6]) {
    std::vector<uint8_t> block;
    if (nds_title_save_block_get(kDqvcMacBlock, &block) && block.size() == 6) {
        std::memcpy(mac, block.data(), 6);
        return true;
    }
    const uint8_t* fw = nds_firmware_bytes();
    if (!fw) return false;
    std::memcpy(mac, fw + kFirmwareMac, 6);
    return true;
}

// As the game builds its save: one that has no address yet gets this console's.
inline void KeepDqvcMac() {
    uint8_t mac[6];
    if (DqvcMac(mac)) nds_title_save_block_set(kDqvcMacBlock, {mac, mac + 6});
}

}  // namespace dq9
