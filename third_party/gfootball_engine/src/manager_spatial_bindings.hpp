#pragma once

// Included by manager_bindings.hpp inside namespace manager.
static bp::object MeanMeters(int centimeters, int samples) {
  return samples ? bp::object(centimeters / (100.0 * samples)) : bp::object();
}

static bp::dict PlayerSpaceRow(const PlayerSpace& p) {
  bp::dict row, running;
  bp::list heat;
  for (int n : p.heat) heat.append(n);
  row["samples"] = p.samples;
  row["heat"] = heat;
  row["meanXMeters"] = MeanMeters(p.sumX, p.samples);
  row["meanYMeters"] = MeanMeters(p.sumY, p.samples);
  row["lastFatigue"] = p.samples ? bp::object(p.fatigue / 1000000.0) : bp::object();
  row["carryMeters"] = p.carried / 10000.0;
  row["progressiveCarries"] = p.progressive;
  const auto& r = p.run;
  running["meters"] = r.distance / 10000.0;
  running["excludedJumps"] = r.jumps;
  running["belowHighMs"] = r.bands[0] * 100;
  running["highMs"] = r.bands[1] * 100;
  running["sprintMs"] = r.bands[2] * 100;
  running["peakMps"] = r.bands[0] + r.bands[1] + r.bands[2] > 0
      ? bp::object(r.peak / 1000.0) : bp::object();
  running["highRuns"] = r.highRuns;
  running["sprints"] = r.sprints;
  running["accelerations"] = r.accelerations;
  running["decelerations"] = r.decelerations;
  row["running"] = running;
  return row;
}

static bp::dict ShapeRow(const Shape& shape) {
  bp::dict row;
  row["samples"] = shape.samples;
  row["widthMeters"] = MeanMeters(shape.width, shape.samples);
  row["depthMeters"] = MeanMeters(shape.depth, shape.samples);
  row["lineSamples"] = shape.lineSamples;
  row["lineHeightMeters"] = MeanMeters(shape.height, shape.lineSamples);
  return row;
}

static bp::dict Halves(bp::dict first, bp::dict second) {
  bp::dict row;
  row["firstHalf"] = first;
  row["secondHalf"] = second;
  return row;
}

struct PassGroup {
  int attempts = 0, completed = 0, unresolved = 0;

  void record(const PassAttempt& pass) {
    ++attempts;
    completed += pass.result == PassAttempt::Completed;
    unresolved += pass.result == PassAttempt::Unresolved;
  }

  bp::dict row() const {
    bp::dict result;
    result["attempts"] = attempts;
    result["completed"] = completed;
    result["unresolved"] = unresolved;
    return result;
  }
};

static bp::dict PassContextRow(const BallMovement& movement, int side, int index = -1) {
  PassGroup thirds[3], nearby, crosses;
  for (const auto& pass : movement.passes) {
    if (index >= 0 && pass.passer != index) continue;
    thirds[pass.third(side)].record(pass);
    if (pass.cross) crosses.record(pass);
    if (pass.nearby) nearby.record(pass);
  }
  bp::dict row;
  row["defensive"] = thirds[0].row();
  row["middle"] = thirds[1].row();
  row["attacking"] = thirds[2].row();
  row["crosses"] = crosses.row();
  row["nearby"] = nearby.row();
  return row;
}
