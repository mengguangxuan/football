#pragma once

#include <array>
#include <cstring>
#include "manager_defense.hpp"
#include "manager_movement.hpp"

namespace manager {
// Only stable registration indices cross a snapshot. No simulation pointers.
struct Passing {
  int touches = 0, attempts = 0, completed = 0, failed = 0, unresolved = 0;
  int keyPasses = 0, assists = 0;
  int forward = 0, progressive = 0, finalThirdEntries = 0, boxEntries = 0;
  int lastTouchTick = -1;

  void complete(int side, const BallSample& from, const BallSample& to) {
    ++completed;
    const int gain = to.forward(side) - from.forward(side);
    forward += gain > 0;
    progressive += gain >= 10000;
    finalThirdEntries += !from.finalThird(side) && to.finalThird(side);
    boxEntries += !from.box(side) && to.box(side);
  }

  template<class State> void process(State* s) {
    for (int* n : {&touches, &attempts, &completed, &failed, &unresolved,
                   &keyPasses, &assists, &forward, &progressive, &finalThirdEntries, &boxEntries, &lastTouchTick}) s->process(*n);
  }

  void add(const Passing& p) {
    touches += p.touches;
    attempts += p.attempts;
    completed += p.completed;
    forward += p.forward;
    progressive += p.progressive;
    finalThirdEntries += p.finalThirdEntries;
    boxEntries += p.boxEntries;
    failed += p.failed;
    unresolved += p.unresolved;
    keyPasses += p.keyPasses;
    assists += p.assists;
  }
};

struct Possession {
  DefenseTracker defense;
  static int id(int side, int index) {
    require(side >= 0 && side < 2 && index >= 0 && index < max_squad, "invalid possession actor");
    return side * max_squad + index;
  }
  static int team(int actor) { return actor / max_squad; }
  std::array<Passing, 2 * max_squad> players{};
  std::array<int, 2> controlled{};
  std::array<BallMovement, 2> movement;
  BallSample lastControl, current;
  int controller = -1, emergency = 0, nearby = 0, cross = 0, throughTarget = -1;
  int live = 0, contested = 0, loose = 0, releaseTick = -1;
  int lastExclusive = -1;
  int owner = -1, passer = -1, provider = -1, receiver = -1, shooter = -1, assist = -1;

  template<class State> void process(State* s) {
    defense.process(s);
    for (auto& m : movement) m.process(s);
    lastControl.process(s);
    s->process(controller);
    s->process(emergency);
    s->process(nearby);
    s->process(cross);
    s->process(throughTarget);
    require(throughTarget >= -1 && throughTarget < max_squad, "invalid through target");
    current.process(s);
    for (auto& p : players) p.process(s);
    for (int* n : {&controlled[0], &controlled[1],
                   &live, &contested, &loose, &releaseTick, &owner, &passer, &provider,
                   &receiver, &shooter, &assist, &lastExclusive}) s->process(*n);
    for (int actor : {controller, passer, provider, receiver, shooter, assist, lastExclusive})
      require(actor >= -1 && actor < 2 * max_squad, "invalid saved possession actor");
    require(owner < 0 || (owner < 2 && !movement[owner].phases.empty()), "missing active phase");
    require(owner >= -1 && owner < 2 && (owner < 0 ? controller < 0 : controller >= 0 && team(controller) == owner),
            "invalid saved possession team");
  }

  void control(int actor) {
    const bool intercepted = defense.interceptor >= 0 && team(defense.interceptor) == team(actor);
    const bool tackled = defense.control(actor);
    int side = team(actor);
    // Credit the first exclusive sample once the same player confirms it.
    if (lastExclusive == actor && loose > 0) {
      --loose;
      ++controlled[side];
    }
    lastExclusive = -1;
    if (owner == side) controlled[side] += loose;
    else {
      contested += loose;
      const bool recovery = owner >= 0 && shooter < 0;
      if (owner >= 0) movement[owner].phases.back().finish = current;
      if (recovery) {
        const auto cause = passer >= 0 ? (intercepted ? Turnover::Interception : Turnover::FailedPass)
            : tackled ? Turnover::Tackle : emergency ? Turnover::Clearance : Turnover::Unknown;
        movement[owner].turnovers.push_back({controller % max_squad, actor % max_squad,
                                             cause, lastControl, current, int(movement[side].phases.size())});
      }
      movement[side].phases.push_back({current, current, recovery});
    }
    movement[side].phases.back().control(side, current);
    loose = 0;
    owner = side;
    if (actor != receiver) provider = receiver = -1;
    if (passer >= 0) {
      if (team(passer) == side && actor != passer) {
        players[passer].complete(side, lastControl, current);
        movement[side].passes.push_back({passer % max_squad, actor % max_squad,
                                         PassAttempt::Completed, lastControl, current, nearby, cross, throughTarget});
        provider = passer;
        receiver = actor;
      } else {
        ++players[passer].failed;
        movement[team(passer)].passes.push_back({passer % max_squad, -1,
            actor == passer ? PassAttempt::SelfRecovery : PassAttempt::OpponentControl, lastControl, current, nearby, cross, throughTarget});
      }
      passer = -1;
    }
    shooter = assist = -1;
    controller = actor;
    lastControl = current;
    emergency = 0;
  }

  // Called after the referee has processed the contact, including offside.
  void contact(int actor, const char* kind, int tick,
               DefenseTracker::Touch action = DefenseTracker::Deliberate, bool close = false, bool crossing = false, int intended = -1) {
    auto& p = players[actor];
    if (p.lastTouchTick != tick) {
      p.lastTouchTick = tick;
      ++p.touches;
    } else if (releaseTick == tick && (passer == actor || shooter == actor)) return;
    defense.touch(actor, action, passer);
    if (action == DefenseTracker::Clearance) {
      control(actor);
      emergency = 1;
      defense.release();
      provider = receiver = -1;
    } else if (!std::strcmp(kind, "Pass")) {
      control(actor);
      ++p.attempts;
      defense.release();
      releaseTick = tick;
      passer = actor;
      nearby = close;
      cross = crossing;
      throughTarget = intended;
      provider = receiver = -1;
    } else if (!std::strcmp(kind, "Shot")) {
      control(actor);
      defense.release();
      releaseTick = tick;
      shooter = actor;
      if (receiver == actor && provider >= 0) {
        assist = provider;
        ++players[provider].keyPasses;
        movement[team(provider)].passes.back().keyPass = 1;
      }
      provider = receiver = -1;
    }
  }

  // Sample both teams after their updates. An AI proximity flag can
  // overlap an opponent's or flicker for one tick after a deflection.
  void step(int actor, bool disputed = false, bool retained = false) {
    ++live;
    if (retained) {
      require(actor >= 0, "missing ball retainer");
      control(actor);
      ++controlled[team(actor)];
    } else if (disputed) {
      contested += loose + 1;
      loose = 0;
      lastExclusive = -1;
    } else if (actor < 0 ||
               ((actor == passer || actor == shooter) && players[actor].lastTouchTick <= releaseTick)) {
      lastExclusive = -1;
      ++loose;
    } else if (actor != lastExclusive) {
      lastExclusive = actor;
      ++loose;
    } else {
      control(actor);
      ++controlled[team(actor)];
      lastExclusive = actor;
    }
  }

  int recordShot(int side) {
    if (owner != side) return -1;  // e.g. a whistle on the release step
    auto& phases = movement[side].phases;
    ++phases.back().shots;
    return int(phases.size()) - 1;
  }

  void goal(int scorer, int scoringSide = -1) {
    if (owner >= 0 && owner == scoringSide) movement[owner].phases.back().goal = 1;
    if (scorer >= 0 && shooter == scorer && assist >= 0) {
      ++players[assist].assists;
      movement[team(assist)].passes.back().assist = 1;
    }
    end(false);
  }

  // The referee has ruled out a legal reception. A pending pass by the
  // other side cannot be attributed to the offside player.
  void offside(int side) {
    end(passer >= 0 && team(passer) == side, true);
  }

  void end(bool failed, bool offside = false) {
    if (owner >= 0) movement[owner].phases.back().finish = current;
    defense.stop();
    if (passer >= 0) {
      const auto result = failed ? (offside ? PassAttempt::Offside : PassAttempt::Out) : PassAttempt::Unresolved;
      movement[team(passer)].passes.push_back({passer % max_squad, -1, result, lastControl, {}, nearby, cross, throughTarget});
      if (failed) ++players[passer].failed;
      else ++players[passer].unresolved;
    }
    contested += loose;
    loose = 0;
    emergency = 0;
    controller = lastExclusive = owner = passer = provider = receiver = shooter = assist = -1;
  }
};
}  // namespace manager
