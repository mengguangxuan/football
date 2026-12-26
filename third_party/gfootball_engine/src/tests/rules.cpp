#include "coach.hpp"
#include "team_shape.hpp"
#include "ball_flight.hpp"
#include "../manager_report_check.hpp"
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

void attackRules() {
  for (int side : {0, 1}) {
    const int d = side == 0 ? 1 : -1;
    const int a = Possession::id(side, 8), b = Possession::id(1 - side, 2);
    const BallSample wide{d * 33000, d * 24000, 90, 1};
    auto intoBox = [d](int) { return BallSample{d * 45000, d * 13000, 0, 0}; };
    assert(crossIntoBox(wide, side, intoBox));
    assert(!crossIntoBox(wide, 1 - side, intoBox));
    assert(!crossIntoBox(wide, side, [wide](int) { return wide; }));
    Possession play;
    play.current = wide;
    play.contact(a, "Pass", 1, DefenseTracker::Deliberate, false, true);
    Snapshot save;
    play.process(&save);
    save.reading = true;
    Possession loaded;
    loaded.process(&save);
    loaded.current = {0, 0, 180, 2};
    loaded.control(b);
    const auto& loss = loaded.movement[side];
    assert(loss.passes[0].cross && loss.turnovers[0].opponentPhase == 0);
    loaded.current = {-d * 20000, 0, 360, 802};
    loaded.contact(b, "Shot", 802);
    assert(loaded.recordShot(1 - side) == 0);
    loaded.goal(b, 1 - side);
    const auto& phase = loaded.movement[1 - side].phases[0];
    assert(phase.fromTurnover && phase.counterAttack && phase.shots == 1 && phase.goal);
    loaded.control(b);
    assert(loaded.movement[1 - side].phases.size() == 2);
    PossessionPhase late{{0, 0, 0, 1}, {}, 1};
    late.control(side, {d * 20000, 0, 360, 802});
    assert(!late.counterAttack);
  }
}

void possessionRules() {
  const int a = Possession::id(0, 8), b = Possession::id(0, 11), c = Possession::id(1, 8);
  Possession game;
  game.contact(a, "Pass", 1, DefenseTracker::Deliberate, false, false, 11);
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
    const auto& pass = p->movement[0].passes.back();
    assert(pass.throughTarget == 11 && pass.keyPass && pass.assist);
    assert(p->live == 3 && p->controlled[0] == 2 && p->contested == 1);
  }
  game.contact(a, "Pass", 4, DefenseTracker::Deliberate, false, false, 11);
  game.step(c);
  assert(game.movement[0].passes.back().throughTarget == 11);
  game.step(c);
  assert(game.players[a].failed == 1 && game.movement[0].turnovers.size() == 1);
  game.contact(c, "Pass", 5);
  game.step(-1);
  game.end(false);  // unresolved at the whistle
  assert(game.players[c].unresolved == 1);
  game.contact(b, "Pass", 6);
  game.end(true);   // ball out
  assert(game.players[b].failed == 1);
  game.contact(a, "Pass", 7);
  game.step(b);
  game.step(b);
  game.contact(b, "Shot", 8);
  game.step(c);
  game.step(c);
  game.contact(b, "Shot", 9);
  game.goal(b);
  assert(game.players[a].keyPasses == 2 && game.players[a].assists == 1);
  assert(game.movement[0].turnovers.size() == 1);  // a saved shot is not a turnover
  game.contact(a, "Pass", 10);
  game.step(a);
  game.contact(a, "Touch", 11);
  game.step(a);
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
  game.step(c);
  game.step(c);  // intercepted after the deflection
  assert(game.players[a].failed == 4 && game.movement[0].turnovers.size() == 2);
  assert(game.live == game.controlled[0] + game.controlled[1] + game.contested);
}

void contestedPass() {
  const int a = Possession::id(0, 8), b = Possession::id(0, 11), c = Possession::id(1, 8);
  Possession play;
  play.contact(a, "Pass", 1);
  play.step(a);
  play.contact(c, "Touch", 2);
  play.step(c);  // brief deflection
  play.contact(b, "Touch", 3);
  play.step(b, true);
  play.step(c, true);
  assert(play.contested == 4 && play.passer == a && play.movement[0].turnovers.size() == 0);
  play.step(b);
  Snapshot saved;
  play.process(&saved);
  Possession restored;
  saved.reading = true;
  restored.process(&saved);
  assert(saved.pos == saved.data.size() && restored.lastExclusive == b);
  for (auto* p : {&play, &restored}) {
    p->step(b);
    assert(p->controlled[0] == 2 && p->players[a].completed == 1);
    p->contact(b, "Touch", 7);
    p->contact(b, "Shot", 7);
    p->step(c, true, true);  // keeper secures a contested shot
    assert(p->players[a].keyPasses == 1 && p->players[b].touches == 2);
    assert(p->controlled[1] == 1 && p->movement[0].turnovers.size() == 0);
    p->contact(c, "Pass", 8);
    p->step(b);
    p->step(a);  // different teammate, still no confirmed receiver
    assert(p->passer == c);
    p->step(a);
    p->step(a);
    assert(p->players[c].failed == 1 && p->movement[1].turnovers.size() == 1);
    p->end(false);
    assert(p->live == p->controlled[0] + p->controlled[1] + p->contested);
  }
}

void interruptedControl() {
  const int passer = Possession::id(0, 1), teammate = Possession::id(0, 2);
  const int opponent = Possession::id(1, 2);
  Possession play;
  play.contact(passer, "Pass", 1);
  play.contact(passer, "Pass", 1);
  play.step(opponent);
  play.step(-1);
  play.step(opponent);
  play.step(opponent, true);
  play.step(opponent);
  assert(play.players[passer].attempts == 1 && play.movement[0].turnovers.size() == 0);
  play.contact(teammate, "Pass", 6);  // first-time pass beats a deflection
  assert(play.players[passer].completed == 1 && play.passer == teammate);
  play.step(opponent, false, true);  // clean catch, no second sample needed
  assert(play.players[teammate].failed == 1 && play.movement[0].turnovers.size() == 1);
  play.contact(opponent, "Pass", 7);
  play.step(teammate);
  play.end(false);
  assert(play.players[opponent].unresolved == 1 && play.lastExclusive == -1);
  play.step(teammate);
  assert(play.owner == -1);
  play.end(false);
  assert(play.live == play.controlled[0] + play.controlled[1] + play.contested);
}

void shotRules() {
  struct Point { float coords[3]; };
  auto crosses = [](float y, float z, int side, int horizon) {
    auto path = [=](int t) { return Point{{side * (55.0f + t * 0.04f), y, z}}; };
    return clearTarget(path, horizon, side, 55, 0.06f);
  };
  assert(crosses(2, 1, 1, 20) && crosses(-2, 1, -1, 20));
  assert(!crosses(0, 1, 1, 10) && !crosses(3.6f, 1, 1, 20));
  assert(!crosses(0, 2.4f, -1, 20) && !crosses(4, 1, 1, 20));

  const int a = Possession::id(0, 9), keeper = Possession::id(1, 0);
  const int defender = Possession::id(1, 6);
  using Shot = ShotTracker;
  Shot match;
  match.intervene(keeper, Shot::Hold);  // no shot
  match.begin(a, true);
  match.intervene(keeper, Shot::Parry);
  Snapshot saved;
  match.process(&saved);
  saved.reading = true;
  Shot restored;
  restored.process(&saved);
  restored.goal(a);
  assert(restored.players[a].onTarget == 1 && !restored.players[keeper].parried);
  match.begin(a, true);  // rebound
  match.intervene(keeper, Shot::Hold);
  match.finish(false);
  assert(match.players[keeper].parried == 1 && match.players[keeper].held == 1);
  auto& p = match.players[a];
  assert(p.onTarget == 2);

  match.begin(a, false);
  match.hitFrame(1);
  assert(!p.woodwork);
  match.hitFrame(0);
  match.hitFrame(0);
  match.goal(a);
  assert(p.woodwork == 1 && p.onTarget == 3);
  match.begin(a, false);
  match.hitFrame(0);
  match.finish(false);
  match.begin(a, false);
  match.finish(true);
  assert(p.woodwork == 2 && p.offTarget == 2);

  match.begin(a, true);
  match.intervene(defender, Shot::Block);
  match.intervene(defender, Shot::Block);
  match.finish(true);
  assert(p.blocked == 1 && match.players[defender].blocks == 1);
  match.begin(a, true);
  match.intervene(defender, Shot::Block);
  match.goal(-1);  // own goal
  match.begin(a, true);
  match.intervene(defender, Shot::Block);
  match.intervene(keeper, Shot::Hold);
  match.finish(false);
  match.begin(a, false);
  match.intervene(keeper, Shot::Hold);
  match.finish(false);
  match.begin(a, true);
  match.intervene(keeper, Shot::Parry);
  match.interrupt();
  assert(p.unresolved == 4 && p.blocked == 1 && p.onTarget == 3);
  assert(match.players[keeper].held == 1 && match.players[keeper].parried == 1);
}

void interventionRules() {
  const int a = Possession::id(0, 8), b = Possession::id(1, 6), k = Possession::id(1, 0);
  using S = ShotTracker;
  S game;
  game.begin(a, true, {40000, 0, 180, 1}, 0);
  game.intervene(b, S::Block);
  game.rebound(54.1f, 1, 1, -3, false);
  game.finish(true);
  assert(game.attempts[0].size() == 1 && game.attempts[0][0].result == ShotAttempt::Blocked &&
         game.attempts[0][0].start.x == 40000 && game.attempts[0][0].phase == 0);
  assert(game.players[a].insideBox == 1 && game.players[b].goalLineBlocks == 1);
  for (float x : {53.99f, 55.1f}) {
    game.begin(a, true);
    game.intervene(b, S::Block);
    game.rebound(x, 0, 1, -2, false);
    game.finish(false);
  }
  assert(game.players[b].goalLineBlocks == 1 && game.players[b].blocks == 3);
  game.begin(a, true);
  game.intervene(b, S::Block);
  game.rebound(54, 0, 1, 2, true);
  Snapshot saved;
  game.process(&saved);
  saved.reading = true;
  S loaded;
  loaded.process(&saved);
  loaded.intervene(k, S::Parry);
  loaded.intervene(k, S::Hold);
  loaded.finish(false);
  assert(loaded.players[k].held == 1 && !loaded.players[k].parried);
  assert(loaded.players[a].multiDefender == 1 && loaded.players[a].onTarget == 1);
  assert(loaded.players[b].blocks == 3);
  game.goal(a);
  assert(game.players[a].onTarget == 1 && game.players[b].goalLineBlocks == 1);
  game.begin(a, true);
  game.intervene(b, S::Block);
  game.intervene(k, S::Parry);
  game.finish(false);
  assert(game.players[a].unresolved == 1 && game.players[a].multiDefender == 1);
}

void contestRules() {
  using D = DefenseTracker;
  for (int side : {0, 1}) {
    int a = Possession::id(side, 4), b = Possession::id(1 - side, 9);
    int d = side == 0 ? 1 : -1;
    D game;
    game.takeOns.beginStep(a, 33);
    assert(!game.takeOns.sample(b, 0, 0, d * 1200, 500));
    game.aerial(a, b, 33);
    Snapshot saved;
    game.process(&saved);
    D loaded;
    saved.reading = true;
    loaded.process(&saved);
    loaded.aerial(b, a, 35);
    loaded.takeOns.beginStep(a, 34);
    assert(loaded.takeOns.sample(b, 1100*d, 0, 500*d, 0));
    loaded.takeOns.beginStep(a, 35);
    assert(!loaded.takeOns.sample(b, 1200*d, 0, 500*d, 0));
    assert(loaded.players[a].aerialWon == 1 && loaded.players[b].aerialLost == 1 &&
           !loaded.players[b].aerialWon);
    game.takeOns.beginStep(a, 34);
    assert(!game.takeOns.sample(b, 0, 0, -d*1000, 0));  // shielding
    game.takeOns.beginStep(a, 36);
    assert(!game.takeOns.sample(b, d*1500, 0, 0, 0));  // broken control
    game.takeOns.beginStep(a, 37);
    assert(!game.takeOns.sample(b, 0, 0, d*1200, 2000));
    game.takeOns.beginStep(a, 38);
    assert(!game.takeOns.sample(b, 1500*d, 0, 0, 2000));  // wide run
    game.takeOns.beginStep(a, 39);
    assert(!game.takeOns.sample(b, 0, 0, d*1200, 0));
    game.touch(b, D::Passive, -1);
    game.takeOns.beginStep(a, 40);
    assert(!game.takeOns.sample(b, d*1500, 0, 0, 0));  // opponent touch
  }
  assert(D::contests(2, 1.5f, -10) && !D::contests(2.1f, 2, 0));
  assert(!D::contests(1, 1.4f, 0) && !D::contests(1, 2, 11));
}

void defenseRules() {
  const int a = Possession::id(0, 7), b = Possession::id(1, 5), c = Possession::id(1, 6);
  using D = DefenseTracker;
  Possession play;
  auto& d = play.defense;
  play.control(a);
  d.start(b);
  d.start(b);
  play.contact(b, "Touch", 5, D::Challenge);
  play.contact(b, "Touch", 5, D::Challenge);
  play.step(b, true);
  Snapshot saved;
  play.process(&saved);
  saved.reading = true;
  Possession restored;
  restored.process(&saved);
  restored.step(b);
  restored.step(b);
  assert(restored.defense.players[b].tackles == 1 && restored.defense.players[a].lost == 1);
  play.step(c);
  play.step(c);
  assert(d.players[b].won == 1 && d.players[b].tackles == 1 && !d.players[c].won);
  play.end(false);

  play.control(a);
  d.start(b);
  d.advance(0, 0, 55, false, a);
  assert(d.players[a].won == 1 && d.players[b].lost == 1);
  d.start(b);
  d.start(c);
  play.control(b);
  assert(d.players[b].unresolved == 1 && d.players[a].unresolved == 1);
  play.control(a);
  play.contact(b, "Touch", 7, D::Challenge);
  d.stop();  // possible foul
  play.control(b);
  assert(d.players[b].unresolved == 2 && d.players[b].won == 1);
  play.end(false);

  play.contact(a, "Pass", 10);
  play.contact(b, "Touch", 12, D::Challenge);
  play.control(b);
  assert(d.players[b].interceptions == 1 && d.players[b].tackles == 1);
  play.contact(a, "Pass", 20);
  play.contact(b, "Touch", 22, D::Passive);
  play.control(b);
  assert(d.players[b].interceptions == 1);
  play.contact(a, "Pass", 30);
  play.contact(b, "Touch", 33);
  play.end(false);
  assert(d.players[b].interceptions == 1);

  play.contact(a, "Pass", 35);
  play.contact(b, "Touch", 36);
  play.contact(c, "Touch", 37);
  play.control(c);
  assert(d.players[b].interceptions == 2 && !d.players[c].interceptions);
  play.end(false);
  play.contact(a, "Emergency", 40, D::Clearance);
  d.advance(-42, 0, 55, false, -1);
  assert(!d.players[a].clearances);
  d.advance(-38, 0, 55, false, -1);
  d.advance(-35, 0, 55, false, -1);
  assert(d.players[a].clearances == 1 && play.players[a].attempts == 4);
  play.contact(b, "Emergency", 45, D::Clearance);
  play.contact(a, "Touch", 46);
  d.advance(35, 0, 55, false, -1);
  assert(!d.players[b].clearances);
  play.contact(b, "Emergency", 50, D::Clearance);
  d.advance(38, 0, 55, false, -1);
  assert(d.players[b].clearances == 1);
  play.contact(b, "Emergency", 60, D::Clearance);
  d.advance(41, 21, 55, false, -1);
  d.advance(37, 18, 55, false, -1);
  assert(d.players[b].clearances == 1);
  play.control(a);
  for (int i = 0; i < 31; ++i) d.advance(0, 0, 55, false, -1);
  d.start(b);
  assert(d.challenger < 0);
  d.challenger = 2 * max_squad;
  Snapshot invalid;
  rejects([&] { d.process(&invalid); });
}

void movementRules() {
  const int a = Possession::id(0, 7), b = Possession::id(0, 12);
  const int c = Possession::id(1, 8), d = Possession::id(1, 9);
  Possession p;
  p.current = BallSample::capture(-10, 3, true, 100, 1);
  p.contact(a, "Pass", 1);
  p.step(-1);
  Snapshot saved;
  p.process(&saved);
  Possession loaded;
  saved.reading = true;
  loaded.process(&saved);
  loaded.current = BallSample::capture(20, 5, false, 300, 3);
  loaded.contact(b, "Pass", 3);
  auto& home = loaded.movement[0];
  assert(home.passes.size() == 1 && home.passes[0].receiver == 12);
  assert(home.passes[0].start.x == 10000 && home.passes[0].start.y == -3000);
  assert(loaded.players[a].progressive == 1 && loaded.players[a].finalThirdEntries == 1);
  loaded.current = BallSample::capture(21, 9, false, 400, 4);
  loaded.contact(c, "Touch", 4);
  loaded.step(c);
  loaded.current = BallSample::capture(22, 9, false, 500, 5);
  loaded.step(c);
  assert(home.turnovers.size() == 1 && home.turnovers[0].cause == Turnover::Interception);
  assert(home.turnovers[0].loss.x == 20000 && home.turnovers[0].recovery.x == 22000);
  assert(home.turnovers[0].recoveredBy == 8 && home.turnovers[0].lostBy == 12);
  assert(home.passes[1].result == PassAttempt::OpponentControl);
  loaded.current = BallSample::capture(-29, 1, false, 600, 6);
  loaded.contact(c, "Pass", 6);
  loaded.current = BallSample::capture(38.5f, -20.15f, true, 700, 7);
  loaded.contact(d, "Shot", 7);
  assert(loaded.players[c].forward == 1 && !loaded.players[c].progressive);
  assert(loaded.players[c].boxEntries == 1 && !loaded.players[c].finalThirdEntries);
  loaded.control(a);
  assert(loaded.movement[1].turnovers.empty());
  loaded.contact(a, "Pass", 8);
  loaded.offside(0);
  assert(home.passes.back().result == PassAttempt::Offside);
  loaded.contact(a, "Pass", 9);
  loaded.end(true);
  assert(home.passes.back().result == PassAttempt::Out);
  loaded.contact(a, "Pass", 10);
  loaded.end(false);
  assert(home.passes.back().result == PassAttempt::Unresolved && home.turnovers.size() == 1);
  loaded.control(a);
  loaded.contact(c, "Touch", 11, DefenseTracker::Challenge);
  loaded.control(d);
  assert(home.turnovers.back().cause == Turnover::Tackle && home.turnovers.back().recoveredBy == 9);
  Snapshot again;
  loaded.process(&again);
  again.reading = true;
  Possession finalState;
  finalState.process(&again);
  assert(finalState.movement[0].passes.size() == 5 && finalState.movement[0].turnovers.size() == 2);
}

void spatialRules() {
  SpatialHalf half;
  auto& p = half.players[1];
  p.sample(0, 1, 0, 0, true, 0);
  for (int t = 2; t <= 151; ++t) p.sample(0, t, 70 * (t - 1), 0, true, t);
  assert(p.run.sprints == 1 && p.run.highRuns == 1 && p.run.bands[2] == 15);
  assert(p.run.peak == 7000 && p.run.distance == 105000 && p.carried == p.run.distance);
  p.sample(0, 152, 10501, 0, false, 300);
  assert(p.progressive == 1 && p.carried == 105000);
  p.sample(0, 153, 40000, 0, true, 600);
  assert(p.run.jumps == 1 && p.run.steps == 0 && p.run.distance == 105010);
  p.sample(0, 189, -55000, 36000, true, 700);
  assert(p.run.jumps == 1 && p.run.distance == 105010 && p.heat[0] == 1);
  auto& away = half.players[max_squad];
  away.sample(1, 1, 55000, -36000, true, 0);
  assert(away.heat[0] == 1);
  for (int i = 1; i <= 5; ++i) away.sample(1, 1 + i, 55000 - 55 * i, -36000, true, 0);
  Snapshot saved;
  half.process(&saved);
  SpatialHalf restored;
  saved.reading = true;
  restored.process(&saved);
  assert(saved.pos == saved.data.size());
  auto& r = restored.players[max_squad];
  for (int i = 6; i <= 200; ++i) r.sample(1, 1 + i, 55000 - 55 * i, -36000, true, i);
  restored.finish();
  restored.finish();
  assert(r.progressive == 1 && r.carried == 110000 && r.run.bands[1] == 20);
  assert(r.fatigue == 200 && r.run.highRuns == 1 && !r.run.sprints);
  Running speed;
  int x = 0;
  for (int i = 0; i <= 40; ++i) {
    if (i) x += i <= 10 ? 50 : i <= 20 ? 53 : i <= 30 ? 56 : 52;
    speed.sample(i, x, 0);
  }
  assert(speed.accelerations == 1 && speed.decelerations == 1 && speed.highRuns == 1);
  FormationBounds b;
  b.add(1, 35000, -10000, true);
  b.add(1, 25000, 10000, true);
  b.add(1, -5000, 0, false);
  Shape shape;
  shape.sample(b);
  shape.sample(FormationBounds{});
  assert(shape.samples == 1 && shape.lineSamples == 1 && shape.height == 2500);
  assert(shape.width == 2000 && shape.depth == 4000);
  Possession pass;
  pass.current = BallSample::capture(20, 0, false, 10, 1);
  pass.contact(1, "Pass", 1, DefenseTracker::Deliberate, true);
  Snapshot state;
  pass.process(&state);
  state.reading = true;
  Possession resumed;
  resumed.process(&state);
  resumed.end(true);
  const auto& attempt = resumed.movement[0].passes.at(0);
  assert(attempt.nearby && attempt.third(0) == 2 && attempt.third(1) == 0);
}

void reportRules() {
  Possession play;
  ShotTracker shots;
  std::array<SpatialHalf, 2> space{};
  std::vector<Event> events{{"Shot", 0, 0, -1, 10, 1}, {"Goal", 0, 0, -1, 20, 2}};
  Totals totals[2];
  ReportCheck check{play, shots, space, events, 30, 3};
  check.roster[0] = {0, 30, false, 1, 1};
  check.roster[1].entered = 0;
  check.roster[max_squad].entered = 0;
  BallSample start{40000, 0, 10, 1}, finish{55000, 0, 20, 2};
  shots.attempts[0].push_back({0, 0, ShotAttempt::Goal, 0, 0, start});
  shots.players[0].onTarget = shots.players[0].insideBox = 1;
  auto& m = play.movement[0];
  m.phases.push_back({start, finish, 0, 1, 1, 0});
  auto verify = [&] { check.verify(totals); };
  verify();
  rejects([&] { shots.players[0].insideBox = 0; verify(); });
  shots.players[0].insideBox = 1;
  rejects([&] { m.phases[0].goal = 0; verify(); });
  m.phases[0].goal = 1;
  rejects([&] { shots.attempts[0][0].phase = 1; verify(); });
  shots.attempts[0][0].phase = 0;
  rejects([&] { space[0].players[0].heat[0] = 1; verify(); });
  space[0].players[0].heat[0] = 0;
  rejects([&] { space[0].players[0].run.sprints = 1; verify(); });
  space[0].players[0].run.sprints = 0;
  rejects([&] { play.defense.players[0].won = 1; verify(); });
  play.defense.players[0].won = 0;
  rejects([&] { events.push_back({"Foul", 1, 3, -1, 30, 3}); verify(); });
  events.pop_back();
  auto& pass = play.players[1];
  pass.touches = pass.attempts = pass.failed = 1;
  m.passes.push_back({1, -1, PassAttempt::OpponentControl, start, finish});
  rejects(verify);
  play.movement[1].phases.push_back({finish, finish, 1});
  m.turnovers.push_back({1, 0, Turnover::FailedPass, start, finish, 0});
  verify();
  rejects([&] { m.turnovers[0].opponentPhase = 1; verify(); });
  m.turnovers[0].opponentPhase = 0;
  rejects([&] { check.roster[1].entered = 11; verify(); });
  check.roster[1].entered = 0;
  rejects([&] { ++pass.completed; verify(); });
}

int main() {
  testCoach();
  teamShapeRules();
  ballFlightRules();
  reportRules();
  spatialRules();
  movementRules();
  defenseRules();
  shotRules();
  interventionRules();
  contestRules();
  attackRules();
  possessionRules();
  contestedPass();
  interruptedControl();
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
