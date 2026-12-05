#pragma once
// Interface only: the implementation is not part of the public version of lattice_sim.
#include <vector>

#include "core.hpp"

namespace lat {

class MagnetLaw {
public:
    explicit MagnetLaw(const Physics& ph);

    double pull(double d) const;
    double face() const { return face_; }
    double reach() const { return reach_; }

    double align_torque(double angle) const;
    double align_torque_max() const { return align_max_; }
    double align_angle_max() const { return align_at_; }
    double align_stiffness() const { return stiffness_; }

private:
    double radius_, face_, reach_, step_, align_max_ = 0, align_at_ = 0, stiffness_ = 0;
    std::vector<double> table_;
};

}
