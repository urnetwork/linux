// How Bot's and Burner's icons move while they work (sidecar's DESIGN-ICON.md sections 2
// and 3, and design/icons/index.html, whose steps these are): the spiral turns and fades at
// its ends, and the wheel brings one face after another to the top. Without motion each
// answers at once with its last picture.
//
// Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace urnw::sidecar::icons {

inline double Held(double value) { return std::clamp(value, 0.0, 1.0); }
inline double Ease(double value) {
  const double v = Held(value);
  return v * v * (3 - 2 * v);
}

// Bot: once round in four seconds. It ends its turn before it rests, so its open end always
// stands in the same place.
class SpiralTurn {
 public:
  void SetWorking(bool working) { working_ = working; }
  // Answers whether it goes on.
  bool Step(double seconds, bool moves) {
    if (!moves) {
      angle_ = speed_ = 0;
      mix_ = working_ ? 1 : 0;
      return false;
    }
    if (working_) {
      speed_ += (kFullSpeed - speed_) * std::min(1.0, seconds * 4);
      angle_ = std::fmod(angle_ + speed_ * seconds, 360);
    } else if (angle_ != 0) {
      speed_ = std::min({kFullSpeed, std::max(speed_, kFullSpeed * 0.3), (360 - angle_) * 2 + 8});
      angle_ += speed_ * seconds;
      if (angle_ >= 360) angle_ = speed_ = 0;
    } else {
      speed_ = 0;
    }
    mix_ = Held(mix_ + (working_ ? seconds : -seconds) / 0.6);
    return working_ || angle_ != 0 || mix_ != 0;
  }
  double angle() const { return angle_; }  // clockwise, in degrees
  // Of the picture that fades at its ends, and of the one at rest: the first is there whole
  // before the second goes, or the icon would dip between them.
  double busy() const { return Held(mix_ * 2); }
  double still() const { return Held(2 - mix_ * 2); }

 private:
  static constexpr double kFullSpeed = 90;
  bool working_ = false;
  double angle_ = 0;
  double speed_ = 0;
  double mix_ = 0;
};

// Burner: the next face comes up in 0.8 of each 1.5 seconds and holds for the rest. It runs
// on to a face before it rests.
class FaceTurn {
 public:
  static constexpr size_t kFaces = 6;
  void SetWorking(bool working) { working_ = working; }
  bool Step(double seconds, bool moves) {
    const double toNext = std::ceil(clock_) - clock_;
    if (!moves) {
      clock_ = std::fmod(std::round(clock_), kFaces);
      return false;
    }
    if (working_) {
      clock_ = std::fmod(clock_ + seconds / kFaceSeconds, kFaces);
    } else if (toNext > 0) {
      clock_ = std::fmod(clock_ + std::min(toNext, seconds / kFaceSeconds), kFaces);
    }
    return working_ || clock_ != std::floor(clock_);
  }
  // How many faces have gone by.
  double turn() const {
    const double whole = std::floor(clock_);
    return whole + Ease((clock_ - whole) / 0.55);
  }

 private:
  static constexpr double kFaceSeconds = 1.5;
  bool working_ = false;
  double clock_ = 0;
};

// One person's place on the wheel, in units of the 32 box from its middle.
struct Face {
  double x = 0;
  double y = 0;
  double head = 0;   // its radius
  double lit = 0;    // the solid head's opacity
  double faded = 0;  // the ring's, or the dot's in the tiny picture
};

inline std::array<Face, FaceTurn::kFaces> WheelAt(double turn, bool tiny) {
  constexpr double kPi = 3.14159265358979323846;
  const double rest = tiny ? 2.5 : 3.45, more = tiny ? 3.7 : 1.75, lift = tiny ? 0.2 : 0.4;
  std::array<Face, FaceTurn::kFaces> faces;
  for (size_t k = 0; k < faces.size(); ++k) {
    const double angle = 2 * kPi * (static_cast<double>(k) + turn) / FaceTurn::kFaces;
    const double away =
        std::acos(std::clamp(std::cos(angle), -1.0, 1.0)) * FaceTurn::kFaces / (2 * kPi);
    const double near = Ease(1 - away), out = 9.6 + lift * near;
    Face& face = faces[k];
    face.x = out * std::sin(angle);
    face.y = 1.1 - out * std::cos(angle);
    face.head = rest + more * near;
    face.lit = Ease((near - 0.35) / 0.3);
    face.faded = (1 - face.lit) * 0.8;
  }
  return faces;
}

}  // namespace urnw::sidecar::icons
