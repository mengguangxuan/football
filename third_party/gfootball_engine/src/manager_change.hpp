#pragma once

#include "gamedefines.hpp"
#include "manager_rules.hpp"
#include "manager_tactics.hpp"

class Match;

namespace manager {
struct Change {
  Lineup next;
  int count = 0;
  bool supplied = false;
  std::vector<FormationEntry> formation;
  coach::Plan plan;
  bool hasTactics = false;
  TacticValues tactics{};
};

void Apply(Match* match, Change (&change)[2]);
}  // namespace manager
