#include "../game_env.hpp"
#include "../onthepitch/team_shape.hpp"
#include "../onthepitch/AIsupport/AIfunctions.hpp"

void Team::CoachSupport(Player* p, const Vector3& base, Vector3& target) {
  using namespace manager::coach;
  if (coaching.plan.rules.empty() || match->control.owner!=id ||
      p->squadIndex==match->control.player || !p->IsActive()) return;
  Run& r=coaching.runs[p->squadIndex];
  int d=-GetDynamicSide();
  auto bounds=shape::supportRange(p->GetFormationEntry().role,false);
  float originalY=-d*target.coords[1];
  if (r.action<0) {
    auto b=coaching.advice[p->squadIndex].bias[StayWide];
    if (!b) return;
    auto i=std::find(players.begin(),players.end(),p);
    if (i==players.end()) return;
    int lane=coaching.plan.lanes[i-players.begin()];
    if (lane==Centre) return;
    target.coords[1]+=d*(lane==Right ? -3 : 3)*b;
  } else {
    auto goal=r.goal();
    auto ordinary=target;
    target=Vector3(d*goal.x,-d*goal.y,0);
    if (r.action!=DropDeep) bounds.ahead=22;
    else bounds.back=12;
    bounds.lateral=10;
    float line=d*AI_GetOffsideLine(match,match->GetMentalImage(0),1-id,240)-.08f;
    if (r.action==RunInBehind && r.second) line=pitchHalfW;
    float x=d*base.coords[0];
    target.coords[0]=d*std::min(line,clamp(goal.x,x-bounds.back,x+bounds.ahead));
    // A moving anchor can put the entire permitted range ahead of a
    // dropping player. Never redirect a retreat into an extra forward run.
    float from=d*p->GetPosition().coords[0], to=d*target.coords[0];
    bool reversed=(goal.x-from)*(to-from)<0;
    bool blocked=reversed || std::abs(to-goal.x)>1 ||
        std::abs(target.coords[1]-base.coords[1])>bounds.lateral+1;
    if (!blocked) r.blocked=0;
    else if (!r.blocked) r.blocked=match->physicsTick;
    if (reversed) {
      match->coachTrace.add(match->physicsTick,match->GetMatchTime_ms(),id,p->squadIndex,
                            "AnchorBlocked",r.action,r.rule,from,to);
      target=ordinary;
      return;
    }
  }
  target.coords[1]=clamp(target.coords[1],base.coords[1]-bounds.lateral,base.coords[1]+bounds.lateral);
  target.coords[1]=clamp(target.coords[1],-pitchHalfH,pitchHalfH);
  target.coords[0]=clamp(target.coords[0],-pitchHalfW,pitchHalfW);
  auto& trace=match->coachTrace;
  if (r.action<0)
    trace.add(match->physicsTick,match->GetMatchTime_ms(),id,p->squadIndex,"SupportY",StayWide,
              coaching.advice[p->squadIndex].source[StayWide],originalY,-d*target.coords[1]);
  else
    trace.add(match->physicsTick,match->GetMatchTime_ms(),id,p->squadIndex,"RunX",r.action,
              r.rule,d*p->GetPosition().coords[0],d*target.coords[0]);
}
