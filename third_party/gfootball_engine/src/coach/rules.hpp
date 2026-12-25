#pragma once
#include "../manager_rules.hpp"

namespace manager { namespace coach {
enum Action { Cross, SwitchPlay, Dribble, Overlap, DropDeep, StayWide, Press, ThroughBall, RunInBehind, Count };
inline bool withBall(int a) { return a==Cross || a==SwitchPlay || a==Dribble || a==ThroughBall; }
inline bool isRun(int a) { return a==Overlap || a==DropDeep || a==RunInBehind; }
inline int runIndex(int a) { return a==Overlap ? 0 : a==DropDeep ? 1 : 2; }
enum Scope { Everyone, Positions, FormationPositions, Players };
enum Lane { Centre, Left, Right };

struct Selector {
  int scope = Everyone, mask = 0;
  bool matches(int slot, int id) const {
    return id >= 0 && (scope == Everyone || (mask & (1 << (scope == Players ? id : slot))));
  }
  bool valid(int size) const {
    return scope >= Everyone && scope <= Players && mask >= 0 &&
        (scope != Everyone || !mask) && (scope != FormationPositions || mask) &&
        mask < (1 << (scope == Players ? size : slots));
  }
  template<class S> void process(S* s) { s->process(scope); s->process(mask); }
};

struct Rule {
  Selector target, who;
  int action = 0, bias = 0, score = 0, phase = 0, side = 0, carrier = 0, qualified = -1;
  double within = -1;
  int priority() const {
    return target.scope * 2 + int(score || phase || side || carrier || within >= 0);
  }
  void check(int n) const {
    require(target.valid(n) && who.valid(n) && action >= 0 && action < Count &&
            bias >= -1 && bias <= 1 && score >= 0 && score <= 3 && phase >= 0 && phase <= 2 &&
            side >= 0 && side <= 2 && std::isfinite(within) && (within == -1 || within >= 0) &&
            (!withBall(action) || (!side && within < 0)) && qualified >= -1 && qualified < (1 << n) &&
            ((!carrier && who.scope == Everyone && qualified < 0) ||
             (carrier == 1 && !withBall(action) && action != Press)), "invalid coach rule");
  }
  template<class S> void process(S* s) {
    target.process(s); who.process(s);
    for (int* v : {&action,&bias,&score,&phase,&side,&carrier,&qualified}) s->process(*v);
    s->process(within);
  }
};

struct Limit {
  Selector group;
  int action = Overlap, maximum = 0;
  void check(int n) const {
    require(group.valid(n) && isRun(action) &&
            maximum >= 0 && maximum <= slots, "invalid run limit");
  }
  template<class S> void process(S* s) {
    group.process(s); s->process(action); s->process(maximum);
  }
};

struct Plan {
  std::array<int, slots> lanes{};
  std::vector<Rule> rules;
  std::vector<Limit> limits;
  template<class S, class T> static void rows(S* s, std::vector<T>& rows, int cap, int size) {
    int n = rows.size();
    s->process(n);
    require(n >= 0 && n <= cap, "invalid directive count");
    rows.resize(n);
    for (auto& r : rows) { r.process(s); r.check(size); }
  }
  template<class S> void process(S* s, int size) {
    for (int& v : lanes) {
      s->process(v);
      require(v >= Centre && v <= Right, "invalid lane");
    }
    rows(s, rules, 128, size); rows(s, limits, 64, size);
  }
};
}}  // namespace manager::coach
