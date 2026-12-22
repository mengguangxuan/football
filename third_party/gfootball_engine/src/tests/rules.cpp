#include "../manager_rules.hpp"
#include <cassert>
#include <limits>
using namespace manager;

template<class F> void rejects(F fn) {
  try { fn(); } catch (const std::invalid_argument&) { return; }
  assert(false);
}

void refereeReport() {
  const std::vector<Event> events = {
      {"FoulCandidate", 0, 8, 4, 20, 1}, {"AdvantagePlayed", 1, 4, -1, 20, 1},
      {"Foul", 0, 8, 4, 50, 2}, {"Yellow", 0, 8, -1, 50, 2},
      {"Foul", 0, 8, 5, 80, 3}, {"Yellow", 0, 8, -1, 80, 3},
      {"Out", 1, 8, -1, 90, 4}, {"In", 1, 11, -1, 90, 4},
      {"Foul", 1, 11, 2, 100, 5}, {"Red", 1, 11, -1, 100, 5},
      {"CornerAwarded", 0, -1, -1, 200, 6}, {"Offside", 0, 9, -1, 220, 7}};
  const RefereeReport report(events);
  const auto& cautioned = report.players[0][8];
  assert(cautioned.fouls == 2 && cautioned.yellows == 2 && !cautioned.straightReds);
  assert(report.players[1][8].fouls == 0 && report.players[1][11].straightReds == 1);
  assert(report.corners[0] == 1 && !report.corners[1]);
  Discipline team;
  for (const auto& p : report.players[0]) team.add(p);
  assert(team.fouls == 2 && team.offsides == 1 && team.yellows == 2);
  assert(RefereeReport(events).players[0][8].yellows == 2);
  rejects([] { RefereeReport({{"Offside", 0, -1, -1, 0, 0}}); });
  rejects([] { RefereeReport({{"CornerAwarded", 2, -1, -1, 0, 0}}); });
}

struct Snapshot {
  std::vector<int> data;
  size_t pos = 0;
  bool reading = false;
  void process(int& n) {
    if (reading) n = data.at(pos++);
    else data.push_back(n);
  }
};

void possessionRules() {
  const int a = Possession::id(0, 8), b = Possession::id(0, 11), c = Possession::id(1, 8);
  Possession game;
  game.contact(a, "Pass", 1);
  game.step(a);
  game.contact(c, "Touch", 2);  // ricochet, no control
  game.contact(c, "Touch", 2);
  game.step(-1);
  assert(game.passer == a && game.players[c].touches == 1);
  Snapshot saved;
  game.process(&saved);
  Possession restored;
  saved.reading = true;
  restored.process(&saved);
  assert(saved.pos == saved.data.size());
  for (auto* p : {&game, &restored}) {
    p->contact(b, "Shot", 3);  // first-time shot
    p->step(-1);
    p->goal(b);
    assert(p->players[a].completed == 1 && p->players[a].keyPasses == 1 && p->players[a].assists == 1);
    assert(p->live == 3 && p->controlled[0] == 2 && p->contested == 1);
  }
  game.contact(a, "Pass", 4);
  game.step(c);
  assert(game.players[a].failed == 1 && game.losses[0] == 1);
  game.contact(c, "Pass", 5);
  game.step(-1);
  game.end(false);  // unresolved at the whistle
  assert(game.players[c].unresolved == 1);
  game.contact(b, "Pass", 6);
  game.end(true);   // ball out
  assert(game.players[b].failed == 1);
  game.contact(a, "Pass", 7);
  game.step(b);
  game.contact(b, "Shot", 8);
  game.step(c);
  game.contact(b, "Shot", 9);
  game.goal(b);
  assert(game.players[a].keyPasses == 2 && game.players[a].assists == 1);
  assert(game.losses[0] == 1);  // a saved shot is not a turnover
  game.contact(a, "Pass", 10);
  game.step(a);
  game.contact(a, "Touch", 11);
  game.step(a);
  assert(game.players[a].failed == 2);
  game.contact(a, "Pass", 12);
  game.contact(b, "Shot", 13);
  game.goal(-1);  // own goal or unknown scorer
  assert(game.players[a].assists == 1);
  game.contact(a, "Pass", 14);
  game.contact(c, "Touch", 15);  // deflection does not establish control
  game.step(-1);
  game.offside(0);
  game.end(false);  // end-of-tick dead ball must not count a second time
  assert(game.players[a].failed == 3 && game.players[a].unresolved == 0);
  game.contact(c, "Pass", 16);
  game.offside(0);
  assert(game.players[c].unresolved == 2 && game.players[c].failed == 0);
  game.contact(a, "Pass", 17);
  game.contact(c, "Touch", 18);
  game.step(c);  // intercepted after the deflection
  assert(game.players[a].failed == 4 && game.losses[0] == 2);
  assert(game.live == game.controlled[0] + game.controlled[1] + game.contested);
}

int main() {
  possessionRules();
  refereeReport();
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
