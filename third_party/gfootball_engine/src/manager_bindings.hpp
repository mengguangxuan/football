// Included only by ai.cpp. Keep Boost.Python out of the simulation.
#pragma once
#include "manager_change.hpp"
#include "manager_report_check.hpp"
#include "onthepitch/teamAIcontroller.hpp"

namespace manager {
#define ABILITY(key) {#key, key}
struct AbilityName { const char* key; PlayerStat stat; };
static constexpr AbilityName keys[] = {
    ABILITY(physical_balance), ABILITY(physical_reaction),
    ABILITY(physical_acceleration), ABILITY(physical_velocity),
    ABILITY(physical_stamina), ABILITY(physical_agility),
    ABILITY(physical_shotpower), ABILITY(technical_standingtackle),
    ABILITY(technical_slidingtackle), ABILITY(technical_ballcontrol),
    ABILITY(technical_dribble), ABILITY(technical_shortpass),
    ABILITY(technical_highpass), ABILITY(technical_header),
    ABILITY(technical_shot), ABILITY(technical_volley),
    ABILITY(mental_calmness), ABILITY(mental_workrate),
    ABILITY(mental_resilience), ABILITY(mental_defensivepositioning),
    ABILITY(mental_offensivepositioning), ABILITY(mental_vision)};
#undef ABILITY
static_assert(sizeof(keys) / sizeof(*keys) == player_stat_max, "PlayerStat drift");

static double number(bp::object value) {
  require(!PyBool_Check(value.ptr()), "boolean numeric value");
  double n = bp::extract<double>(value);
  require(std::isfinite(n), "non-finite value");
  return n;
}

static int integer(bp::object value) {
  require(PyLong_CheckExact(value.ptr()), "integer expected");
  return bp::extract<int>(value);
}

#include "coach/read.hpp"
#include "coach/write.hpp"

static TacticValues ReadTactics(bp::dict tactics) {
  TacticValues values{};
  require(bp::len(tactics) == static_cast<int>(values.size()), "expected all tactic fields");
  for (size_t i = 0; i < values.size(); ++i) {
    const char* field = tacticKeys[i].field;
    require(tactics.has_key(field), "missing tactic field");
    const double value = number(tactics[field]);
    require(value >= 0 && value <= 1, "tactic out of range");
    values[i] = value;
  }
  return values;
}

// The pitch coordinate remains in start_position for every restart.
static float ReferenceX(bp::object value) {
  const double x = number(value);
  require(std::abs(x) <= 1, "invalid formation reference");
  return static_cast<float>(x);
}

static void SetSquads(ScenarioConfig& cfg, bp::list left, bp::list right,
                      std::string key, bool collect, bp::dict home, bp::dict away,
                      float durationFactor, bp::list references, bp::list directives, bp::list lanes) {
  require(durationFactor >= 0.05f && durationFactor <= 1.0f / 3.0f,
          "invalid manager duration factor");
  const TacticValues tactics[] = {ReadTactics(home), ReadTactics(away)};
  require(!key.empty() && key.size() <= 256, "missing roster identity");
  require(cfg.left_team.size() == slots && cfg.right_team.size() == slots,
          "manager mode requires eleven positions");
  std::vector<std::vector<float>> parsed[2];
  require(bp::len(references) == 2, "expected two formations");
  float referenceX[2][slots];
  coach::Plan plans[2];
  require(bp::len(directives)==2 && bp::len(lanes)==2, "expected both plans");
  for (int side : {0, 1}) {
    bp::list xs = bp::extract<bp::list>(references[side]);
    require(bp::len(xs) == slots, "expected eleven formation references");
    for (int i = 0; i < slots; ++i) referenceX[side][i] = ReferenceX(xs[i]);
    const auto& formation = side ? cfg.right_team : cfg.left_team;
    require(std::count_if(formation.begin(), formation.end(), [](const FormationEntry& f) {
      return f.role == e_PlayerRole_GK;
    }) == 1, "one starting goalkeeper required");
    bp::list rows = side ? right : left;
    require(bp::len(rows) >= slots && bp::len(rows) <= max_squad, "invalid squad length");
    coach::read(plans[side],bp::extract<bp::dict>(directives[side]),bp::len(rows));
    bp::list ls = bp::extract<bp::list>(lanes[side]);
    require(bp::len(ls)==slots, "expected all lanes");
    for (int i=0;i<slots;++i) plans[side].lanes[i] = coach::tag(ls[i],coach::lanes);
    for (int i = 0; i < bp::len(rows); ++i) {
      bp::dict attrs = bp::extract<bp::dict>(rows[i]);
      require(bp::len(attrs) == player_stat_max, "expected 22 abilities");
      std::vector<float> values(player_stat_max);
      for (const auto& entry : keys) {
        require(attrs.has_key(entry.key), "missing ability");
        values[entry.stat] = attribute(number(attrs[entry.key]));
      }
      parsed[side].push_back(std::move(values));
    }
  }
  for (int side : {0, 1}) {
    cfg.squads[side].swap(parsed[side]);
    auto& formation = side ? cfg.right_team : cfg.left_team;
    for (int i = 0; i < slots; ++i)
      formation[i].position.coords[0] = referenceX[side][i];
    cfg.tactics[side] = tactics[side];
    cfg.plans[side] = std::move(plans[side]);
  }
  cfg.managerDurationFactor = durationFactor;
  cfg.rosterKey = key;
  cfg.collectStats = collect;
}

static const char* Phase(e_MatchPhase phase) {
  switch (phase) {
    case e_MatchPhase_PreMatch: return "PreMatch";
    case e_MatchPhase_1stHalf: return "1stHalf";
    case e_MatchPhase_HalfTime: return "HalfTime";
    case e_MatchPhase_2ndHalf: return "2ndHalf";
    case e_MatchPhase_FullTime: return "FullTime";
  }
  throw std::logic_error("bad phase");
}

static bp::dict Status(Match* m, bool diagnostic = false) {
  bp::dict out;
  auto phase = m->GetMatchPhase();
  if (diagnostic) {
    out["pendingAdvantage"] = m->GetReferee()->PendingAdvantage();
    out["lastExclusive"] = m->possession.lastExclusive;
    out["disputed"] = m->GetTeam(0)->HasPossession() && m->GetTeam(1)->HasPossession();
    out["retained"] = m->GetBallRetainer() != nullptr;
    const auto& d = m->possession.defense;
    out["challenger"] = d.challenger;
    out["duelOpponent"] = d.opponent;
    out["pendingClearance"] = d.clearing;
    out["pendingInterception"] = d.interceptor;
    out["pendingPasser"] = m->possession.passer;
    out["looseTicks"] = m->possession.loose;
    out["releaseTick"] = m->possession.releaseTick;
  }
  out["protocol"] = 15;
  out["phase"] = Phase(phase);
  out["reason"] = phase == e_MatchPhase_FullTime || phase == e_MatchPhase_HalfTime
      ? Phase(phase) : (m->windowId ? "Restart" : "TargetReached");
  out["windowId"] = m->windowId;
  out["matchTimeMs"] = m->GetMatchTime_ms();
  out["actualTimeMs"] = m->GetActualTime_ms();
  out["physicsTick"] = m->physicsTick;
  out["score"] = bp::make_tuple(m->GetScore(0), m->GetScore(1));
  out["halfTime"] = bp::make_tuple(m->halfScore[0], m->halfScore[1]);
  out["restart"] = m->windowId ? int(m->GetReferee()->GetBuffer().desiredSetPiece) : -1;
  bp::list teams;
  for (int side : {0, 1}) {
    auto* team = m->GetTeam(side);
    bp::dict row;
    bp::list lineup, people;
    for (auto* p : team->GetAllPlayers())
      lineup.append(p->IsActive() ? p->squadIndex : -1);
    const auto& user = team->GetTeamData()->GetTactics().userProperties;
    bp::dict tactics;
    for (const auto& key : tacticKeys) tactics[key.field] = user.GetReal(key.property);
    row["tactics"] = tactics;
    coach::write(row, team->coaching.plan);
    row["slots"] = lineup;
    row["used"] = team->usedSubs;
    row["ownGoalsFor"] = m->totals[side].ownGoalsFor;
    row["uncreditedGoals"] = m->totals[side].uncredited;
    int shots = 0;
    for (const auto& obj : team->GetSquad()) {
      auto* p = obj.get();
      const auto& a = p->appearance;
      bp::dict person;
      person["squadIndex"] = p->squadIndex;
      person["entered"] = a.entered;
      person["left"] = a.left;
      person["dismissed"] = a.dismissed;
      person["hasCard"] = p->HasCards();
      person["cards"] = p->CardCount();
      person["fitness"] = p->GetFatigueFactorInv();
      person["playedMs"] = a.duration(m->GetMatchTime_ms());
      if (GetScenarioConfig().collectStats && a.entered >= 0) {
        person["goals"] = a.goals;
        person["shots"] = a.shots;
        shots += a.shots;
      }
      if (diagnostic) {
        bp::dict attrs;
        for (auto entry : keys) attrs[entry.key] = p->GetPlayerData()->GetStat(entry.stat);
        person["attributes"] = attrs;
        person["cachedVelocity"] = p->GetPlayerData()->get_physical_velocity();
        person["stableId"] = p->GetStableID();
        person["active"] = p->IsActive();
        if (p->IsActive() && m->IsInPlay() && !m->IsInSetPiece() &&
            p->GetFormationEntry().role != e_PlayerRole_GK) {
          const auto target = team->GetController()->GetAdaptedFormationPosition(p, false);
          person["target"] = bp::make_tuple(target.coords[0], target.coords[1]);
        }
      }
      people.append(person);
    }
    if (GetScenarioConfig().collectStats) row["shots"] = shots;
    row["players"] = people;
    teams.append(row);
  }
  out["teams"] = teams;
  return out;
}

static bp::tuple EventTuple(const Event& e, int sequence) {
  return bp::make_tuple(e.kind, e.side, e.actor, e.other, e.ms, e.tick, sequence);
}

static bp::dict DefenseRow(const Defense& p) {
  bp::dict row;
  row["tackles"] = p.tackles;
  row["interceptions"] = p.interceptions;
  row["clearances"] = p.clearances;
  row["aerialWon"] = p.aerialWon;
  row["aerialLost"] = p.aerialLost;
  row["takeOnsWon"] = p.takeOnsWon;
  row["dribbledPast"] = p.dribbledPast;
  row["won"] = p.won;
  row["lost"] = p.lost;
  row["unresolved"] = p.unresolved;
  return row;
}

static bp::dict ShootingRow(const Shooting& p) {
  bp::dict row;
  row["onTarget"] = p.onTarget;
  row["offTarget"] = p.offTarget;
  row["insideBox"] = p.insideBox;
  row["multiDefender"] = p.multiDefender;
  row["goalLineBlocks"] = p.goalLineBlocks;
  row["blocked"] = p.blocked;
  row["unresolved"] = p.unresolved;
  row["woodwork"] = p.woodwork;
  row["blocks"] = p.blocks;
  row["held"] = p.held;
  row["parried"] = p.parried;
  return row;
}

#include "manager_spatial_bindings.hpp"

static bp::dict SampleRow(const BallSample& sample) {
  bp::dict row;
  row["xMeters"] = sample.x / 1000.0;
  row["yMeters"] = sample.y / 1000.0;
  row["matchMs"] = sample.ms;
  row["physicsTick"] = sample.tick;
  return row;
}

static bp::dict MovementRow(const Possession& play, const ShotTracker& shots, int side) {
  const auto& movement = play.movement[side];
  const auto& opponent = play.movement[1 - side].phases;
  static const char* const outcomes[] = {"Goal", "Held", "Parried", "Blocked", "OffTarget", "Unresolved"};
  bp::list phases, attempts;
  int counters = 0;
  for (const auto& phase : movement.phases) {
    bp::dict row;
    row["start"] = SampleRow(phase.start);
    row["finish"] = SampleRow(phase.finish);
    row["fromTurnover"] = bool(phase.fromTurnover);
    row["shots"] = phase.shots;
    row["goal"] = bool(phase.goal);
    row["counterAttack"] = bool(phase.counterAttack);
    counters += phase.counterAttack;
    phases.append(row);
  }
  for (const auto& shot : shots.attempts[side]) {
    bp::dict row;
    row["shooter"] = shot.shooter;
    row["start"] = SampleRow(shot.start);
    row["result"] = outcomes[shot.result];
    row["woodwork"] = bool(shot.woodwork);
    row["multiDefender"] = bool(shot.multiple);
    row["phaseIndex"] = shot.phase >= 0 ? bp::object(shot.phase) : bp::object();
    attempts.append(row);
  }
  static const char* const results[] = {"Completed", "OpponentControl", "SelfRecovery",
                                         "Out", "Offside", "Unresolved"};
  static const char* const causes[] = {"Interception", "FailedPass", "Tackle", "Clearance", "Unknown"};
  int links[max_squad][max_squad] = {};
  bp::list passes, network, turnovers;
  for (const auto& pass : movement.passes) {
    bp::dict row;
    row["passer"] = pass.passer;
    row["cross"] = bool(pass.cross);
    row["throughBall"] = pass.throughTarget >= 0;
    if (pass.throughTarget >= 0) row["throughTarget"] = pass.throughTarget;
    row["keyPass"] = bool(pass.keyPass);
    row["assist"] = bool(pass.assist);
    row["nearbyOpponent"] = bool(pass.nearby);
    row["result"] = results[pass.result];
    row["start"] = SampleRow(pass.start);
    if (pass.result == PassAttempt::Completed) {
      ++links[pass.passer][pass.receiver];
      row["receiver"] = pass.receiver;
    } else row["receiver"] = bp::object();
    if (pass.result <= PassAttempt::SelfRecovery) row["finish"] = SampleRow(pass.finish);
    else row["finish"] = bp::object();
    passes.append(row);
  }
  for (int i = 0; i < max_squad; ++i) {
    for (int j = 0; j < max_squad; ++j) {
      if (!links[i][j]) continue;
      bp::dict edge;
      edge["passer"] = i;
      edge["receiver"] = j;
      edge["completed"] = links[i][j];
      network.append(edge);
    }
  }
  for (const auto& t : movement.turnovers) {
    bp::dict row;
    row["lostBy"] = t.lostBy;
    row["recoveredBy"] = t.recoveredBy;
    row["cause"] = causes[t.cause];
    row["loss"] = SampleRow(t.loss);
    row["recovery"] = SampleRow(t.recovery);
    row["highRecovery"] = t.recovery.forward(1 - side) > 0;
    const auto& phase = opponent.at(t.opponentPhase);
    require(phase.fromTurnover && phase.start.tick == t.recovery.tick, "invalid recovery phase");
    row["opponentPhase"] = t.opponentPhase;
    row["shotsAgainst"] = phase.shots;
    row["goalAgainst"] = bool(phase.goal);
    row["counterAttack"] = bool(phase.counterAttack);
    turnovers.append(row);
  }
  bp::dict movementRow;
  movementRow["phases"] = phases;
  movementRow["shotAttempts"] = attempts;
  movementRow["counterAttacks"] = counters;
  movementRow["passes"] = passes;
  movementRow["throughBallsRecorded"] = true;
  movementRow["network"] = network;
  movementRow["turnovers"] = turnovers;
  return movementRow;
}

static bp::dict PassingRow(const Passing& p) {
  require(p.attempts == p.completed + p.failed + p.unresolved &&
          p.assists <= p.keyPasses && p.keyPasses <= p.completed, "invalid passing totals");
  bp::dict row;
  row["touches"] = p.touches;
  row["attempts"] = p.attempts;
  row["completed"] = p.completed;
  row["forward"] = p.forward;
  row["progressive"] = p.progressive;
  row["finalThirdEntries"] = p.finalThirdEntries;
  row["boxEntries"] = p.boxEntries;
  row["failed"] = p.failed;
  row["unresolved"] = p.unresolved;
  row["keyPasses"] = p.keyPasses;
  row["assists"] = p.assists;
  return row;
}

static bp::dict DisciplineRow(const Discipline& d) {
  bp::dict row;
  row["foulsCommitted"] = d.fouls;
  row["yellowCards"] = d.yellows;
  row["straightReds"] = d.straightReds;
  row["dismissals"] = d.dismissals;
  row["offsides"] = d.offsides;
  return row;
}

static bp::dict Report(Match* m) {
  require(GetScenarioConfig().ManagerMode() && GetScenarioConfig().collectStats &&
          m->GetMatchPhase() == e_MatchPhase_FullTime, "no final report");
  bp::dict report, coverage;
  bp::list teams, people, timeline;
  const auto& play = m->possession;
  ReportCheck check{play, m->shots, m->spatial, m->timeline, int(m->GetMatchTime_ms()), m->physicsTick};
  for (int side : {0, 1})
    for (const auto& p : m->GetTeam(side)->GetSquad())
      check.roster[Possession::id(side, p->squadIndex)] = p->appearance;
  const auto verified = check.verify(m->totals);
  const RefereeReport decisions(m->timeline);
  report["schemaVersion"] = 9;
  report["rulesVersion"] = 11;
  report["score"] = bp::make_tuple(m->GetScore(0), m->GetScore(1));
  report["halfTime"] = bp::make_tuple(m->halfScore[0], m->halfScore[1]);
  bp::list crossings;
  int goals[2] = {};
  for (const auto& g : m->shots.crossings) {
    bp::dict row;
    ++goals[g.side];
    row["side"] = g.side;
    row["matchMs"] = g.ms;
    row["physicsTick"] = g.tick;
    row["offsetMeters"] = g.offset / 1000.0;
    row["heightMeters"] = g.height / 1000.0;
    if (g.keeper >= 0) {
      row["keeper"] = g.keeper;
      row["keeperOffsetMeters"] = g.keeperOffset / 1000.0;
      row["keeperDepthMeters"] = g.keeperDepth / 1000.0;
    }
    if (g.nearestGap >= 0) {
      row["nearestGapMeters"] = g.nearestGap / 1000.0;
      row["nearestHeightMeters"] = g.nearestHeight / 1000.0;
    }
    crossings.append(row);
  }
  require(goals[0] == m->GetScore(0) && goals[1] == m->GetScore(1), "goal crossing mismatch");
  report["goalCrossings"] = crossings;
  coverage["goalCrossings"] = "complete";
  for (int side : {0, 1}) {
    const auto& totals = m->totals[side];
    Discipline discipline;
    const auto& team = verified[side];
    for (auto& p : m->GetTeam(side)->GetSquad()) {
      const auto& a = p->appearance;
      if (a.entered < 0) continue;
      bp::dict row;
      row["side"] = side;
      row["squadIndex"] = p->squadIndex;
      row["goals"] = a.goals;
      row["shots"] = a.shots;
      row["playedMs"] = a.duration(m->GetMatchTime_ms());
      auto personal = decisions.players[side][p->squadIndex];
      personal.dismissals = a.dismissed ? 1 : 0;
      row["discipline"] = DisciplineRow(personal);
      discipline.add(personal);
      const auto& passes = play.players[Possession::id(side, p->squadIndex)];
      row["passing"] = PassingRow(passes);
      row["passContext"] = PassContextRow(play.movement[side], side, p->squadIndex);
      const int id = Possession::id(side, p->squadIndex);
      row["spatial"] = Halves(PlayerSpaceRow(m->spatial[0].players[id]),
                              PlayerSpaceRow(m->spatial[1].players[id]));
      const auto& attempts = m->shots.players[Possession::id(side, p->squadIndex)];
      row["shooting"] = ShootingRow(attempts);
      const auto& actions = play.defense.players[Possession::id(side, p->squadIndex)];
      row["defense"] = DefenseRow(actions);
      people.append(row);
    }
    require(team.goals + totals.ownGoalsFor + totals.uncredited == m->GetScore(side),
            "goal attribution mismatch");
    bp::dict row;
    row["side"] = side;
    row["shots"] = team.shots;
    row["discipline"] = DisciplineRow(discipline);
    row["cornersAwarded"] = decisions.corners[side];
    row["passing"] = PassingRow(team.passing);
    row["shooting"] = ShootingRow(team.shooting);
    row["defense"] = DefenseRow(team.defense);
    row["controlledMs"] = play.controlled[side] * 10;
    const auto& movement = play.movement[side];
    require(int(movement.passes.size()) == team.passing.attempts, "missing pass attempts");
    row["openPlayTurnovers"] = int(movement.turnovers.size());
    row["movement"] = MovementRow(play, m->shots, side);
    row["passContext"] = PassContextRow(movement, side);
    row["shape"] = Halves(ShapeRow(m->spatial[0].teams[side]), ShapeRow(m->spatial[1].teams[side]));
    row["ownGoalsFor"] = totals.ownGoalsFor;
    row["uncreditedGoals"] = totals.uncredited;
    row["attribution"] = totals.uncredited ? "partial" : "complete";
    teams.append(row);
  }
  for (int i = 0; i < int(m->timeline.size()); ++i)
    timeline.append(EventTuple(m->timeline[i], i));
  for (const char* metric : {"foulsCommitted", "yellowCards", "straightReds", "dismissals",
                             "offsides", "cornersAwarded", "insideBox"})
    coverage[metric] = "complete";
  coverage["goals"] = "complete";
  coverage["shots"] = "complete";
  coverage["shotLocations"] = "complete";
  for (const char* metric : {"crosses", "possessionPhases", "counterAttacks", "turnoverConsequences", "aerialDuels", "takeOns", "multiDefender", "goalLineBlocks", "shotsOnTarget", "woodwork", "blocks", "saves",
                             "tackles", "interceptions", "clearances", "duels"})
    coverage[metric] = "partial";
  report["contestedMs"] = play.contested * 10;
  report["openPlayMs"] = play.live * 10;
  for (const char* metric : {"touches", "passes", "keyPasses", "assists", "possession", "openPlayTurnovers",
                             "running", "positionHeat", "carries", "simulatedFatigue", "teamShape",
                             "passThirds", "nearbyOpponent", "passNetwork", "passLocations", "progressivePasses", "turnoverLocations"})
    coverage[metric] = "partial";
  report["teams"] = teams;
  report["players"] = people;
  report["events"] = timeline;
  report["coverage"] = coverage;
  return report;
}

static void Resume(Match* m, int window, bp::list requests) {
  require(window > 0 && m->windowId == window && m->GetReferee()->ReadyToPrepare(),
          "window is closed");
  Change change[2];
  for (int side : {0, 1}) {
    auto* team = m->GetTeam(side);
    auto& c = change[side];
    c.next = team->Slots();
    for (int i = 0; i < slots; ++i)
      if (team->GetSquad()[c.next[i]]->appearance.dismissed) c.next[i] = -1;
  }
  for (int j = 0; j < bp::len(requests); ++j) {
    bp::dict req = bp::extract<bp::dict>(requests[j]);
    int side = integer(req["side"]);
    require(side >= 0 && side < 2 && !change[side].supplied, "invalid or repeated team");
    auto* team = m->GetTeam(side);
    auto& c = change[side];
    c.supplied = true;
    c.plan = team->coaching.plan;
    if (req.has_key("directives"))
      coach::read(c.plan,bp::extract<bp::dict>(req["directives"]),team->GetSquad().size());
    bp::list ids = bp::extract<bp::list>(req["slots"]);
    require(bp::len(ids) == slots, "expected eleven slots");
    for (int i = 0; i < slots; ++i) c.next[i] = integer(ids[i]);
    const auto& squad = team->GetSquad();
    c.count = validate(team->Slots(), c.next, squad.size(), team->usedSubs,
        [&](int id) -> const Appearance& { return squad.at(id)->appearance; });
    if (req.has_key("formation")) {
      bp::list formation = bp::extract<bp::list>(req["formation"]);
      require(bp::len(formation) == slots, "expected eleven positions");
      for (int i = 0; i < slots; ++i) {
        bp::dict f = bp::extract<bp::dict>(formation[i]);
        c.plan.lanes[i] = coach::tag(f["lane"],coach::lanes);
        double x = number(f["x"]), y = number(f["y"]);
        int role = integer(f["role"]);
        require(std::abs(x) <= 1 && std::abs(y) <= 0.42 &&
                role >= e_PlayerRole_GK && role <= e_PlayerRole_CF, "invalid formation");
        auto current = team->GetTeamData()->GetFormationEntry(i);
        c.formation.emplace_back(x, y, static_cast<e_PlayerRole>(role),
                                 current.lazy, current.controllable);
        c.formation.back().position.coords[0] = ReferenceX(f["referenceX"]);
      }
    }
    if (req.has_key("tactics")) {
      bp::dict tactics = bp::extract<bp::dict>(req["tactics"]);
      c.tactics = ReadTactics(tactics);
      c.hasTactics = true;
    }
    int keepers = 0;
    for (int i = 0; i < slots; ++i) {
      auto f = c.formation.empty() ? team->GetTeamData()->GetFormationEntry(i) : c.formation[i];
      if (c.next[i] >= 0 && f.role == e_PlayerRole_GK) ++keepers;
    }
    require(keepers == 1, "one active goalkeeper required");
  }
  Apply(m, change);
}
}  // namespace manager
