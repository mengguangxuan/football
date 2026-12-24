#pragma once
#include "rules.hpp"

namespace manager { namespace coach {
// Observations only. Never serialized with the simulation.
struct Observation {
  int tick, ms, side, id, action, rule;
  const char* stage;
  float before, after;
};
struct Trace {
  int side = -1, player = -1, start = 0, end = 0;
  bool truncated = false;
  std::vector<Observation> rows;
  void add(int tick, int ms, int team, int id, const char* stage, int action=-1,
           int rule=-1, float before=0, float after=0) {
    if (team!=side || tick<start || tick>end || (player>=0 && id!=player)) return;
    if (rows.size()>=8192) { truncated=true; return; }
    rows.push_back({tick,ms,team,id,action,rule,stage,before,after});
  }
};
}}  // namespace manager::coach
