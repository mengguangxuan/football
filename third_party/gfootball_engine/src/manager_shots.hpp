#pragma once

#include <cmath>

namespace manager {
struct Shooting {
  int onTarget = 0, offTarget = 0, blocked = 0, unresolved = 0;
  int insideBox = 0, multiDefender = 0, goalLineBlocks = 0;
  int woodwork = 0, blocks = 0, held = 0, parried = 0;

  template<class State> void process(State* s) {
    for (int* n : {&onTarget, &offTarget, &blocked, &unresolved,
                   &insideBox, &multiDefender, &goalLineBlocks, &woodwork, &blocks, &held, &parried}) s->process(*n);
  }

  void add(const Shooting& p) {
    onTarget += p.onTarget;
    offTarget += p.offTarget;
    blocked += p.blocked;
    unresolved += p.unresolved;
    insideBox += p.insideBox;
    multiDefender += p.multiDefender;
    goalLineBlocks += p.goalLineBlocks;
    woodwork += p.woodwork;
    blocks += p.blocks;
    held += p.held;
    parried += p.parried;
  }
};

// Read the existing trajectory at release. Reject grazes and side-net entries.
// A missing crossing supplies no evidence for a save or a block.
template<class Predict>
bool clearTarget(Predict predict, int horizon, int direction, float pitch, float line) {
  const float plane = pitch + line + 0.11f;
  auto a = predict(0);
  for (int t = 10; t < horizon; t += 10) {
    auto b = predict(t);
    float x = direction * a.coords[0], next = direction * b.coords[0];
    if (x >= pitch - 0.18f &&
        (std::abs(a.coords[1]) >= 3.7f - 0.18f || a.coords[2] >= 2.5f - 0.18f))
      return false;
    if (x < plane && next >= plane) {
      float f = (plane - x) / (next - x);
      float y = a.coords[1] + f * (b.coords[1] - a.coords[1]);
      float z = a.coords[2] + f * (b.coords[2] - a.coords[2]);
      return std::abs(y) < 3.7f - 0.18f && z >= 0 && z < 2.5f - 0.18f;
    }
    a = b;
  }
  return false;
}

struct ShotAttempt {
  enum Outcome { Goal, Held, Parried, Blocked, OffTarget, Unresolved };
  int shooter, phase, result, woodwork, multiple;
  BallSample start;
  template<class State> void process(State* s) {
    for (int* n : {&shooter, &phase, &result, &woodwork, &multiple}) s->process(*n);
    start.process(s);
    require(shooter >= 0 && shooter < max_squad && result >= Goal && result <= Unresolved &&
            phase >= -1, "invalid shot detail");
  }
};

// Millimetres, looking at the goal from the pitch. Positive is right.
struct GoalCrossing {
  int side, ms, tick, offset, height, keeper, keeperOffset, keeperDepth;
  int nearestGap, nearestHeight;
  template<class State> void process(State* s) {
    for (int* n : {&side, &ms, &tick, &offset, &height, &keeper, &keeperOffset,
                   &keeperDepth, &nearestGap, &nearestHeight}) s->process(*n);
    require((side == 0 || side == 1) && ms >= 0 && ms <= 5400000 && tick >= 0 &&
            offset >= -3700 && offset <= 3700 && height >= 0 && height <= 2500 &&
            keeper >= -1 && keeper < max_squad && nearestGap >= -1, "invalid goal crossing");
  }
};

struct ShotTracker {
  std::vector<GoalCrossing> crossings;
  int nearestGap = -1, nearestHeight = 0;
  std::array<std::vector<ShotAttempt>, 2> attempts;
  BallSample release;
  int phase = -1;
  enum Contact { None, Block, Hold, Parry, Uncertain };
  std::array<Shooting, 2 * max_squad> players{};
  int firstOpponent = -1, multiple = 0, redirectedOnTarget = 0, lineBlock = 0;
  int shooter = -1, defender = -1, contact = None, projected = 0, frame = 0;

  template<class State> void process(State* s) {
    for (auto& p : players) p.process(s);
    for (auto& rows : attempts) BallMovement::rows(s, rows);
    BallMovement::rows(s, crossings);
    s->process(nearestGap);
    s->process(nearestHeight);
    release.process(s);
    s->process(phase);
    for (int* n : {&shooter, &defender, &contact, &projected, &frame, &firstOpponent, &multiple, &redirectedOnTarget, &lineBlock}) s->process(*n);
    for (int actor : {shooter, defender, firstOpponent})
      require(actor >= -1 && actor < 2 * max_squad, "invalid shot actor");
    require(contact >= None && contact <= Uncertain &&
            (contact == None || defender >= 0), "invalid shot contact");
  }

  void begin(int actor, bool target, const BallSample& at = {}, int phaseIndex = -1) {
    finish(false);
    shooter = actor;
    nearestGap = -1;
    nearestHeight = 0;
    release = at;
    phase = phaseIndex;
    players[actor].insideBox += at.box(Possession::team(actor));
    firstOpponent = -1;
    multiple = redirectedOnTarget = lineBlock = 0;
    defender = -1;
    contact = None;
    projected = target;
    frame = 0;
  }

  void hitFrame(int attackingSide) {
    if (shooter >= 0 && Possession::team(shooter) == attackingSide && !frame) {
      ++players[shooter].woodwork;
      frame = 1;
    }
  }

  void intervene(int actor, Contact action) {
    if (shooter < 0) return;
    const bool opponent = Possession::team(actor) != Possession::team(shooter);
    if (opponent && firstOpponent < 0) firstOpponent = actor;
    if (opponent && actor != firstOpponent && !multiple) {
      ++players[shooter].multiDefender;
      multiple = 1;
    }
    if (contact == None || redirectedOnTarget) {
      defender = actor;
      contact = !opponent || frame ? Uncertain : action;
      lineBlock = redirectedOnTarget = 0;
    } else if (actor == defender && contact == Parry && action == Hold) {
      contact = Hold;
    } else if (actor != defender || action != contact) contact = Uncertain;
  }

  // Called once after all body collisions in the step, with the final
  // rebound velocity and recomputed flight. Never split a shared impact.
  void rebound(float forwardX, float y, float z, float forwardVelocity, bool stillOnTarget) {
    if (shooter < 0 || !projected || frame || contact != Block) return;
    redirectedOnTarget = stillOnTarget;
    lineBlock = !stillOnTarget && forwardVelocity < 0 && forwardX >= 54 && forwardX <= 55 &&
                std::abs(y) < 3.52f && z >= 0 && z < 2.32f;
  }

  void resolve(ShotAttempt::Outcome result) {
    if (shooter < 0) return;
    auto& shot = players[shooter];
    attempts[Possession::team(shooter)].push_back(
        {shooter % max_squad, phase, result, frame, multiple, release});
    switch (result) {
      case ShotAttempt::Goal: ++shot.onTarget; break;
      case ShotAttempt::Held: ++shot.onTarget; ++players[defender].held; break;
      case ShotAttempt::Parried: ++shot.onTarget; ++players[defender].parried; break;
      case ShotAttempt::Blocked:
        ++shot.blocked;
        ++players[defender].blocks;
        players[defender].goalLineBlocks += lineBlock;
        break;
      case ShotAttempt::OffTarget: ++shot.offTarget; break;
      case ShotAttempt::Unresolved: ++shot.unresolved; break;
    }
    shooter = -1;
  }

  void goal(int scorer) {
    resolve(shooter == scorer ? ShotAttempt::Goal : ShotAttempt::Unresolved);
  }

  void interrupt() { resolve(ShotAttempt::Unresolved); }

  void finish(bool out) {
    if (shooter < 0) return;
    if (projected && contact == Hold) resolve(ShotAttempt::Held);
    else if (projected && contact == Parry) resolve(ShotAttempt::Parried);
    else if (projected && contact == Block && !redirectedOnTarget) resolve(ShotAttempt::Blocked);
    else if (contact == None && (out || frame)) resolve(ShotAttempt::OffTarget);
    else interrupt();
  }
};
}  // namespace manager
