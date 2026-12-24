#pragma once
#include "rules.hpp"

namespace manager { namespace coach {
struct Point { float x = 0, y = 0; };
struct Run {
  int action = -1, start = 0, reference = -1, second = 0, blocked = 0, rule = -1;
  Point via, end;
  int ahead = 0, outside = 0;
  Point goal() const { return second ? end : via; }
  template<class S> void process(S* s, int n, const Plan& plan) {
    for (int* v : {&action,&start,&reference,&second,&blocked,&rule,&ahead,&outside}) s->process(*v);
    for (float* v : {&via.x,&via.y,&end.x,&end.y}) {
      s->process(*v); require(std::isfinite(*v), "invalid route");
    }
    require(action == -1 || ((action == Overlap || action == DropDeep) &&
        reference >= -1 && reference < n && rule >= 0 && rule < int(plan.rules.size()) &&
        plan.rules[rule].action == action), "invalid saved run");
  }
};
struct Advice {
  int source[Count], bias[Count]{};
  Advice() { std::fill(source, source + Count, -1); }
};
struct TeamState {
  Plan plan;
  Run runs[max_squad];
  int ready[max_squad][2]{};
  Advice advice[max_squad];
  void clear() {
    for (auto& run : runs) run = {};
    for (auto& pair : ready) pair[0] = pair[1] = 0;
    for (auto& a : advice) a = {};
  }
  template<class S> void process(S* s, int n) {
    plan.process(s,n);
    for (int i=0;i<n;++i) {
      runs[i].process(s,n,plan);
      for (auto& step : ready[i]) s->process(step);
    }
  }
};

// Only observations from the last complete tick are used to allocate new runs.
struct Control {
  int owner = -1, player = -1, last = -1, turnover = -1000, flight = -1;
  int candidate = -1, release = -1, lost = -1;
  void touch(int side, int id, bool pass, bool kicked, int tick) {
    if (side != owner || kicked) {
      flight = pass && owner == side ? tick : -1;
      if (flight < 0) owner = -1;
      lost = -1;
      player = candidate = -1;
    }
    release = kicked ? side * max_squad + id : -1;
  }
  void sample(int side, int id, bool disputed, int tick) {
    int key = side < 0 ? -1 : side * max_squad + id;
    if (disputed || release == key) key = -1;
    if (key >= 0 && key == candidate) {
      if (last >= 0 && last != side) turnover = tick + 1;
      last = owner = side; player = id; flight = lost = -1;
    } else if (flight < 0 || tick-flight >= 300 || disputed) {
      if (owner >= 0) lost = !disputed && flight < 0 ? tick : -1;
      if (disputed) lost = -1;
      owner = player = flight = -1;
    }
    candidate = key;
  }
  template<class S> void process(S* s) {
    for (int* v : {&owner,&player,&last,&turnover,&flight,&candidate,&release,&lost}) s->process(*v);
    require(owner >= -1 && owner <= 1 && player >= -1 && player < max_squad, "invalid control");
  }
};
}}  // namespace manager::coach
