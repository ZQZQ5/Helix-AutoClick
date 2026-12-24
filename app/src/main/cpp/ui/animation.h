#pragma once

#include <cmath>

namespace helix {

// Rejoint sa cible en ralentissant, à la même vitesse quelle que soit la fréquence d'écran.
class Eased {
public:
    explicit Eased(float value = 0, float rate = 14) : value_(value), target_(value), rate_(rate) {}

    float value() const { return value_; }
    float target() const { return target_; }
    bool moving() const { return value_ != target_; }

    void to(float target) { target_ = target; }
    void snap(float value) { value_ = target_ = value; }

    // `epsilon` : écart en dessous duquel l'animation est considérée comme terminée.
    void step(float dt, float epsilon = 0.003f) {
        value_ += (target_ - value_) * (1 - std::exp(-dt * rate_));
        if (std::fabs(target_ - value_) < epsilon) value_ = target_;
    }

private:
    float value_;
    float target_;
    float rate_;
};

}  // namespace helix
