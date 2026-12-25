#pragma once
#include "routes.hpp"
namespace manager { namespace coach {
inline bool allowed(const Frame& f, const TeamState& s, int slot, const Run& run) {
  const auto& runner=f.own[slot];
  int behind=0;
  for (const auto& p:f.own) if (p.id>=0 && p.id!=runner.id) {
    const auto& r=s.runs[p.id];
    if (r.action>=0 && distance(r.end,run.end)<3) return false;
    if ((r.action>=0 ? r.end.x : p.pos.x)<=f.ball.x) ++behind;
  }
  if (runner.pos.x<=f.ball.x && run.end.x>f.ball.x && behind<2) return false;
  for (const auto& l:s.plan.limits) {
    if (l.action!=run.action || !l.group.matches(slot,runner.id)) continue;
    int count=0;
    for (int j=0;j<slots;++j) {
      int id=f.own[j].id;
      if (l.group.matches(j,id) && s.runs[id].action==run.action) ++count;
    }
    if (count>=l.maximum) return false;
  }
  return true;
}

inline void allocate(const Frame& f, TeamState& s, bool start) {
  std::vector<Candidate> keep, choices;
  for (int i=0;i<slots;++i) {
    int id=f.own[i].id;
    if (id<0) continue;
    s.advice[id]=f.evaluate(i,s.plan);
    if (s.runs[id].action>=0) keep.push_back({i,s.runs[id],0});
  }
  for (auto& r:s.runs) r={};
  std::stable_sort(keep.begin(),keep.end(),[](const Candidate& a,const Candidate& b){
    return a.run.start<b.run.start;
  });
  for (auto& c:keep) {
    const auto& p=f.own[c.slot];
    Run& r=c.run;
    bool valid=r.reference<0;
    for (const auto& m:f.own) if (m.id>=0 && m.id==r.reference) valid=true;
    if (r.action==RunInBehind) {
      if (f.carrier<0) r.second=1;
      else if (r.second || f.offside>=r.end.x) valid=false;
      else r.via.x=f.offside-.8f;
    } else if (!r.second && distance(p.pos,r.via)<=1) r.second=1;
    if (f.attack && valid && p.id!=f.carrier && f.tick-r.start<500 &&
        (!r.blocked || f.tick-r.blocked<30) && distance(p.pos,r.end)>1 && allowed(f,s,c.slot,r))
      s.runs[p.id]=r;
    else s.ready[p.id][runIndex(r.action)]=f.tick+100;
  }
  if (!f.attack || !start) return;
  for (int i=0;i<slots;++i) {
    int id=f.own[i].id;
    if (id>=0 && s.runs[id].action<0) propose(f,i,s,choices);
  }
  std::stable_sort(choices.begin(),choices.end(),[](const Candidate& a,const Candidate& b){
    if (a.score!=b.score) return a.score>b.score;
    if (a.slot!=b.slot) return a.slot<b.slot;
    return a.run.action<b.run.action;
  });
  for (const auto& c:choices) {
    auto& r=s.runs[f.own[c.slot].id];
    if (r.action<0 && allowed(f,s,c.slot,c.run)) r=c.run;
  }
}
}}  // namespace manager::coach
