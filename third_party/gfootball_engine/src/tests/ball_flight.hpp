#pragma once

#include "../onthepitch/ball_flight.hpp"
#include <cassert>
#include <initializer_list>

inline void ballFlightRules() {
  // Simms and Cherif: the previous player snapshots were 100/130 ms old,
  // but the shots were only 70/60 ms old. Reaction time was 79 ms.
  assert(!flight::canReact(70, 79, 60));
  assert(!flight::canReact(60, 79, 50));
  assert(!flight::canReact(90, 79, 130));
  assert(flight::canReact(80, 79, 70));
  assert(flight::predictionIndex(310, 60, 300) == 37);
  assert(flight::predictionIndex(360, 50, 300) == 41);
  assert(flight::predictionIndex(4000, 0, 300) == 299);
  assert(flight::predictionIndex(-10, 0, 300) == 0);

  struct Point { float coords[3]; };
  for (int side : {-1, 1}) {
    // Curved flight crosses inside the post before returning to the pitch.
    Point path[] = {{{50.f * side, 6, 1}}, {{54.f * side, 4, 1}},
                    {{56.f * side, 2, 2}}, {{52.f * side, 6, 1}}};
    auto sample = [&](int ms) { return path[ms / 10]; };
    float y = 0;
    assert(flight::crossesGoal(sample, 40, side * 55.f, y) && y == 3);
    path[2].coords[2] = 4.2f;
    assert(!flight::crossesGoal(sample, 40, side * 55.f, y));
    path[2].coords[2] = 4;
    assert(flight::crossesGoal(sample, 40, side * 55.f, y));
    path[2].coords[1] = 4;
    assert(!flight::crossesGoal(sample, 40, side * 55.f, y));
    assert(!flight::crossesGoal(sample, 20, side * 55.f, y));
  }
}
