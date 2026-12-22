#pragma once

#include <cmath>

namespace manager {
struct Shooting {
  int onTarget = 0, offTarget = 0, blocked = 0, unresolved = 0;
  int woodwork = 0, blocks = 0, held = 0, parried = 0;

  template<class State> void process(State* s) {
    for (int* n : {&onTarget, &offTarget, &blocked, &unresolved,
                   &woodwork, &blocks, &held, &parried}) s->process(*n);
  }

  void add(const Shooting& p) {
    onTarget += p.onTarget;
    offTarget += p.offTarget;
    blocked += p.blocked;
    unresolved += p.unresolved;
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

struct ShotTracker {
  enum Contact { None, Block, Hold, Parry, Uncertain };
  std::array<Shooting, 2 * max_squad> players{};
  int shooter = -1, defender = -1, contact = None, projected = 0, frame = 0;

  template<class State> void process(State* s) {
    for (auto& p : players) p.process(s);
    for (int* n : {&shooter, &defender, &contact, &projected, &frame}) s->process(*n);
    for (int actor : {shooter, defender})
      require(actor >= -1 && actor < 2 * max_squad, "invalid shot actor");
    require(contact >= None && contact <= Uncertain &&
            (contact == None || defender >= 0), "invalid shot contact");
  }

  void begin(int actor, bool target) {
    finish(false);
    shooter = actor;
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
    if (contact == None) {
      defender = actor;
      contact = Possession::team(actor) == Possession::team(shooter) || frame
          ? Uncertain : action;
    } else if (actor != defender || action != contact) contact = Uncertain;
  }

  void goal(int scorer) {
    if (shooter < 0) return;
    if (shooter == scorer) ++players[shooter].onTarget;
    else ++players[shooter].unresolved;
    shooter = -1;
  }

  // A whistle or period boundary may interrupt a ball still in flight.
  void interrupt() {
    if (shooter >= 0) ++players[shooter].unresolved;
    shooter = -1;
  }

  void finish(bool out) {
    if (shooter < 0) return;
    auto& shot = players[shooter];
    if (projected && (contact == Hold || contact == Parry)) {
      ++shot.onTarget;
      if (contact == Hold) ++players[defender].held;
      else ++players[defender].parried;
    } else if (projected && contact == Block) {
      ++shot.blocked;
      ++players[defender].blocks;
    } else if (contact == None && (out || frame)) ++shot.offTarget;
    else ++shot.unresolved;
    shooter = -1;
  }
};
}  // namespace manager
