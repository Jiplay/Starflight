// The walk speed (walk_speed.cpp), in hundredths. In multiplayer the host's
// message (battle_multipliers.cpp) carries it.
#pragma once

namespace dq9 {

// This machine's own setting.
int WalkSpeedSetting();

// The one that applies: the host's while visiting another player's world.
int WalkSpeedInUse();

}  // namespace dq9
