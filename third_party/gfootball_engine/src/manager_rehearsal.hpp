// Only included by the Python binding. A fresh, statistics-free manager
// instance owns the rehearsal. Never load a competitive match into this mode.
#pragma once
namespace manager {
struct RehearsalSpot {
  Vector3 point, facing;
  float speed;
};

static void StageRehearsal(Match* match, bp::list teams, int owner, int holder,
                           int age, int difference) {
  require(bp::len(teams) == 2 && (owner == 0 || owner == 1) &&
          holder >= 0 && holder < slots && age >= 0 && age <= 300 &&
          difference >= -1 && difference <= 1, "invalid rehearsal context");
  RehearsalSpot spots[2][slots];
  for (int side : {0,1}) {
    bp::list lineup = bp::extract<bp::list>(teams[side]);
    require(bp::len(lineup) == slots, "expected eleven starting positions");
    for (int i = 0; i < slots; ++i) {
      bp::dict row = bp::extract<bp::dict>(lineup[i]);
      double x = number(row["x"]), y = number(row["y"]);
      double dx = number(row["dx"]), dy = number(row["dy"]), speed = number(row["speed"]);
      require(x >= 0 && x <= 100 && y >= 0 && y <= 100 && std::abs(dx) <= 1 &&
              std::abs(dy) <= 1 && speed >= 0 && speed <= 8, "invalid rehearsal position");
      auto& s = spots[side][i];
      s.point = Vector3((x/50-1)*pitchHalfW, (1-y/50)*pitchHalfH, 0);
      s.facing = Vector3(dx,-dy,0).GetNormalized(Vector3(side ? -1 : 1,0,0));
      s.speed = speed;
    }
  }
  const auto& carrier = spots[owner][holder];
  Vector3 ball = carrier.point + carrier.facing * .45f;
  ball.coords[0] = clamp(ball.coords[0], -pitchHalfW+.1f, pitchHalfW-.1f);
  ball.coords[1] = clamp(ball.coords[1], -pitchHalfH+.1f, pitchHalfH-.1f);
  match->ResetSituation(ball);
  for (int side : {0,1}) {
    auto* team = match->GetTeam(side);
    team->coaching.clear();
    match->GetMatchData()->SetGoalCount(side, std::max(0, side ? -difference : difference));
    for (int i=0; i<slots; ++i) {
      auto& s = spots[side][i];
      // Between physics steps both teams are stored in their local attacking frame.
      if (side) { s.point.Mirror(); s.facing.Mirror(); }
      team->GetAllPlayers()[i]->ResetPosition(s.point, s.point+s.facing, s.speed);
    }
  }
  match->PrimeRehearsal(owner, holder, age);
}
}  // namespace manager
