#pragma once
#include "manager_rules.hpp"
#include <set>

namespace manager {
// Check the authoritative records before exporting any rows. Team totals,
// networks and pass groups are derived from these records in the binding.
struct ReportCheck {
  const Possession& play;
  const ShotTracker& shots;
  const std::array<SpatialHalf, 2>& spatial;
  const std::vector<Event>& events;
  int ms, tick;
  std::array<Appearance, 2 * max_squad> roster{};

  void sample(const BallSample& p) const {
    require(p.tick > 0 && p.tick <= tick && p.ms >= 0 && p.ms <= ms &&
            p.x >= -100000 && p.x <= 100000 && p.y >= -100000 && p.y <= 100000,
            "invalid report sample");
  }

  static bool same(const BallSample& a, const BallSample& b) {
    return a.x == b.x && a.y == b.y && a.tick == b.tick && a.ms == b.ms;
  }

  static bool ordered(const BallSample& a, const BallSample& b) {
    return a.ms <= b.ms && a.tick <= b.tick;
  }

  void active(int side, int index, const BallSample& at) const {
    sample(at);
    const auto& a = roster[Possession::id(side, index)];
    require(a.entered >= 0 && a.entered <= at.ms && (a.left < 0 || a.left >= at.ms),
            "report action outside appearance");
  }

  static void space(const PlayerSpace& p) {
    long long heat = 0;
    for (int n : p.heat) {
      require(n >= 0, "negative heat");
      heat += n;
    }
    const auto& r = p.run;
    require(heat == p.samples && p.fatigue >= 0 && p.fatigue <= 1000000 &&
            p.carried >= 0 && p.carried <= r.distance && p.progressive >= 0 &&
            r.distance <= 1500LL * p.samples, "invalid player space");
    require(r.jumps >= 0 && r.peak >= 0 && r.peak <= 15000 &&
            r.bands[0] >= 0 && r.bands[1] >= 0 && r.bands[2] >= 0 &&
            10LL * (0LL + r.bands[0] + r.bands[1] + r.bands[2]) <= p.samples &&
            r.highRuns >= 0 && r.highRuns <= r.bands[1] + r.bands[2] &&
            r.sprints >= 0 && r.sprints <= r.bands[2] &&
            r.accelerations >= 0 && r.decelerations >= 0, "invalid running bands");
  }

  void positioning(int side) const {
    long long total = 0, shapes = 0, lines = 0;
    for (const auto& half : spatial) {
      const auto& shape = half.teams[side];
      require(shape.width >= 0 && shape.depth >= 0 && shape.samples >= 0 &&
              shape.lineSamples >= 0, "invalid shape");
      shapes += shape.samples;
      lines += shape.lineSamples;
    }
    for (int i = 0; i < max_squad; ++i) {
      int id = Possession::id(side, i);
      long long n = 0;
      for (const auto& half : spatial) {
        space(half.players[id]);
        n += half.players[id].samples;
      }
      require(n <= play.live && (!n || roster[id].entered >= 0), "invalid player sample count");
      total += n;
    }
    require(total <= 11LL * play.live && shapes <= play.live && lines <= play.live,
            "invalid team sample count");
  }

  Passing movement(int side, const Defense& opponent, int goals, int attempts) const {
    const auto& data = play.movement[side];
    const auto& phases = play.movement[1 - side].phases;
    std::array<Passing, max_squad> counts{};
    std::vector<const PassAttempt*> losses;
    for (const auto& p : data.passes) {
      active(side, p.passer, p.start);
      require(p.result >= PassAttempt::Completed && p.result <= PassAttempt::Unresolved,
              "invalid pass outcome");
      if (p.result <= PassAttempt::SelfRecovery) {
        sample(p.finish);
        require(ordered(p.start, p.finish), "reversed pass");
      }
      auto& count = counts[p.passer];
      ++count.attempts;
      if (p.result == PassAttempt::Completed) {
        active(side, p.receiver, p.finish);
        require(p.passer != p.receiver, "self pass");
        count.complete(side, p.start, p.finish);
      } else {
        require(p.receiver == -1, "unexpected receiver");
        if (p.result == PassAttempt::OpponentControl) losses.push_back(&p);
        if (p.result == PassAttempt::Unresolved) ++count.unresolved;
        else ++count.failed;
      }
    }
    Passing team;
    for (int i = 0; i < max_squad; ++i) {
      const auto& p = play.players[Possession::id(side, i)];
      const auto& c = counts[i];
      require(p.attempts == c.attempts && p.completed == c.completed && p.failed == c.failed &&
              p.unresolved == c.unresolved && p.touches >= p.attempts && p.assists >= 0 &&
              p.assists <= p.keyPasses && p.keyPasses <= p.completed &&
              p.forward == c.forward && p.progressive == c.progressive &&
              p.finalThirdEntries == c.finalThirdEntries && p.boxEntries == c.boxEntries,
              "invalid player passing totals");
      if (roster[Possession::id(side, i)].entered >= 0) team.add(p);
      else require(!p.touches, "touch for unused player");
    }
    require(team.assists <= goals && team.keyPasses <= attempts &&
            opponent.interceptions <= team.failed, "invalid team passing totals");
    size_t next = 0, lost = 0;
    int tackles = 0, interceptions = 0;
    for (const auto& t : data.turnovers) {
      active(side, t.lostBy, t.loss);
      active(1 - side, t.recoveredBy, t.recovery);
      while (next < phases.size() && !phases[next].fromTurnover) ++next;
      require(t.cause >= Turnover::Interception && t.cause <= Turnover::Unknown &&
              ordered(t.loss, t.recovery) && next < phases.size() &&
              t.opponentPhase == int(next) && same(t.recovery, phases[next].start),
              "invalid turnover phase");
      ++next;
      tackles += t.cause == Turnover::Tackle;
      interceptions += t.cause == Turnover::Interception;
      if (t.cause == Turnover::Interception || t.cause == Turnover::FailedPass) {
        require(lost < losses.size() && losses[lost]->passer == t.lostBy &&
                same(losses[lost]->start, t.loss) && same(losses[lost]->finish, t.recovery),
                "invalid pass loss");
        ++lost;
      }
    }
    for (; next < phases.size(); ++next) require(!phases[next].fromTurnover, "missing turnover");
    require(lost == losses.size() && tackles == opponent.tackles &&
            interceptions == opponent.interceptions, "missing loss or defensive action");
    return team;
  }

  void attack(int side, const Totals& totals, const Shooting& opponent) const {
    const auto& phases = play.movement[side].phases;
    const auto& attempts = shots.attempts[side];
    std::array<int, max_squad> goals{};
    std::array<Shooting, max_squad> counts{};
    std::vector<int> perPhase(phases.size());
    std::set<int> goalTicks;
    int own = 0, unknown = 0, held = 0, parried = 0, blocked = 0;
    size_t index = 0;
    for (const auto& e : events) {
      if (e.side != side) continue;
      if (e.kind == "Goal" || e.kind == "OwnGoal") {
        goalTicks.insert(e.tick);
        if (e.actor == -1) ++unknown;
        else if (e.kind == "OwnGoal") ++own;
        else ++goals.at(e.actor);
      }
      if (e.kind != "Shot") continue;
      require(index < attempts.size(), "missing shot");
      const auto& s = attempts[index++];
      active(side, s.shooter, s.start);
      require(s.shooter == e.actor && s.start.tick == e.tick && s.start.ms == e.ms &&
              s.result >= ShotAttempt::Goal && s.result <= ShotAttempt::Unresolved,
              "shot disagrees with event");
      if (s.phase == -1) require(s.result == ShotAttempt::Unresolved, "shot missing phase");
      else {
        require(s.phase >= 0 && s.phase < int(phases.size()), "invalid shot phase");
        const auto& p = phases[s.phase];
        require(ordered(p.start, s.start) && ordered(s.start, p.finish) &&
                (s.result != ShotAttempt::Goal || p.goal), "shot outside phase");
        ++perPhase[s.phase];
      }
      auto& c = counts[s.shooter];
      c.onTarget += s.result <= ShotAttempt::Parried;
      c.offTarget += s.result == ShotAttempt::OffTarget;
      c.unresolved += s.result == ShotAttempt::Unresolved;
      c.blocked += s.result == ShotAttempt::Blocked;
      c.woodwork += bool(s.woodwork);
      c.multiDefender += bool(s.multiple);
      c.insideBox += s.start.box(side);
      held += s.result == ShotAttempt::Held;
      parried += s.result == ShotAttempt::Parried;
      blocked += s.result == ShotAttempt::Blocked;
    }
    require(index == attempts.size() && own == totals.ownGoalsFor && unknown == totals.uncredited &&
            held == opponent.held && parried == opponent.parried && blocked == opponent.blocks,
            "invalid shot or goal attribution");
    for (size_t i = 0; i < phases.size(); ++i) {
      const auto& p = phases[i];
      sample(p.start);
      sample(p.finish);
      require(ordered(p.start, p.finish) && (!i || ordered(phases[i-1].finish, p.start)) &&
              p.shots == perPhase[i] && (!p.goal || goalTicks.erase(p.finish.tick) == 1) &&
              (!p.counterAttack || (p.fromTurnover && !p.start.finalThird(side))),
              "invalid attacking phase");
    }
    for (int i = 0; i < max_squad; ++i) {
      const int id = Possession::id(side, i);
      const auto& a = roster[id];
      const auto& s = shots.players[id];
      const auto& c = counts[i];
      require(a.goals == goals[i] && a.shots == c.onTarget + c.offTarget + c.blocked + c.unresolved &&
              s.onTarget == c.onTarget && s.offTarget == c.offTarget && s.blocked == c.blocked &&
              s.unresolved == c.unresolved && s.woodwork == c.woodwork && s.insideBox == c.insideBox &&
              s.multiDefender == c.multiDefender && s.blocks >= s.goalLineBlocks &&
              s.goalLineBlocks >= 0 && s.held >= 0 && s.parried >= 0, "invalid player shooting totals");
    }
  }

  struct Team {
    Defense defense;
    Shooting shooting;
    Passing passing;
    int goals = 0, shots = 0;
  };

  std::array<Team, 2> verify(const Totals (&totals)[2]) const {
    require(play.controlled[0] >= 0 && play.controlled[1] >= 0 && play.contested >= 0 &&
            0LL + play.controlled[0] + play.controlled[1] + play.contested == play.live,
            "invalid possession time");
    int lastMs = 0, lastTick = 0;
    for (const auto& e : events) {
      require(e.ms >= lastMs && e.ms <= ms && e.tick >= lastTick && e.tick <= tick,
              "out of order report event");
      lastMs = e.ms;
      lastTick = e.tick;
      if (e.kind == "HalfTime" || e.kind == "FullTime" || e.kind == "CornerAwarded") continue;
      require(e.side == 0 || e.side == 1, "invalid event side");
      if ((e.kind == "Goal" || e.kind == "OwnGoal") && e.actor == -1) continue;
      const int side = e.kind == "OwnGoal" ? 1 - e.side : e.side;
      require(roster[Possession::id(side, e.actor)].entered >= 0, "event for unused player");
    }
    std::array<Team, 2> teams{};
    for (int side : {0, 1}) {
      positioning(side);
      auto& team = teams[side];
      for (int i = 0; i < max_squad; ++i) {
        const int id = Possession::id(side, i);
        if (roster[id].entered < 0) continue;
        const auto& d = play.defense.players[id];
        require(d.tackles >= 0 && d.tackles <= d.won && d.interceptions >= 0 &&
                d.clearances >= 0 && d.lost >= 0 && d.unresolved >= 0 && d.takeOnsWon >= 0 &&
                d.dribbledPast >= 0 && d.aerialWon >= 0 && d.aerialLost >= 0, "invalid defense");
        team.defense.add(d);
        team.shooting.add(shots.players[id]);
        team.goals += roster[id].goals;
        team.shots += roster[id].shots;
      }
    }
    for (int side : {0, 1}) {
      auto& team = teams[side];
      const auto& d = team.defense;
      const auto& other = teams[1 - side].defense;
      require(d.won == other.lost && d.unresolved == other.unresolved &&
              d.takeOnsWon == other.dribbledPast && d.aerialWon == other.aerialLost,
              "asymmetric duels");
      team.passing = movement(side, other, team.goals, team.shots);
      attack(side, totals[side], teams[1 - side].shooting);
    }
    return teams;
  }
};
}  // namespace manager
