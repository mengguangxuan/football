// Native manager mode. Pause only between two complete physics ticks.
#include "game_env.hpp"
#include "manager_change.hpp"
#include "gametask.hpp"
#include "ai/ai_keyboard.hpp"

using manager::require;

void Player::ProcessRegistration(EnvState* state) {
  appearance.process(state);
  // Slot occupants already save these fields through ProcessState.
  if (!appearance.playing() && !appearance.dismissed) {
    state->process(cards);
    state->process(cardEffectiveTime_ms);
    state->process(fatigueFactorInv);
  }
}

manager::Lineup Team::Slots() const {
  manager::Lineup slots{};
  for (int i = 0; i < playerNum; ++i) slots[i] = players.at(i)->squadIndex;
  return slots;
}

void Team::RefreshSelection() {
  for (auto* p : players) {
    if (p->IsActive()) {
      designatedTeamPossessionPlayer = p;
      if (mainSelectedPlayer && !mainSelectedPlayer->IsActive())
        mainSelectedPlayer = nullptr;
      return;
    }
  }
  throw std::logic_error("no active players");
}

void Match::PrimeRehearsal(int owner, int slot, int age) {
  Player* p = teams[owner]->GetAllPlayers()[slot];
  designatedPossessionPlayer = p;
  bestPossessionTeam = teams[owner];
  mentalImages.emplace_back(this);
  Mirror(false,true,false);
  teams[0]->UpdatePossessionStats();
  Mirror(true,true,true);
  teams[1]->UpdatePossessionStats();
  Mirror(true,false,true);
  for (int side : {0,1}) {
    teams[side]->SetFadingTeamPossessionAmount(side == owner ? 1.35f : .65f);
    teams[side]->UpdateDesignatedTeamPossessionPlayer();
  }
  Mirror(false,true,false);
  teams[owner]->SetLastTouchPlayer(p, e_TouchType_Intentional_Nonkicked, nullptr);
  Mirror(false,true,false);
  control = {};
  control.last = control.owner = owner;
  control.player = p->squadIndex;
  control.candidate = owner * manager::max_squad + p->squadIndex;
  control.turnover = physicsTick + 1 - age;
}

void Match::RefreshSelection() {
  for (auto* team : teams) team->RefreshSelection();
  if (!designatedPossessionPlayer || !designatedPossessionPlayer->IsActive())
    designatedPossessionPlayer = teams[first_team]->GetDesignatedTeamPossessionPlayer();
}

void Team::ApplyTactics(const manager::TacticValues& values, bool refresh) {
  if (refresh && managerTactics == values) return;
  managerTactics = values;
  auto& user = teamData->GetTactics().userProperties;
  for (size_t i = 0; i < values.size(); ++i)
    user.Set(manager::tacticKeys[i].property, values[i]);
  if (refresh) teamController->UpdateTactics();
}

void Team::ApplyLineup(const manager::Lineup& next, int count, bool interval) {
  const int now = match->GetMatchTime_ms();
  for (auto* p : players) {
    if (!p->IsActive()) continue;
    if (std::find(next.begin(), next.end(), p->squadIndex) == next.end()) {
      p->appearance.left = now;
      p->Deactivate();
    } else if (interval) {
      p->RelaxFatigue(0.10f);
    }
  }
  for (int i = 0; i < playerNum; ++i)
    if (next[i] >= 0) players[i] = squad.at(next[i]).get();
  for (int i = 0; i < playerNum; ++i) {
    if (next[i] < 0) continue;
    Player* p = players[i];
    if (!p->IsActive()) {
      p->appearance.entered = now;
      ActivateSlot(i);
    }
    p->SetDynamicFormationEntry(teamData->GetFormationEntry(i));
  }
  usedSubs += count;
}

// Read topology before GameContext restores the RNG and before EnvState
// resolves any Player*. No substitution, fatigue or statistics hooks here.
void Team::ProcessLineup(EnvState* state) {
  auto slots = Slots();
  state->process(usedSubs);
  coaching.process(state, squad.size());
  for (auto& value : managerTactics) state->process(value);
  // Live AI coefficients are restored by TeamAIController::ProcessState.
  if (state->Load()) ApplyTactics(managerTactics, false);
  for (auto& p : squad) p->ProcessRegistration(state);
  std::array<bool, manager::max_squad> seen{};
  for (int i = 0; i < playerNum; ++i) {
    state->process(slots[i]);
    int id = slots[i];
    require(id >= 0 && id < int(squad.size()) && !seen[id], "invalid saved slots");
    seen[id] = true;
    auto f = teamData->GetFormationEntry(i);
    f.ProcessState(state);
    if (state->Load()) teamData->SetFormationEntry(i, f);
  }
  if (!state->Load()) return;
  for (auto* p : players)
    if (!seen[p->squadIndex] && p->IsActive()) p->Deactivate();
  for (int i = 0; i < playerNum; ++i) players[i] = squad.at(slots[i]).get();
  for (int i = 0; i < playerNum; ++i) {
    auto* p = players[i];
    if (!p->CastHumanoid()) ActivateSlot(i);
    if (p->appearance.dismissed && p->IsActive()) p->Deactivate();
  }
}

void Match::ProcessManagerState(EnvState* state) {
  auto& cfg = GetScenarioConfig();
  std::string identity = cfg.rosterKey;
  state->process(identity);
  require(identity == cfg.rosterKey, "wrong manager roster");
  state->process(physicsTick);
  state->process(frameTicks);
  state->process(windowId);
  state->process(windowSerial);
  state->process(referee->prepared);
  state->process(delivered);
  control.process(state);
  possession.process(state);
  shots.process(state);
  for (auto& half : spatial) half.process(state);
  int count = timeline.size();
  state->process(count);
  require(delivered >= 0 && delivered <= count && count <= 200000, "bad manager timeline");
  timeline.resize(count);
  for (auto& event : timeline) event.process(state);
  for (int i = 0; i < 2; ++i) {
    state->process(halfScore[i]);
    state->process(totals[i].ownGoalsFor);
    state->process(totals[i].uncredited);
    teams[i]->ProcessLineup(state);
  }
}

bool Referee::ReadyToPrepare() const {
  return buffer.active && !prepared && !match->IsInPlay() &&
         !match->IsInSetPiece() && match->GetActualTime_ms() >= buffer.prepareTime;
}

void Referee::FinishMatch() {
  match->StopPlay();
  match->StopSetPiece();
  buffer = RefereeBuffer{};
  prepared = false;
  foul = Foul{};
  foul.hasBeenProcessed = true;
  offsidePlayers.clear();
  afterSetPieceRelaxTime_ms = 0;
}

void Referee::ScheduleInterval() {
  FinishMatch();
  buffer.active = buffer.endPhase = true;
  buffer.desiredSetPiece = e_GameMode_KickOff;
  buffer.stopTime = buffer.prepareTime = match->GetActualTime_ms();
  buffer.startTime = buffer.prepareTime + 200;
  buffer.restartPos = GetScenarioConfig().ball_position;
  buffer.teamID = GetScenarioConfig().LeftTeamOwnsBall() ? 1 : 0;
  buffer.setpiece_team = match->GetTeam(buffer.teamID);
}

void Match::ManagerBoundary(bool stopAtRestart) {
  if (windowId || matchPhase == e_MatchPhase_FullTime ||
      matchPhase == e_MatchPhase_PreMatch) return;
  const bool first = matchPhase == e_MatchPhase_1stHalf;
  const unsigned long end = 1800UL * (first ? GetScenarioConfig().second_half
                                             : GetScenarioConfig().game_duration);
  if (matchTime_ms < end && !referee->ReadyToPrepare()) return;
  for (auto* team : teams) {
    for (auto* p : team->GetAllPlayers()) {
      if (!p->PendingDismissal()) continue;
      require(team->GetActivePlayersCount() > 1, "cannot dismiss last player");
      p->SendOff();
    }
  }
  if (matchTime_ms >= end) {
    possession.end(false);
    shots.interrupt();
    spatial[first ? 0 : 1].finish();
    matchTime_ms = end;
    if (first) {
      for (int i = 0; i < 2; ++i) halfScore[i] = GetScore(i);
      referee->ScheduleInterval();
      SetMatchPhase(e_MatchPhase_HalfTime);
      timeline.push_back({"HalfTime", -1, -1, -1, int(end), physicsTick});
      windowId = ++windowSerial;
    } else {
      referee->FinishMatch();
      SetMatchPhase(e_MatchPhase_FullTime);
      timeline.push_back({"FullTime", -1, -1, -1, int(end), physicsTick});
      for (auto* team : teams)
        for (auto* p : team->GetAllPlayers())
          if (p->IsActive()) p->appearance.left = end;
    }
  } else if (stopAtRestart) {
    windowId = ++windowSerial;
  }
}

void Match::SampleOpenPlay(bool retained) {
  auto& half = spatial[GetMatchPhase() == e_MatchPhase_1stHalf ? 0 : 1];
  const int carrier = !retained && possession.loose == 0 && possession.passer < 0 &&
      possession.shooter < 0 && !possession.emergency ? possession.lastExclusive : -1;
  auto& defense = possession.defense;
  auto& takeOns = defense.takeOns;
  takeOns.beginStep(GetReferee()->PendingAdvantage() ? -1 : carrier, physicsTick);
  int carrierX = 0, carrierY = 0;
  if (takeOns.carrier >= 0) {
    auto* p = GetTeam(manager::Possession::team(carrier))->GetSquad().at(carrier % manager::max_squad).get();
    const auto pos = p->GetPitchPosition();
    carrierX = int(std::lround(pos.coords[0] * 1000));
    carrierY = int(std::lround(pos.coords[1] * 1000));
  }
  for (int side : {0, 1}) {
    manager::FormationBounds bounds;
    for (auto* p : GetTeam(side)->GetAllPlayers()) {
      if (!p->IsActive()) continue;
      const int actor = manager::Possession::id(side, p->squadIndex);
      const auto pos = p->GetPitchPosition();
      const int x = int(std::lround(pos.coords[0] * 1000));
      const int y = int(std::lround(pos.coords[1] * 1000));
      if (takeOns.sample(actor, carrierX, carrierY, x, y)) {
        ++defense.players[carrier].takeOnsWon;
        ++defense.players[actor].dribbledPast;
      }
      half.players[actor].sample(side, physicsTick, x, y, actor == carrier,
          int(std::lround((1.0f - p->GetFatigueFactorInv()) * 1000000)));
      const auto role = p->GetFormationEntry().role;
      if (role != e_PlayerRole_GK)
        bounds.add(side, x, y, role == e_PlayerRole_CB || role == e_PlayerRole_LB || role == e_PlayerRole_RB);
    }
    half.teams[side].sample(bounds);
  }
}

static Player* DefendingKeeper(Match* m, int scoringSide) {
  for (auto* p : m->GetTeam(1 - scoringSide)->GetAllPlayers())
    if (p->IsActive() && p->GetFormationEntry().role == e_PlayerRole_GK) return p;
  return nullptr;
}

static int Millimetres(float v) { return int(std::lround(v * 1000)); }

static void SampleKeeper(Match* m) {
  auto& shot = m->shots;
  if (shot.shooter < 0) return;
  auto* keeper = DefendingKeeper(m, manager::Possession::team(shot.shooter));
  if (!keeper) return;
  auto ball = m->GetBall()->GetCommittedPosition();
  if (m->isBallMirrored()) ball.Mirror();
  const int gap = Millimetres((ball - keeper->GetPitchPosition()).Get2D().GetLength());
  if (shot.nearestGap < 0 || gap < shot.nearestGap) {
    shot.nearestGap = gap;
    shot.nearestHeight = Millimetres(ball.coords[2]);
  }
}

void GameEnv::ManagerTick() {
  Match* m = context->gameTask->GetMatch();
  ++m->physicsTick;
  m->PlanRuns();
  context->gameTask->ProcessPhase();
  m->ObserveControl();
  if (scenario_config.collectStats) {
    SampleKeeper(m);
    if (!m->IsInPlay() || m->IsGoalScored()) {
      const auto& b = m->GetReferee()->GetBuffer();
      const bool out = b.active && (b.desiredSetPiece == e_GameMode_ThrowIn ||
          b.desiredSetPiece == e_GameMode_Corner || b.desiredSetPiece == e_GameMode_GoalKick);
      const auto at = m->GetBall()->GetCommittedPosition();
      m->possession.current = manager::BallSample::capture(at.coords[0], at.coords[1],
          m->isBallMirrored(), m->GetMatchTime_ms(), m->physicsTick);
      m->possession.end(out);
      if (out) m->shots.finish(true);
      else m->shots.interrupt();
    } else if (!m->IsInSetPiece()) {
      // Player::HasUniquePossession can still reflect the opponent's
      // previous tick. Both team aggregates are current at this point.
      const bool disputed = m->GetTeam(0)->HasPossession() && m->GetTeam(1)->HasPossession();
      auto* p = m->GetBallRetainer();
      const bool retained = p != nullptr;
      if (!p && m->GetLastTouchTeamID() >= 0) {
        auto* last = m->GetLastTouchPlayer();
        if (last && last->IsActive() && last->HasPossession()) p = last;
      }
      auto& defense = m->possession.defense;
      if (m->GetReferee()->PendingAdvantage()) defense.stop();
      const auto ball = m->GetBall()->GetCommittedPosition();
      m->possession.current = manager::BallSample::capture(ball.coords[0], ball.coords[1],
          m->isBallMirrored(), m->GetMatchTime_ms(), m->physicsTick);
      m->possession.step(p ? manager::Possession::id(p->GetTeamID(), p->squadIndex) : -1,
                         disputed, retained);
      bool active = false;
      if (defense.challenger >= 0) {
        const int id = defense.challenger;
        auto* player = m->GetTeam(manager::Possession::team(id))->GetSquad().at(id % manager::max_squad).get();
        const auto action = player->GetCurrentFunctionType();
        active = action == e_FunctionType_Sliding || action == e_FunctionType_Interfere;
      }
      defense.advance(m->isBallMirrored() ? -ball.coords[0] : ball.coords[0],
                      ball.coords[1], pitchHalfW, active,
                      m->possession.loose == 0 ? m->possession.lastExclusive : -1);
      m->SampleOpenPlay(retained);
      if (m->possession.shooter < 0) m->shots.finish(false);
    }
  }
  if (++m->frameTicks == GetGameConfig().physics_steps_per_frame) {
    m->frameTicks = 0;
    if (m->IsInPlay()) {
      ++context->step;
      for (auto controller : GetControllers()) controller->ResetNotSticky();
    }
  }
}

void GameEnv::AdvanceManager(int target, bool stopAtRestart) {
  require(scenario_config.ManagerMode(), "not a manager match");
  Match* m = context->gameTask->GetMatch();
  require(target >= 0 && target <= 5400000, "invalid match target");
  for (int i = 0; i < 200000; ++i) {
    m->ManagerBoundary(stopAtRestart);
    if (m->windowId || m->GetMatchPhase() == e_MatchPhase_FullTime ||
        (m->GetMatchPhase() != e_MatchPhase_PreMatch &&
         m->GetMatchTime_ms() >= static_cast<unsigned long>(target))) return;
    ManagerTick();
  }
  throw std::runtime_error("manager physics limit exceeded");
}

void Match::RecordShot(Player* actor) {
  if (GetScenarioConfig().ManagerMode() && GetScenarioConfig().collectStats) {
    ++actor->appearance.shots;
    const int side = actor->GetTeamID();
    const int direction = (side == 0 ? 1 : -1) * (isBallMirrored() ? -1 : 1);
    const auto ball = GetBall()->GetCommittedPosition();
    const auto at = manager::BallSample::capture(ball.coords[0], ball.coords[1],
        isBallMirrored(), GetMatchTime_ms(), physicsTick);
    shots.begin(manager::Possession::id(side, actor->squadIndex),
                manager::clearTarget([this](int t) { return GetBall()->Predict(t); },
                                     ballPredictionSize_ms, direction, pitchHalfW, lineHalfW),
                at, possession.recordShot(side));
  }
}

void Match::RecordGoal(bool own, const Vector3& crossing) {
  if (GetScenarioConfig().ManagerMode() && GetScenarioConfig().collectStats) {
    totals[lastGoalTeam->GetID()].goal(lastGoalScorer ? &lastGoalScorer->appearance : nullptr, own);
    const int scorer = !own && lastGoalScorer ?
        manager::Possession::id(lastGoalTeam->GetID(), lastGoalScorer->squadIndex) : -1;
    const int side = lastGoalTeam->GetID();
    auto* keeper = DefendingKeeper(this, side);
    const auto pos = keeper ? keeper->GetPitchPosition() : Vector3(0);
    const int direction = side == 0 ? 1 : -1;
    // The goal test uses a potentially mirrored ball. Player pitch positions
    // already use the fixed field frame. Normalize both to the shooter's view.
    const int right = crossing.coords[0] > 0 ? -1 : 1;
    SampleKeeper(this);
    const bool tracked = scorer >= 0 && shots.shooter == scorer && keeper;
    shots.crossings.push_back({side, int(GetMatchTime_ms()), physicsTick,
        Millimetres(right * crossing.coords[1]), Millimetres(crossing.coords[2]),
        keeper ? keeper->squadIndex : -1, Millimetres(-direction * pos.coords[1]),
        Millimetres(pitchHalfW - direction * pos.coords[0]),
        tracked ? shots.nearestGap : -1, tracked ? shots.nearestHeight : 0});
    shots.goal(scorer);
    const auto at = GetBall()->GetCommittedPosition();
    possession.current = manager::BallSample::capture(at.coords[0], at.coords[1],
        isBallMirrored(), GetMatchTime_ms(), physicsTick);
    possession.goal(scorer, lastGoalTeam->GetID());
  }
}

void manager::Apply(Match* m, Change (&change)[2]) {
  const bool interval = m->GetMatchPhase() == e_MatchPhase_HalfTime;
  for (int side : {0, 1}) {
    auto* team = m->GetTeam(side);
    auto& c = change[side];
    if (c.count) {
      auto current = team->Slots();
      for (int id : current)
        if (!team->GetSquad()[id]->appearance.dismissed &&
            std::find(c.next.begin(), c.next.end(), id) == c.next.end())
          m->timeline.push_back({"Out", side, id, -1, int(m->GetMatchTime_ms()), m->physicsTick});
      for (int id : c.next)
        if (id >= 0 && team->GetSquad()[id]->appearance.entered < 0)
          m->timeline.push_back({"In", side, id, -1, int(m->GetMatchTime_ms()), m->physicsTick});
    }
    for (size_t i = 0; i < c.formation.size(); ++i)
      team->SetFormationEntry(team->GetAllPlayers()[i], c.formation[i]);
    if (c.hasTactics) team->ApplyTactics(c.tactics);
    if (c.supplied) {
      team->coaching.clear();
      team->coaching.plan = std::move(c.plan);
    }
    auto current = team->Slots();
    for (auto& id : current)
      if (team->GetSquad()[id]->appearance.dismissed) id = -1;
    if (interval || !c.formation.empty() || c.next != current)
      team->ApplyLineup(c.next, c.count, interval);
  }
  if (interval) m->SetMatchPhase(e_MatchPhase_2ndHalf);
  m->windowId = 0;
}
