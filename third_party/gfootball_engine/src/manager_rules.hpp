#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

namespace manager {
constexpr int slots = 11;
constexpr int max_squad = 23;
using Lineup = std::array<int, slots>;

struct Event {
  std::string kind;
  int side, actor, other, ms, tick;
  template<class State> void process(State* s) {
    s->process(kind);
    s->process(side);
    s->process(actor);
    s->process(other);
    s->process(ms);
    s->process(tick);
  }
};

inline void require(bool ok, const char* message) {
  if (!ok) throw std::invalid_argument(message);
}

inline float attribute(double value) {
  require(std::isfinite(value) && value >= 0.01 && value <= 1, "invalid ability");
  return static_cast<float>(value);
}

// Entry is a fact even when the displayed duration rounds to zero.
struct Appearance {
  int entered = -1;
  int left = -1;
  bool dismissed = false;
  int goals = 0;
  int shots = 0;

  bool playing() const { return entered >= 0 && left < 0; }
  int duration(int now) const {
    return entered < 0 ? 0 : (left < 0 ? now : left) - entered;
  }
  template<class State> void process(State* s) {
    s->process(entered);
    s->process(left);
    s->process(dismissed);
    s->process(goals);
    s->process(shots);
  }
};

// The caller validates both teams before changing either. A locked slot
// stays occupied by its inactive Player in the engine.
template<class Lookup>
int validate(const Lineup& current, const Lineup& next, int size, int used,
             Lookup appearance) {
  require(size >= slots && size <= max_squad, "invalid squad length");
  std::array<bool, max_squad> seen{};
  int incoming = 0;
  for (int i = 0; i < slots; ++i) {
    int id = next[i];
    if (appearance(current[i]).dismissed) {
      require(id == -1, "dismissed slot is locked");
      continue;
    }
    require(id >= 0 && id < size && !seen[id], "invalid or duplicate player");
    seen[id] = true;
    const auto& player = appearance(id);
    require(!player.dismissed && player.left < 0, "player already left");
    if (player.entered < 0) ++incoming;
  }
  require(used + incoming <= 5, "substitution limit");
  return incoming;
}

struct Totals {
  int ownGoalsFor = 0;
  int uncredited = 0;

  void goal(Appearance* actor, bool own) {
    if (!actor) ++uncredited;
    else if (own) ++ownGoalsFor;
    else ++actor->goals;
  }
};
}  // namespace manager
