#pragma once
#include "evaluate.hpp"
namespace manager { namespace coach {
struct Candidate { int slot; Run run; float score; };

inline float fraction(float v) { return std::max(0.f,std::min(1.f,v)); }
inline float clearance(Point p, Point a, Point b) {
  float x=b.x-a.x, y=b.y-a.y;
  float t=fraction(((p.x-a.x)*x+(p.y-a.y)*y)/std::max(.001f,x*x+y*y));
  return distance(p,{a.x+x*t,a.y+y*t});
}

inline void propose(const Frame& f, int slot, const TeamState& s, std::vector<Candidate>& out) {
  const auto& p=f.own[slot];
  const auto& a=s.advice[p.id];
  auto attempt = [&](int kind, Point via, Point end, int mate) {
    if (std::abs(end.y)>35 || std::abs(end.x)>54 || (kind!=RunInBehind && end.x>f.offside-.08f)) return;
    float cost=distance(p.pos,via)+distance(via,end);
    if (cost>p.speed*5) return;
    for (const auto& m:f.own)
      if (m.id>=0 && m.id!=p.id && distance(end,m.pos)<3) return;
    float gap=6, line=3;
    for (const auto& m:f.rivals) if (m.id>=0) {
      gap=std::min(gap,distance(end,m.pos));
      line=std::min(line,clearance(m.pos,f.ball,end));
    }
    if (kind==DropDeep && (line<1 || distance(end,f.ball)>=distance(p.pos,f.ball))) return;
    float score=.4f*gap/6+.35f*line/3+.25f*(1-fraction(cost/30))+.12f*a.bias[kind];
    if (score>=.55f)
      out.push_back({slot,{kind,f.tick,mate,kind==DropDeep,0,a.source[kind],via,end},score});
  };
  if (a.source[DropDeep]>=0 && f.tick>=s.ready[p.id][runIndex(DropDeep)]) {
    for (int dx:{4,7,10}) for (int dy:{0,3,-3}) {
      Point q{p.pos.x-dx,p.pos.y+dy};
      attempt(DropDeep,q,q,-1);
    }
  }
  // Approach the line onside and attack the channel once the ball is released.
  if (a.source[RunInBehind]>=0 && f.carrier>=0 && f.tick>=s.ready[p.id][runIndex(RunInBehind)] &&
      p.pos.x<=f.offside && f.offside<51 && f.offside>f.ball.x) {
    for (int dy:{0,4,-4,7,-7}) {
      Point via{std::max(p.pos.x,f.offside-.8f),p.pos.y+dy};
      Point end{std::min(53.f,f.offside+6),via.y};
      attempt(RunInBehind,via,end,-1);
    }
  }
  int side=s.plan.lanes[slot];
  if (!side || a.source[Overlap]<0 || f.tick<s.ready[p.id][runIndex(Overlap)]) return;
  const Athlete* ref=nullptr;
  for (const auto& m:f.own)
    if (m.id>=0 && m.pos.x>=p.pos.x+3 && lane(m.pos.y)==side &&
        (!ref || distance(m.pos,p.pos)<distance(ref->pos,p.pos))) ref=&m;
  if (!ref) return;
  for (int dy:{3,4,5}) for (int dx:{3,4,6}) {
    float y=ref->pos.y+(side==Right ? dy : -dy);
    attempt(Overlap,{ref->pos.x-3,y},{ref->pos.x+dx,y},ref->id);
  }
}
}}  // namespace manager::coach
