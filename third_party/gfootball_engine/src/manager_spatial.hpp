#pragma once

namespace manager {
// Positions in mm. At most 90000 live steps per half. Accumulate position
// and shape sums in centimetres so the serialized counters fit in int.
struct Running {
  int previousTick = -1, x = 0, y = 0, distance = 0, jumps = 0;
  int steps = 0, window = 0, speed = -1, delta = 0, peak = 0;
  int highRuns = 0, sprints = 0, accelerations = 0, decelerations = 0;
  std::array<int, 3> bands{};

  // Non-overlapping 100 ms windows. Distances in tenths of a millimetre
  // numerically equal mm/s over one window.
  bool sample(int tick, int nextX, int nextY) {
    bool consecutive = previousTick >= 0 && tick == previousTick + 1;
    const int step = int(std::lround(10 * std::hypot(nextX - x, nextY - y)));
    previousTick = tick;
    x = nextX;
    y = nextY;
    if (!consecutive || step > 1500) {
      if (consecutive) ++jumps;
      speed = -1;
      steps = window = delta = 0;
      return false;
    }
    distance += step;
    window += step;
    if (++steps == 10) {
      ++bands[window >= 7000 ? 2 : window >= 5500 ? 1 : 0];
      peak = std::max(peak, window);
      if (window >= 5500 && speed < 5500) ++highRuns;
      if (window >= 7000 && speed < 7000) ++sprints;
      if (speed >= 0) {
        const int change = window - speed;
        if (change >= 300 && delta < 300) ++accelerations;
        if (change <= -300 && delta > -300) ++decelerations;
        delta = change;
      }
      speed = window;
      steps = window = 0;
    }
    return true;
  }

  template<class State> void process(State* s) {
    for (int* n : {&previousTick, &x, &y, &distance, &jumps, &steps, &window,
                   &speed, &delta, &peak, &highRuns, &sprints, &accelerations, &decelerations})
      s->process(*n);
    for (auto& n : bands) s->process(n);
    require(steps >= 0 && steps < 10 && window >= 0 && window <= steps * 1500 &&
            x >= -100000 && x <= 100000 && y >= -100000 && y <= 100000, "invalid running state");
  }
};

struct PlayerSpace {
  Running run;
  int samples = 0, sumX = 0, sumY = 0, fatigue = 0;
  std::array<int, 60> heat{};
  int carrying = 0, carryStart = 0, carried = 0, progressive = 0;

  void endCarry(int side, int lastX) {
    if (carrying && (side == 0 ? 1 : -1) * (lastX - carryStart) >= 10000) ++progressive;
    carrying = 0;
  }

  void sample(int side, int tick, int x, int y, bool controls, int fatigueMillionths) {
    ++samples;
    sumX += int(std::lround(x / 10.0));
    sumY += int(std::lround(y / 10.0));
    fatigue = fatigueMillionths;
    const int d = side == 0 ? 1 : -1;
    const int col = std::max(0, std::min(9, (55000 + d * x) / 11000));
    const int row = std::max(0, std::min(5, (36000 - d * y) / 12000));
    ++heat[row * 10 + col];

    const int before = run.distance, previousX = run.x;
    const bool continuous = run.sample(tick, x, y);
    if (!controls || !continuous) endCarry(side, previousX);
    if (controls) {
      if (carrying) carried += run.distance - before;
      else carryStart = x;
      carrying = 1;
    }
  }

  template<class State> void process(State* s) {
    run.process(s);
    for (int* n : {&samples, &sumX, &sumY, &fatigue, &carrying, &carryStart,
                   &carried, &progressive}) s->process(*n);
    for (auto& n : heat) s->process(n);
  }
};

struct FormationBounds {
  int count = 0, backs = 0, backHeight = 0;
  int minX = 0, maxX = 0, minY = 0, maxY = 0;

  void add(int side, int x, int y, bool back) {
    if (!count++) {
      minX = maxX = x;
      minY = maxY = y;
    }
    minX = std::min(minX, x);
    maxX = std::max(maxX, x);
    minY = std::min(minY, y);
    maxY = std::max(maxY, y);
    if (back) {
      ++backs;
      backHeight += 55000 + (side == 0 ? x : -x);
    }
  }
};

struct Shape {
  int samples = 0, width = 0, depth = 0, lineSamples = 0, height = 0;

  void sample(const FormationBounds& b) {
    if (b.count >= 2) {
      ++samples;
      width += int(std::lround((b.maxY - b.minY) / 10.0));
      depth += int(std::lround((b.maxX - b.minX) / 10.0));
    }
    if (b.backs) {
      ++lineSamples;
      height += int(std::lround(b.backHeight / (10.0 * b.backs)));
    }
  }

  template<class State> void process(State* s) {
    for (int* n : {&samples, &width, &depth, &lineSamples, &height}) s->process(*n);
  }
};

struct SpatialHalf {
  std::array<PlayerSpace, 2 * max_squad> players{};
  std::array<Shape, 2> teams{};

  void finish() {
    for (int i = 0; i < 2 * max_squad; ++i) players[i].endCarry(i / max_squad, players[i].run.x);
  }

  template<class State> void process(State* s) {
    for (auto& p : players) p.process(s);
    for (auto& team : teams) team.process(s);
  }
};
}  // namespace manager
