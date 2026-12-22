#pragma once

#include "gamedefines.hpp"
#include "manager_rules.hpp"

class Match;

namespace manager {
struct Change {
  Lineup next;
  int count = 0;
  bool supplied = false;
  std::vector<FormationEntry> formation;
  float width = -1, depth = -1;
};

void Apply(Match* match, Change (&change)[2]);
}  // namespace manager
