// Hide helmets (Options > Quality of life, [title] hide_helmets in
// settings.toml, off by default): the characters made of parts (the party,
// other players, inn guests) are drawn as if they wore nothing on their
// heads, in the field, in battle and on the equipment screen. See
// config/hooks/dq9_arm9.toml, dq9_arm9_ov017.toml and dq9_arm9_ov023.toml.
//
// Only the models change. The worn items, and the copies of their data the
// stats come from (character record + 404, which the field loads from the same
// list of items as the models), stay as they are: so the field's list keeps
// the head gear, and its model alone is skipped, the way the game skips the
// hair under a mask.
//
// Head gear also picks how much of the hair is left (0x02072EA4) and, for
// full masks (models 500 to 599), hides the face: both go as for a bare head.
//
// outfit::ApplySettings loads the party again when the setting changes;
// detailed_characters.cpp makes its hair for a bare head too.
#include "hide_helmets.h"

#include <cstdint>

#include "title_hooks.h"
#include "title_settings.h"

namespace {

constexpr const char* kChoices[] = {"Off", "On"};

constexpr NdsTitleSetting kHideHelmets = {
    "hide_helmets",
    "Hide helmets",
    "Characters are shown without their head gear, which still counts for their stats.",
    0, 1, 1,
    kChoices, sizeof(kChoices) / sizeof(kChoices[0]), nullptr,
    0,
};

const int kHideHelmetsId = nds_title_setting_register(&kHideHelmets);

constexpr uint32_t kHeadPart = 7;  // in the order of the loaders' tables

}  // namespace

bool helmets::Hidden() { return nds_title_setting_value(kHideHelmetsId) != 0; }

// 0x02072EA4 entry, the name of a part's model file (r2 = the part). It
// returns 0 for a part that has none. True returns.
NDS_TITLE_HOOK bool Dq9HideHelmetModel(uint32_t* r0, uint32_t* r2) {
    if (*r2 != kHeadPart || !helmets::Hidden()) return false;
    *r0 = 0;
    return true;
}

// 0x02072F9C, the same: r0 = the head gear's model number, -1 for none, about
// to pick the piece of hair.
NDS_TITLE_HOOK void Dq9HideHelmetHair(uint32_t* r0) {
    if (helmets::Hidden()) *r0 = ~0u;
}

// 0x021B46B0, a character's parts are loaded: r0 = the hundreds of the head
// gear's model number, 5 for the masks that hide the face.
NDS_TITLE_HOOK void Dq9HideHelmetFace(uint32_t* r0) {
    if (helmets::Hidden()) *r0 = 0;
}

// 0x021E6018, the equipment screen's list of a character's items, only for its
// models: r0 = the head gear, about to be stored.
NDS_TITLE_HOOK void Dq9HideHelmetScreen(uint32_t* r0) {
    if (helmets::Hidden()) *r0 = ~0u;
}
