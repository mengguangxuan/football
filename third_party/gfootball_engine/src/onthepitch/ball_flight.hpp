#pragma once

#include <cmath>

namespace flight {

// A contact refreshes the ball trajectory independently of player positions.
inline int predictionIndex(int aheadMs, int ageMs, int count) {
  const int index = (aheadMs + ageMs) / 10;
  return index < 0 ? 0 : index >= count ? count - 1 : index;
}

inline bool canReact(unsigned long elapsedMs, unsigned long reactionMs,
                     unsigned long predictionAgeMs) {
  return elapsedMs >= reactionMs && predictionAgeMs <= elapsedMs;
}

// Interpolate the first outward crossing, even if the ball later rebounds.
// Sample in the same 10 ms steps as the physics integrator.
template<class Predict>
bool crossesGoal(Predict predict, int horizonMs, float plane, float& lateral) {
  auto previous = predict(0);
  const float side = plane > 0 ? 1.f : -1.f;
  for (int ms = 10; ms < horizonMs; ms += 10) {
    auto next = predict(ms);
    if ((previous.coords[0] - plane) * side < 0 &&
        (next.coords[0] - plane) * side >= 0) {
      const float t = (plane - previous.coords[0]) /
                      (next.coords[0] - previous.coords[0]);
      const float y = previous.coords[1] + t * (next.coords[1] - previous.coords[1]);
      const float z = previous.coords[2] + t * (next.coords[2] - previous.coords[2]);
      if (std::fabs(y) > 3.7f || z < 0 || z > 2.5f) return false;
      lateral = y;
      return true;
    }
    previous = next;
  }
  return false;
}

}  // namespace flight
