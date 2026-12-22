#pragma once

namespace manager {
// Match clock and physics tick differ during stoppages. Store the actual
// location in millimetres, never the normalized replay coordinates.
struct BallSample {
  int x = 0, y = 0, ms = 0, tick = 0;
  static BallSample capture(float x, float y, bool mirrored, int ms, int tick) {
    const int scale = mirrored ? -1000 : 1000;
    return {int(std::lround(x * scale)), int(std::lround(y * scale)), ms, tick};
  }
  int forward(int side) const { return side == 0 ? x : -x; }
  bool finalThird(int side) const { return 3 * forward(side) >= 55000; }
  bool box(int side) const { return forward(side) >= 38500 && std::abs(y) <= 20150; }

  template<class State> void process(State* s) {
    for (int* n : {&x, &y, &ms, &tick}) s->process(*n);
    require(x >= -100000 && x <= 100000 && y >= -100000 && y <= 100000 &&
            ms >= 0 && ms <= 5400000 && tick >= 0, "invalid ball sample");
  }
};

struct PassAttempt {
  enum Result { Completed, OpponentControl, SelfRecovery, Out, Offside, Unresolved };
  int passer, receiver, result;
  BallSample start, finish;
  int nearby = 0;

  int third(int side) const {
    return start.finalThird(side) ? 2 : 3 * start.forward(side) >= -55000 ? 1 : 0;
  }

  template<class State> void process(State* s) {
    for (int* n : {&passer, &receiver, &result, &nearby}) s->process(*n);
    start.process(s);
    finish.process(s);
    require((nearby == 0 || nearby == 1) && passer >= 0 && passer < max_squad && result >= Completed && result <= Unresolved &&
            (result == Completed ? receiver >= 0 && receiver < max_squad && receiver != passer
                                 : receiver == -1), "invalid saved pass");
  }
};

struct Turnover {
  enum Cause { Interception, FailedPass, Tackle, Clearance, Unknown };
  int lostBy, recoveredBy, cause;
  BallSample loss, recovery;

  template<class State> void process(State* s) {
    for (int* n : {&lostBy, &recoveredBy, &cause}) s->process(*n);
    loss.process(s);
    recovery.process(s);
    require(lostBy >= 0 && lostBy < max_squad && recoveredBy >= 0 && recoveredBy < max_squad &&
            cause >= Interception && cause <= Unknown, "invalid saved turnover");
  }
};

struct BallMovement {
  std::vector<PassAttempt> passes;
  std::vector<Turnover> turnovers;

  template<class State, class T> static void rows(State* s, std::vector<T>& items) {
    int count = items.size();
    s->process(count);
    require(count >= 0 && count <= 200000, "invalid movement count");
    items.resize(count);
    for (auto& item : items) item.process(s);
  }

  template<class State> void process(State* s) {
    rows(s, passes);
    rows(s, turnovers);
  }
};
}  // namespace manager
