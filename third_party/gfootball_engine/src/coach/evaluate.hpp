#pragma once
#include "state.hpp"
namespace manager { namespace coach {
struct Athlete {
  int id = -1;
  Point pos;
  float speed = 0;
};
inline float distance(Point a, Point b) { return std::hypot(a.x-b.x,a.y-b.y); }
inline int lane(float y) { return y < -12 ? Left : y > 12 ? Right : Centre; }
struct Frame {
  int tick = 0, score = 0, phase = 0, carrier = -1, carrierSlot = -1;
  bool attack = false;
  Point ball;
  float offside = 0;
  Athlete own[slots], rivals[slots];

  Advice evaluate(int slot, const Plan& plan) const {
    Advice out;
    const auto& p = own[slot];
    int a = plan.lanes[slot], b = lane(ball.y);
    int relative = !a || !b ? 0 : a == b ? 1 : 2;
    for (int i=0;i<int(plan.rules.size());++i) {
      const auto& r = plan.rules[i];
      int k = r.action;
      if (!r.target.matches(slot,p.id) || (r.score && score != r.score) ||
          (r.phase && phase != r.phase) || (r.side && r.side != relative) ||
          (r.within >= 0 && distance(p.pos,ball)>r.within)) continue;
      if (k == Press ? attack || carrier < 0 : !attack || (withBall(k) != (carrier==p.id))) continue;
      if (r.carrier && (carrierSlot < 0 || !r.who.matches(carrierSlot,carrier) ||
          (r.qualified >= 0 && !(r.qualified & (1 << carrier))))) continue;
      int& prev = out.source[k];
      if (prev < 0 || r.priority() > plan.rules[prev].priority() ||
          (r.priority()==plan.rules[prev].priority() && r.bias<out.bias[k])) {
        prev = i;
        out.bias[k] = r.bias;
      }
    }
    return out;
  }
};
// Receiver must still be onside at release. The predicted ball can cross the line.
inline bool throughBall(Point from, Point receiver, Point dest, float line) {
  return receiver.x<=line && dest.x>line && dest.x>=receiver.x+2 && dest.x>=from.x+5;
}
inline int passClass(Point p, Point q) {
  if (3*p.x>=55 && std::abs(p.y)>=20.15f && q.x>=38.5f &&
      std::abs(q.y)<=20.15f && std::abs(p.y)-std::abs(q.y)>=5) return Cross;
  return lane(p.y) && lane(q.y) && lane(p.y)!=lane(q.y) ? SwitchPlay : -1;
}
inline int passCategory(Point from, Point receiver, Point projected, float line, bool lead, float dist) {
  if (lead) projected.x += dist * .2f;
  int category = passClass(from, projected);
  if (category < 0 && lead && throughBall(from, receiver, projected, line)) return ThroughBall;
  return category;
}
}}  // namespace manager::coach
