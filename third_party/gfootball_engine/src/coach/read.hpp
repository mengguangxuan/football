#pragma once
// Included inside namespace manager in the Boost.Python binding.
namespace coach {
constexpr const char* scopes[] = {"Everyone","Positions","FormationPositions","Players"};
constexpr const char* lanes[] = {"Centre","Left","Right"};
constexpr const char* actions[] = {"Cross","SwitchPlay","Dribble","Overlap","DropDeep","StayWide","Press","ThroughBall","RunInBehind"};
constexpr const char* phases[] = {"","Transition","Settled"};
constexpr const char* sides[] = {"","Strong","Weak"};
constexpr const char* scores[] = {"","Leading","Level","Trailing"};
constexpr const char* tendencies[] = {"Rarely","Balanced","Often"};
template<size_t N> int tag(bp::object v, const char* const (&names)[N]) {
  std::string label = bp::extract<std::string>(v);
  for (size_t i=0;i<N;++i) if (!label.empty() && label == names[i]) return i;
  throw std::invalid_argument("unknown directive tag");
}
static int mask(bp::list ids, int n) {
  int bits = 0, prev = -1;
  for (int i=0;i<bp::len(ids);++i) {
    int k = integer(ids[i]);
    require(k > prev && k < n, "invalid coach indices");
    bits |= 1 << k; prev = k;
  }
  return bits;
}
static Selector select(bp::dict d, int n) {
  int scope = tag(d["kind"],scopes);
  require(bp::len(d) == (scope == Everyone ? 1 : 2), "invalid selector");
  if (scope == Everyone) return {};
  return {scope, mask(bp::extract<bp::list>(d["indices"]), scope == Players ? n : slots)};
}
static const char* branch(int a) {
  return a == Press ? "Defend" : withBall(a) ? "WithBall" : "Support";
}
static Rule readRule(bp::dict row, int n) {
  Rule r;
  r.target = select(bp::extract<bp::dict>(row["target"]), n);
  r.bias = tag(row["tendency"],tendencies)-1;
  if (row.has_key("score")) r.score = tag(row["score"],scores);
  require(bp::len(row)==3+int(r.score!=0), "unknown rule field");
  bp::dict d = bp::extract<bp::dict>(row["instruction"]);
  r.action = tag(d["action"],actions);
  std::string kind = bp::extract<std::string>(d["kind"]);
  require(kind == branch(r.action), "incorrect instruction branch");
  if (d.has_key("phase")) r.phase = tag(d["phase"],phases);
  if (d.has_key("self")) {
    bp::dict f = bp::extract<bp::dict>(d["self"]);
    if (f.has_key("side")) r.side = tag(f["side"],sides);
    if (f.has_key("within")) {
      r.within = number(f["within"]);
      require(r.within >= 0, "negative distance");
    }
    require(bp::len(f)>0 && bp::len(f)==int(r.side!=0)+int(r.within>=0),"bad self filter");
  }
  if (d.has_key("carrier")) {
    bp::dict f = bp::extract<bp::dict>(d["carrier"]);
    r.carrier = 1;
    r.who = select(bp::extract<bp::dict>(f["who"]),n);
    if (f.has_key("qualified")) r.qualified = mask(bp::extract<bp::list>(f["qualified"]),n);
    require(bp::len(f)==1+int(r.qualified>=0),"bad carrier");
  }
  require(bp::len(d)==2+int(r.phase!=0)+int(d.has_key("self"))+r.carrier,"unknown instruction field");
  r.check(n);
  return r;
}
static void read(Plan& plan, bp::dict d, int n) {
  bp::list rules = bp::extract<bp::list>(d["rules"]), limits = bp::extract<bp::list>(d["limits"]);
  require(bp::len(d)==2 && bp::len(rules)<=128 && bp::len(limits)<=64, "invalid directives");
  plan.rules.clear(); plan.limits.clear();
  for (int i=0;i<bp::len(rules);++i) plan.rules.push_back(readRule(bp::extract<bp::dict>(rules[i]),n));
  for (int i=0;i<bp::len(limits);++i) {
    bp::dict f = bp::extract<bp::dict>(limits[i]);
    require(bp::len(f)==3, "invalid limit");
    Limit l{select(bp::extract<bp::dict>(f["group"]),n),tag(f["kind"],actions),integer(f["maximum"])};
    l.check(n); plan.limits.push_back(l);
  }
}
}
