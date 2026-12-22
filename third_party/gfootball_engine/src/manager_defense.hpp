#pragma once

namespace manager {
struct Defense {
  int tackles = 0, interceptions = 0, clearances = 0;
  int takeOnsWon = 0, dribbledPast = 0, aerialWon = 0, aerialLost = 0;
  int won = 0, lost = 0, unresolved = 0;

  template<class State> void process(State* s) {
    for (int* n : {&tackles, &interceptions, &clearances, &takeOnsWon, &dribbledPast, &aerialWon, &aerialLost, &won, &lost, &unresolved})
      s->process(*n);
  }

  void add(const Defense& p) {
    tackles += p.tackles;
    interceptions += p.interceptions;
    clearances += p.clearances;
    takeOnsWon += p.takeOnsWon;
    dribbledPast += p.dribbledPast;
    aerialWon += p.aerialWon;
    aerialLost += p.aerialLost;
    won += p.won;
    lost += p.lost;
    unresolved += p.unresolved;
  }
};

// A defender can be beaten without ever starting a tackle animation.
// Track one uninterrupted carrier and each opposing registration separately.
struct TakeOnTracker {
  struct Encounter {
    int tick = -1, start = -1, origin = 0, close = 0, counted = 0;
  };
  std::array<Encounter, max_squad> rivals{};
  int carrier = -1, last = -1;

  template<class State> void process(State* s) {
    s->process(carrier);
    s->process(last);
    require(carrier >= -1 && carrier < 2 * max_squad, "invalid take-on carrier");
    for (auto& r : rivals)
      for (int* n : {&r.tick, &r.start, &r.origin, &r.close, &r.counted}) s->process(*n);
  }

  void beginStep(int actor, int tick) {
    if (actor != carrier || tick != last + 1) rivals = {};
    carrier = actor;
    last = tick;
  }

  bool sample(int other, int x, int y, int otherX, int otherY) {
    if (carrier < 0 || carrier / max_squad == other / max_squad) return false;
    auto& r = rivals[other % max_squad];
    if (r.counted) return false;
    const int direction = carrier / max_squad == 0 ? 1 : -1;
    const int gap = direction * (otherX - x);
    const int lateral = std::abs(otherY - y);
    if (std::abs(gap) > 3000 || lateral > 3000 || gap * gap + lateral * lateral > 9000000)
      return false;
    if (r.tick != last - 1 || last - r.start > 150) r = {};
    r.tick = last;
    if (r.start < 0) {
      if (gap < 500 || lateral > 2000) return false;
      r.start = last;
      r.origin = x;
    }
    if (gap * gap + lateral * lateral <= 2250000) r.close = 1;
    if (!r.close || gap > -500 || direction * (x - r.origin) < 1000) return false;
    r.counted = 1;
    return true;
  }
};

// A ground duel belongs to both participants. A pass in flight has no carrier.
struct DefenseTracker {
  enum Touch { Passive, Deliberate, Challenge, Clearance };
  std::array<Defense, 2 * max_squad> players{};
  int carrier = -1, challenger = -1, opponent = -1, touched = 0;
  int interceptor = -1, clearing = -1, age = 0, ambiguous = 0, sinceControl = 0;

  int lastAerial = -100;
  TakeOnTracker takeOns;

  static int side(int id) { return id / max_squad; }

  template<class State> void process(State* s) {
    takeOns.process(s);
    for (auto& p : players) p.process(s);
    for (int* n : {&carrier, &challenger, &opponent, &touched,
                   &interceptor, &clearing, &age, &ambiguous, &sinceControl, &lastAerial}) s->process(*n);
    for (int id : {carrier, challenger, opponent, interceptor, clearing})
      require(id >= -1 && id < 2 * max_squad, "invalid defense actor");
    require((challenger < 0 && opponent < 0) ||
            (challenger >= 0 && opponent >= 0 && side(challenger) != side(opponent)),
            "invalid duel");
  }

  // The first elevated touch wins the aerial, independent of who collects
  // the second ball. Suppress duplicate callbacks for the same contest.
  static bool contests(float distance, float height, int frames) {
    return distance <= 2 && height >= 1.5f && std::abs(frames) <= 10;
  }

  void aerial(int actor, int other, int tick) {
    if (tick - lastAerial <= 20) return;
    lastAerial = tick;
    if (other < 0 || side(actor) == side(other)) return;
    ++players[actor].aerialWon;
    ++players[other].aerialLost;
  }

  bool resolve(int winner = -1) {
    if (challenger < 0) return false;
    bool tackle = false;
    if (winner < 0 || ambiguous || (!touched && winner == side(challenger))) {
      ++players[challenger].unresolved;
      ++players[opponent].unresolved;
    } else if (winner == side(challenger) && touched) {
      ++players[challenger].won;
      ++players[challenger].tackles;
      tackle = true;
      ++players[opponent].lost;
    } else {
      ++players[opponent].won;
      ++players[challenger].lost;
    }
    challenger = opponent = -1;
    touched = age = ambiguous = 0;
    return tackle;
  }

  void start(int actor) {
    if (carrier < 0 || side(actor) == side(carrier)) return;
    if (challenger >= 0) {
      if (challenger != actor) ambiguous = 1;
      return;
    }
    challenger = actor;
    opponent = carrier;
  }

  void touch(int actor, Touch action, int passer) {
    if (actor != takeOns.carrier) takeOns.carrier = -1;
    clearing = action == Clearance ? actor : -1;
    if (passer >= 0) {
      // Credit the player who cut the pass, even if a teammate gathers it.
      if (side(passer) == side(actor)) interceptor = -1;
      else if (interceptor < 0 && action != Passive) interceptor = actor;
      return;
    }
    if (action == Challenge) start(actor);
    if (challenger < 0) return;
    if (actor == challenger && action == Challenge) touched = 1;
    else if (actor != opponent && actor != challenger) ambiguous = 1;
  }

  bool control(int actor) {
    bool tackle = false;
    if (interceptor >= 0 && side(actor) == side(interceptor))
      ++players[interceptor].interceptions;
    interceptor = -1;
    if (challenger >= 0) {
      if (touched) tackle = resolve(side(actor));
      else if (actor != opponent) resolve();
    }
    carrier = actor;
    sinceControl = 0;
    return tackle;
  }

  void release() {
    resolve();
    carrier = -1;
  }

  void stop() {
    takeOns.carrier = -1;
    release();
    interceptor = clearing = -1;
  }

  // Only an executed emergency command inside the box can open a clearance.
  // Require the committed ball to leave through the upfield edge before
  // another touch. Lateral exits and predicted flights are insufficient.
  void advance(float homeX, float y, float pitch, bool animationActive, int exclusive) {
    if (carrier >= 0 && ++sinceControl > 30) carrier = -1;
    if (std::abs(y) > 20.15f) clearing = -1;
    if (clearing >= 0 && (side(clearing) == 0 ? -homeX : homeX) < pitch - 16.5f) {
      ++players[clearing].clearances;
      clearing = -1;
    }
    if (challenger < 0) return;
    if (++age > 150) resolve();
    else if (!animationActive && !touched)
      resolve(exclusive == opponent ? side(opponent) : -1);
  }
};
}  // namespace manager
