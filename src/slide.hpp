#pragma once
// Interface only: the implementation is not part of the public version of lattice_sim.
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "core.hpp"
#include "magnet.hpp"

namespace lat {

struct SlideTrack {
    int dq = 0, dr = 0;
    bool roller = false;
    std::vector<float> x, y;
    std::vector<float> a;
    std::vector<float> s;
    double peak = 0;
};

struct Slide {
    bool held = true;
    bool arrived = false;
    double short_of = 0;
    bool off_pivot = false;
    double start_overlap = 0;
    double pivot_push = 0;
    double most_push = 0;
    double peak_push = 0;
    double roller_miss = 0;
    double most_turn = 0;
    double peak_turn = 0;
    double hold_torque = 0;
    double roll_torque = 0;
    int moved = 0;
    int bodies = 0;
    int units = 1;
    int frames = 0;
    double seconds = 0;
    std::vector<SlideTrack> tracks;
    std::vector<int> around;
    int from_dir = 0, to_dir = 0;
};

struct RealPose {
    bool set = false;
    double x = 0, y = 0;
    double a = 0;
    double e = 0;
    double moved = 0, turned = 0;
};

struct RealBody {
    int dq = 0, dr = 0;
    double x = 0, y = 0;
    bool magnet = false;
    double a = 0, e = 0;
    int hold = -1;
    bool wall = false;
    double moved = 0, turned = 0;
};

struct SlideOptions {
    double tolerance = 0.002;
    double ramp = 0.40;
    double settle = 0.25;
    double dt = 1.6e-4;
    double show = 0.0004;
    int radius = 3;
    double carry_show = 5e-5;
    double surface = 0.0;
    bool drawn_in = true;
    bool shells_hold = false;
    bool touch = false;
    bool touch_new = false;
    bool by_contact = false;
    bool keep_windup = false;
};

class SlideModel {
public:
    SlideModel(const Physics& ph, double t_roll, const SlideOptions& o = SlideOptions());

    using Standing = std::function<int(int)>;

    int roll(const Grid& G, int from, int to, int pivot, const Standing& standing, int units = 1);

    Slide roll_in(const std::vector<QR>& sites, const std::vector<int>& holds, QR from, QR to, int pivot_index, int units = 1) const;

    Slide move_real(std::vector<RealBody>& bodies, int kf, int kt, int units) const;

    std::vector<Slide> slides;
    std::vector<long> used;
    long solved = 0, looked_up = 0;
    const SlideOptions& options() const { return o; }
    const Physics& physics() const { return ph; }

private:
    Physics ph;
    double t_roll;
    SlideOptions o;
    MagnetLaw law_;
    std::unordered_map<std::string, int> known_;

    struct Place { int dq, dr, hold; };
    Slide simulate(const std::vector<Place>& standing, int kf, int kt, int units, const std::vector<RealPose>* starts,
                   std::vector<RealPose>* ends, int free_radius, double show, const std::vector<char>* walls,
                   const std::vector<char>* magnets) const;
};

}
