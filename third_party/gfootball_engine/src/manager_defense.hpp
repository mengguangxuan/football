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

// A duel belongs to both participants. A pass in flight has no carrier.
struct DefenseTracker {
  enum Touch { Passive, Deliberate, Challenge, Clearance };
  std::array<Defense, 2 * max_squad> players{};
  int carrier = -1, challenger = -1, opponent = -1, touched = 0;
  int interceptor = -1, clearing = -1, age = 0, ambiguous = 0, sinceControl = 0;

  int lastAerial = -100, intervened = 0;
  int facing = 0, startX = 0, passed = 0;

  static int side(int id) { return id / max_squad; }

  template<class State> void process(State* s) {
    for (auto& p : players) p.process(s);
    for (int* n : {&carrier, &challenger, &opponent, &touched,
                   &interceptor, &clearing, &age, &ambiguous, &sinceControl, &facing, &startX, &passed, &lastAerial, &intervened}) s->process(*n);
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

  // Compare both players on the same completed physics step. Shielding
  // the ball or a defender retreating alone does not constitute a take-on.
  void positions(float attackerX, float defenderX, float lateralGap) {
    if (challenger < 0) return;
    const int direction = side(opponent) == 0 ? 1 : -1;
    const int forward = int(std::lround(direction * attackerX * 1000));
    const int gap = int(std::lround(direction * (defenderX - attackerX) * 1000));
    if (!age) {
      facing = gap >= 500 && gap <= 3000 && std::abs(lateralGap) <= 2;
      startX = forward;
    }
    passed = facing && gap <= -500 && forward >= startX + 1000;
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
      if (!intervened && passed) {
        ++players[opponent].takeOnsWon;
        ++players[challenger].dribbledPast;
      }
      ++players[challenger].lost;
    }
    challenger = opponent = -1;
    touched = age = ambiguous = facing = startX = passed = intervened = 0;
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
    clearing = action == Clearance ? actor : -1;
    if (passer >= 0) {
      // Credit the player who cut the pass, even if a teammate gathers it.
      if (side(passer) == side(actor)) interceptor = -1;
      else if (interceptor < 0 && action != Passive) interceptor = actor;
      return;
    }
    if (action == Challenge) start(actor);
    if (challenger < 0) return;
    if (actor == challenger) intervened = 1;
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
