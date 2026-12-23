#pragma once

#include "../onthepitch/team_shape.hpp"
#include <cassert>

inline void teamShapeRules() {
  using namespace shape;
  for (int r = e_PlayerRole_CB; r <= e_PlayerRole_CF; ++r) {
    const auto role = static_cast<e_PlayerRole>(r);
    for (int t = e_PlayerRole_CB; t <= e_PlayerRole_CF; ++t) {
      if (r == t) continue;
      assert(assignmentCost(role, static_cast<e_PlayerRole>(t), false, true, 0, 0) == forbidden);
    }
    assert(assignmentCost(role, role, false, true, 19, 0) == forbidden);
    assert(assignmentCost(role, role, true, true, 0, 5) <
           assignmentCost(role, role, false, false, 10, 4));
    assert(assignmentCost(role, role, true, true, 0, 15) >
           assignmentCost(role, role, false, false, 10, 4));
    assert(assignmentCost(role, role, true, false, 0, 5) <
           assignmentCost(role, role, false, true, 10, 5));
    const auto range = supportRange(role, false);
    assert(range.back > 0 && range.ahead > 0 && range.lateral > 0);
  }
  assert(supportRange(e_PlayerRole_CB, true).ahead < supportRange(e_PlayerRole_DM, true).ahead);
  assert(supportRange(e_PlayerRole_LB, false).lateral == supportRange(e_PlayerRole_RB, false).lateral);
  assert(supportRange(e_PlayerRole_CM, true).ahead > supportRange(e_PlayerRole_CM, false).ahead);
  assert(supportRange(e_PlayerRole_CF, true).ahead > supportRange(e_PlayerRole_CF, false).ahead);
  assert(recover(e_PlayerRole_CB, 20, 42, 0) == 20);
  assert(recover(e_PlayerRole_CB, 45, 42, 1) == 45);
  assert(recover(e_PlayerRole_LB, 20, 42, 0.5f) == 30);
  assert(recover(e_PlayerRole_DM, 20, 42, 1) == 35);
  assert(recover(e_PlayerRole_CM, 20, 42, 1) == 30);
  assert(recover(e_PlayerRole_RM, 20, 42, 1) == 27);
  assert(recover(e_PlayerRole_CF, 10, 42, 1) == 16);
  assert(recover(e_PlayerRole_GK, 20, 42, 1) == 20);
}
