#include "../manager_rules.hpp"
#include <cassert>
#include <limits>
using namespace manager;

template<class F> void rejects(F fn) {
  try { fn(); } catch (const std::invalid_argument&) { return; }
  assert(false);
}

int main() {
  assert(attribute(0.01) == 0.01f && attribute(1) == 1);
  for (double x : {0., 1.01, std::numeric_limits<double>::quiet_NaN()})
    rejects([=]{ attribute(x); });

  std::array<Appearance, 13> players{};
  Lineup current{};
  for (int i = 0; i < slots; ++i) {
    players[i].entered = 0;
    current[i] = i;
  }
  auto count = [&](Lineup next, int used = 0) {
    return validate(current, next, players.size(), used,
        [&](int i) -> const Appearance& { return players.at(i); });
  };
  Lineup next = current;
  std::swap(next[1], next[2]);
  assert(count(next, 5) == 0);
  next[8] = 11;
  assert(count(next, 4) == 1);
  rejects([&]{ count(next, 5); });
  next[7] = 11;
  rejects([&]{ count(next); });
  next[7] = 13;
  rejects([&]{ count(next); });
  next = current;
  players[4].dismissed = true;
  next[4] = 11;
  rejects([&]{ count(next); });
  next[4] = -1;
  assert(count(next) == 0);
  players[11].entered = players[11].left = 100;
  next[8] = 11;
  rejects([&]{ count(next); });
  auto &a = players[8], &b = players[11], &c = players[12];
  a.left = b.entered = 2700000;
  b.left = c.entered = 3797000;
  assert(a.duration(5400000) + b.duration(5400000) + c.duration(5400000) == 5400000);
  Totals team;
  team.goal(&a, false);
  team.goal(&c, false);
  team.goal(&b, true);
  team.goal(nullptr, false);
  assert(a.goals == 1 && c.goals == 1 && !b.goals);
  assert(team.ownGoalsFor == 1 && team.uncredited == 1);
}
