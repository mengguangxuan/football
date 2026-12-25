#include "../game_env.hpp"
#include "allocate.hpp"
using namespace manager::coach;

void Match::ObserveControl() {
  if (!IsInPlay() || IsInSetPiece() || IsGoalScored() || GetBallRetainer()) {
    control = {};
    for (auto* team:teams) team->coaching.clear();
    return;
  }
  auto* p = GetLastTouchTeamID() >= 0 ? GetLastTouchPlayer() : nullptr;
  if (p && (!p->IsActive() || !p->HasPossession())) p=nullptr;
  control.sample(p ? p->GetTeamID() : -1, p ? p->squadIndex : -1,
                 teams[0]->HasPossession() && teams[1]->HasPossession(),physicsTick);
}

void Match::PlanRuns() {
  for (int side:{0,1}) {
    auto& s=teams[side]->coaching;
    if (s.plan.rules.empty()) continue;
    for (auto& a:s.advice) a={};
    if (control.owner<0) {
      if (control.lost<0 || physicsTick-control.lost>10)
        for (auto& r:s.runs) r={};
      continue;
    }
    Frame f;
    f.tick=physicsTick;
    f.attack=control.owner==side;
    f.carrier=control.player;
    f.phase=physicsTick-control.turnover<300 ? 1 : 2;
    int diff=GetScore(side)-GetScore(1-side);
    f.score=diff>0 ? 1 : diff==0 ? 2 : 3;
    auto view=[side](Vector3 p) -> Point {
      if (side) p.Mirror();
      return {p.coords[0],-p.coords[1]};
    };
    auto ball=GetBall()->GetCommittedPosition();
    if (isBallMirrored()) ball.Mirror();
    f.ball=view(ball);
    float first=-55, second=-55;
    for (int i=0;i<manager::slots;++i) {
      auto* p=teams[side]->GetAllPlayers()[i];
      if (p->IsActive()) {
        if (p->squadIndex==f.carrier) f.carrierSlot=i;
        if (p->GetFormationEntry().role!=e_PlayerRole_GK)
          f.own[i]={p->squadIndex,view(p->GetPitchPosition()),p->GetMaxVelocity()};
      }
      auto* opp=teams[1-side]->GetAllPlayers()[i];
      if (!opp->IsActive()) continue;
      auto pos=view(opp->GetPitchPosition());
      f.rivals[i]={opp->squadIndex,pos,0};
      if (pos.x>=first) { second=first; first=pos.x; }
      else second=std::max(second,pos.x);
    }
    f.offside=std::max(0.f,std::max(second,f.ball.x));
    bool start=physicsTick%10==0 || control.turnover==physicsTick;
    for (const auto& p:f.own) if (p.id>=0) {
      auto& run=s.runs[p.id];
      if (run.action!=Overlap) continue;
      for (const auto& m:f.own) if (m.id==run.reference) {
        if (!run.ahead && p.pos.x>m.pos.x &&
            (p.pos.y-m.pos.y)*(run.end.y>0 ? 1 : -1)>=2) run.outside=1;
        run.ahead=p.pos.x>m.pos.x;
      }
      if (distance(p.pos,run.end)<=1)
        coachTrace.add(physicsTick,GetMatchTime_ms(),side,p.id,
            run.outside ? "OverlapCompleted" : "MissedOutside",Overlap,run.rule);
    }
    allocate(f,s,start);
    if (coachTrace.side==side && start)
      for (const auto& p:f.own) if (p.id>=0) {
        const auto& run=s.runs[p.id];
        for (int a:{Overlap,DropDeep,RunInBehind}) {
          int rule=s.advice[p.id].source[a];
          if (rule<0) continue;
          const char* stage=run.action!=a ? "NotAllocated" :
              run.start==physicsTick ? "Started" : "Running";
          coachTrace.add(physicsTick,GetMatchTime_ms(),side,p.id,stage,a,rule);
        }
      }
  }
}
