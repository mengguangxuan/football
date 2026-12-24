#pragma once

#include <array>
#include "coach/state.hpp"

namespace manager {
// Stable order for the native snapshot. Wire fields are always named.
struct TacticKey {
  const char* field;
  const char* property;
};

constexpr TacticKey tacticKeys[] = {
    {"defenseWidth", "position_defense_width_factor"},
    {"offenseDepth", "position_offense_depth_factor"},
    {"offenseWidth", "position_offense_width_factor"},
    {"defenseDepth", "position_defense_depth_factor"},
    {"offenseOwnHalf", "position_offense_ownhalf_factor"},
    {"defenseOwnHalf", "position_defense_ownhalf_factor"},
    {"offenseMidfieldFocus", "position_offense_midfieldfocus"},
    {"defenseMidfieldFocus", "position_defense_midfieldfocus"},
    {"offenseMidfieldFocusStrength", "position_offense_midfieldfocus_strength"},
    {"defenseMidfieldFocusStrength", "position_defense_midfieldfocus_strength"},
    {"offenseSideFocusStrength", "position_offense_sidefocus_strength"},
    {"defenseSideFocusStrength", "position_defense_sidefocus_strength"},
    {"offenseMicroFocusStrength", "position_offense_microfocus_strength"},
    {"defenseMicroFocusStrength", "position_defense_microfocus_strength"},
    {"dribbleCenterMagnet", "dribble_centermagnet"},
    {"dribbleOffensiveness", "dribble_offensiveness"}};

using TacticValues = std::array<float, sizeof(tacticKeys) / sizeof(*tacticKeys)>;
}  // namespace manager
