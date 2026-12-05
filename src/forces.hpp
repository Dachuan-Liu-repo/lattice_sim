#pragma once
// Interface only: the implementation is not part of the public version of lattice_sim.
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "core.hpp"

namespace lat {

enum : uint8_t { LIMIT_FLOOR = 1, LIMIT_PULL = 2, LIMIT_SLIP = 4, LIMIT_SERVO = 8, LIMIT_ROLLER = 16 };

struct Support {
    double factor = 0.0;
    int group = 0;
    uint8_t limits = 0;
};

std::string limit_text(uint8_t limits);

class ForceModel {
public:
    explicit ForceModel(const Physics& ph);

    using Standing = std::function<int(int)>;

    Support roll(const Grid& G, int from, int to, int pivot, const Standing& standing, double enough);

    Support roll_in(const std::vector<QR>& sites, const std::vector<int>& holds, QR from, QR to, int pivot_index, int radius);

    double grip() const;
    double servo_need() const;
    double hinge_torque() const { return hinge_torque_; }
    double align_torque() const { return align_torque_; }
    double own_limit() const { return own_; }
    const Physics& physics() const { return ph; }

    long solved = 0, looked_up = 0;

private:
    Physics ph;
    double hinge_torque_ = 0, align_torque_ = 0, own_ = 0;
    double load_[2][3];
    double mix_f_ = 0, mix_t_ = 0;
    std::unordered_map<std::string, Support> known_;

    struct Body { double x, y; int hold; };
    Support solve(const std::vector<Body>& bodies, double ex0, double ey0, double ex1, double ey1, int sense) const;
    double solve_one(const std::vector<Body>& bodies, double ex, double ey, int sense, uint8_t* limits) const;
};

}
