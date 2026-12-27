// The title RAM window (runner nds_bus_map_title_ram): guest RAM in the GBA
// slot range, which neither the game nor DQ9 Extended uses. There is one
// window, so every hook maps the same base and size (mapping it again is a
// no-op; a different size would clear it) and keeps to its own part:
//
//   [0x000000, 0x2B0000)  inn guests (inn_guests.cpp), and in its gaps:
//     [0x000800, 0x001000)  shared story (shared_story.cpp)
//     [0x001400, 0x002000)  added monsters' words (extra_monsters.cpp)
//     [0x00C800, 0x010000)  the monster list with them (extra_monsters.cpp)
//   [0x2B0000, 0x30F000)  outfit figures' models (outfit_figures.cpp)
//   [0x30F000, 0x30FF00)  accepted quests past 8 (quest_limit.cpp)
//   [0x30FF00, 0x310000)  the background save under way (close_guard.cpp)
//   [0x310000, 0x38C000)  field monsters' battle models (detailed_models.cpp)
//   [0x38C000, 0x3D8000)  the party's detailed models (detailed_characters.cpp)
//   [0x3D8000, 0x400000)  the field monsters' texture page (detailed_models.cpp)
//
// Upstream's hooks write these addresses in each file: when merging one, give
// it its part here instead. scripts/check-title-ram.py (run by the build)
// stops on a hook with an address of its own.
//
// The window is guest state: savestates carry it, a reset zeroes it. Up to
// v0.3.1 the quests were at 0x3F0000 (quest_limit.cpp still reads them there).
#pragma once

#include <cstdint>

#include "io.h"

namespace dq9::title_ram {

constexpr uint32_t kBase = 0x08000000u;
constexpr uint32_t kSize = 0x400000u;

constexpr uint32_t kInnGuests = kBase;
constexpr uint32_t kInnGuestsEnd = kBase + 0x2B0000u;

constexpr uint32_t kStory = kBase + 0x800u;
constexpr uint32_t kStoryEnd = kBase + 0x1000u;

constexpr uint32_t kMonsterView = kBase + 0x1400u;
constexpr uint32_t kMonsterViewEnd = kBase + 0x2000u;
constexpr uint32_t kMonsterList = kBase + 0xC800u;
constexpr uint32_t kMonsterListEnd = kBase + 0x10000u;

constexpr uint32_t kOutfits = kInnGuestsEnd;
constexpr uint32_t kOutfitsEnd = kBase + 0x30F000u;

constexpr uint32_t kQuests = kOutfitsEnd;
constexpr uint32_t kQuestsEnd = kBase + 0x30FF00u;

constexpr uint32_t kSaveRun = kQuestsEnd;
constexpr uint32_t kSaveRunEnd = kBase + 0x310000u;

constexpr uint32_t kDetailedModels = kSaveRunEnd;
constexpr uint32_t kDetailedModelsEnd = kBase + 0x38C000u;

constexpr uint32_t kParty = kDetailedModelsEnd;
constexpr uint32_t kPartyEnd = kBase + 0x3D8000u;

constexpr uint32_t kModelsPage = kPartyEnd;
constexpr uint32_t kModelsPageEnd = kBase + kSize;

inline bool Map() { return nds_bus_map_title_ram(kBase, kSize); }

}  // namespace dq9::title_ram
