#pragma once

#include "../player_role.hpp"
#include <cmath>

namespace shape {

// Costs in decimetres. A full team returning to its own slots anywhere
// on the pitch costs less than a single forbidden assignment.
constexpr int forbidden = 50000;

inline int assignmentCost(e_PlayerRole role, e_PlayerRole target, bool home,
                          bool current, float separation, float travel) {
  if (role != target || (!home && separation > 18.f)) return forbidden;
  // Prefer the original slot by 3 m, and avoid changing again for marginal gains.
  return int(std::round(travel * 10)) + (home ? 0 : 30) + (current ? 0 : 15);
}

struct SupportRange {
  float back, ahead, lateral;
};

// Metres relative to the moving tactical position, not the kickoff point.
// Applies to off-ball support only, before marking and offside adjustments.
inline SupportRange supportRange(e_PlayerRole role, bool run) {
  switch (role) {
    case e_PlayerRole_GK: return {0, 0, 0};
    case e_PlayerRole_CB: return {5, 3, 5};
    case e_PlayerRole_LB:
    case e_PlayerRole_RB: return {6, 8, 5};
    case e_PlayerRole_DM: return {6, 5, 6};
    case e_PlayerRole_CM: return {7, run ? 13.f : 8.f, 7};
    case e_PlayerRole_LM:
    case e_PlayerRole_RM: return {8, run ? 14.f : 9.f, 6};
    case e_PlayerRole_AM:
    case e_PlayerRole_CF: return {8, run ? 15.f : 10.f, 9};
  }
  return {0, 0, 0};
}

// Stagger the lines in front of the last defender. These distances only
// limit how far a player can lag behind a defensive transition.
inline float recoveryGap(e_PlayerRole role) {
  switch (role) {
    case e_PlayerRole_CB: return 0;
    case e_PlayerRole_LB:
    case e_PlayerRole_RB: return 2;
    case e_PlayerRole_DM: return 7;
    case e_PlayerRole_CM: return 12;
    case e_PlayerRole_LM:
    case e_PlayerRole_RM: return 15;
    case e_PlayerRole_AM: return 19;
    case e_PlayerRole_CF: return 26;
    case e_PlayerRole_GK: return 0;
  }
  return 0;
}

// Positive depth points towards the defending team's own goal.
inline float recover(e_PlayerRole role, float depth, float line, float danger) {
  if (role == e_PlayerRole_GK) return depth;
  const float missing = line - recoveryGap(role) - depth;
  return missing > 0 ? depth + missing * danger : depth;
}

}  // namespace shape
