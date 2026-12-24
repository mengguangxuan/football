#pragma once
#include "../coach/allocate.hpp"
#include <cassert>

inline void testCoach() {
  using namespace manager::coach;
  Control ctl;
  ctl.sample(0,5,false,1);
  assert(ctl.owner<0);
  ctl.sample(0,5,false,2);
  assert(ctl.owner==0 && ctl.player==5);
  ctl.touch(0,5,true,true,3);
  ctl.sample(0,5,false,3);
  ctl.sample(0,5,false,4);
  assert(ctl.owner==0 && ctl.player<0);
  ctl.touch(1,4,false,false,5);
  ctl.sample(1,4,false,5);
  ctl.sample(1,4,false,6);
  assert(ctl.owner==1 && ctl.turnover==7);
  Frame f;
  f.attack=true; f.carrier=5; f.carrierSlot=5; f.tick=20;
  f.ball={16,-18}; f.offside=36;
  f.own[1]={1,{13,-23},7}; f.own[4]={4,{13,23},7};
  f.own[5]={5,f.ball,7}; f.own[9]={9,{24,24},7};
  TeamState s;
  s.plan.lanes[1]=Left; s.plan.lanes[4]=Right;
  Rule r;
  r.action=Overlap; r.side=2; r.bias=1; r.target={Positions,18};
  r.carrier=1; r.who={Positions,32}; r.qualified=32;
  s.plan.rules.push_back(r);
  auto noCarrier=f;
  noCarrier.carrier=-1;
  assert(noCarrier.evaluate(4,s.plan).source[Overlap]<0);
  auto middle=f;
  middle.ball.y=-12;
  assert(middle.evaluate(4,s.plan).source[Overlap]<0);
  auto personal=r;
  personal.target={Players,16}; personal.bias=-1;
  s.plan.rules.push_back(personal);
  assert(f.evaluate(4,s.plan).bias[Overlap]==-1);
  f.own[4].id=11;
  assert(f.evaluate(4,s.plan).bias[Overlap]==1);
  f.own[4].id=4;
  s.plan.rules.pop_back();
  s.plan.limits.push_back({r.target,Overlap,1});
  allocate(f,s,true);
  assert(s.runs[4].action==Overlap && s.runs[1].action<0 && s.runs[4].goal().y>=27);
  f.carrier=-1; f.carrierSlot=-1; f.ball.y=0;
  allocate(f,s,true);
  assert(s.advice[4].source[Overlap]<0 && s.runs[4].action==Overlap);
  s.plan.limits[0].maximum=0;
  allocate(f,s,true);
  assert(s.runs[4].action<0);
  s.plan.limits={{{Players,18},Overlap,1},{{Players,48},Overlap,1}};
  Run trial; trial.action=Overlap; trial.end={20,23};
  s.runs[4]=trial; trial.end={10,-22};
  assert(!allowed(f,s,1,trial) && !allowed(f,s,5,trial));
  s.runs[4]={}; s.runs[1]=trial;
  trial.end={11,-16};
  assert(allowed(f,s,5,trial));
  assert(passClass({28,28},{41,-14})==Cross);
  assert(passClass({28,28},{35,-14})==SwitchPlay);
  assert(passClass({28,28},{35,-12})<0);
}
