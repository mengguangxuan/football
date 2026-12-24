#pragma once
namespace coach {
static bp::list indices(int bits) {
  bp::list out;
  for (int i=0;i<max_squad;++i) if (bits & (1 << i)) out.append(i);
  return out;
}
static bp::dict selector(const Selector& s) {
  bp::dict out;
  out["kind"] = scopes[s.scope];
  if (s.scope != Everyone) out["indices"] = indices(s.mask);
  return out;
}
static void write(bp::dict& team, const Plan& plan) {
  bp::list lane, rules, limits;
  for (int v : plan.lanes) lane.append(lanes[v]);
  for (const auto& r : plan.rules) {
    bp::dict row, d, self, carrier;
    row["target"] = selector(r.target);
    row["tendency"] = tendencies[r.bias+1];
    if (r.score) row["score"] = scores[r.score];
    d["kind"] = branch(r.action);
    d["action"] = actions[r.action];
    if (r.phase) d["phase"] = phases[r.phase];
    if (r.side) self["side"] = sides[r.side];
    if (r.within >= 0) self["within"] = r.within;
    if (bp::len(self)) d["self"] = self;
    if (r.carrier) {
      carrier["who"] = selector(r.who);
      if (r.qualified >= 0) carrier["qualified"] = indices(r.qualified);
      d["carrier"] = carrier;
    }
    row["instruction"] = d;
    rules.append(row);
  }
  for (const auto& l : plan.limits) {
    bp::dict row;
    row["group"] = selector(l.group);
    row["kind"] = actions[l.action];
    row["maximum"] = l.maximum;
    limits.append(row);
  }
  bp::dict out;
  out["rules"] = rules; out["limits"] = limits;
  team["lanes"] = lane; team["directives"] = out;
}
}
