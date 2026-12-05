// Lattice-level model of the rolling magnetic modules (no forces).
//
// Sites of a hexagonal lattice in axial coordinates (q, r). A module occupies one site.
// Every module has ONE magnet: extended it holds on to one neighbour, retracted it holds nothing.
//   bond   a module that is part of the structure keeps its magnet on a neighbour ("parent");
//          the bonds form a tree, so the structure stays in one piece
//   ROLL   a module rolls 60 deg around the neighbour its magnet holds (the pivot) to the next
//          site around that pivot; the site it enters and the site on the far side of the gap
//          it passes through must be empty
//   SWITCH retract the magnet, point it at another neighbour, extend it again
// Times: t_roll per 60 deg, t_switch = 2 * stroke + re-point.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace lat {

// the six neighbours, counter-clockwise; DQ/DR[k] = DQ/DR[k-1] + DQ/DR[k+1]
static const int DQ[6] = {1, 0, -1, -1, 0, 1};
static const int DR[6] = {0, 1, 1, 0, -1, -1};

struct QR {
    int q, r;
};

inline int hexdist(int q1, int r1, int q2, int r2) {
    int dq = q1 - q2, dr = r1 - r2;
    return (std::abs(dq) + std::abs(dr) + std::abs(dq + dr)) / 2;
}

// dense storage for a bounded part of the lattice; a site is an index into the arrays
struct Grid {
    int q0 = 0, r0 = 0, W = 0, H = 0;
    int off[6] = {0, 0, 0, 0, 0, 0};
    void init(int qmin, int qmax, int rmin, int rmax, int margin) {
        q0 = qmin - margin;
        r0 = rmin - margin;
        W = qmax - qmin + 1 + 2 * margin;
        H = rmax - rmin + 1 + 2 * margin;
        for (int k = 0; k < 6; k++) off[k] = DQ[k] + DR[k] * W;
    }
    int size() const { return W * H; }
    bool inner(int s) const { const int c = s % W, y = s / W; return c >= 1 && c < W - 1 && y >= 1 && y < H - 1; }   // every neighbour of s is on the grid
    int idx(int q, int r) const { return (r - r0) * W + (q - q0); }
    int q(int s) const { return s % W + q0; }
    int r(int s) const { return s / W + r0; }
    int dist(int a, int b) const { return hexdist(q(a), r(a), q(b), r(b)); }
    // direction k with b == a + off[k], or -1 if a and b are not neighbours
    int dir(int a, int b) const {
        int d = b - a;
        for (int k = 0; k < 6; k++)
            if (off[k] == d) return k;
        return -1;
    }
};

struct Params {
    double t_roll = 1.0;      // s for a 60 deg roll
    double t_stroke = 20.0;   // s for one magnet extension or retraction
    double t_repoint = 1.0;   // s to turn the retracted magnet to the new neighbour
    int max_movers = 0;       // cap on modules in transit at the same time (0 = only the spacing rules)
    bool open_rolls = false;  // a module only rolls if the site straight opposite its pivot is empty (it is not wedged in a pocket)
    int leave_most = -1;      // a module only rolls if the roll takes it away from at most this many of the modules it lies against
                              // beside its pivot (-1: any number). With magnets in the shells each of them holds it back
    unsigned start_mask = 0xff;  // which starts of a roll are possible at all, by what lies against the rolling module beside its
                              // pivot: bit (a + 2 b + 4 c) for a = the site behind it next to the pivot, b = the one after that,
                              // c = the one straight opposite the pivot (1 = a module there). 0xff: every start
    bool keep_free = false;   // a place is not filled while that would leave a module that still has to go with no possible start
    double t_switch() const { return 2.0 * t_stroke + t_repoint; }
};

enum : uint8_t { ROLL = 0, SWITCH = 1, ATTEMPT = 2 };   // ATTEMPT: a roll that did not get anywhere (only inside the simulator)

struct Action {      // one step of one module, sites are Grid indices
    int32_t mod;
    int32_t from, to;   // SWITCH: from == to == where the module is
    int32_t piv;        // ROLL: pivot; SWITCH: the neighbour the magnet holds afterwards
    double t0, t1;
    uint8_t type;
};

struct Move {        // one module going from its start site to a target site
    int32_t mod, src, dst;
    int32_t parent;     // neighbour its magnet holds at the end (its bond)
    double depart, arrive;
    int32_t rolls, switches;
};

struct Problem {
    std::vector<QR> start;    // module i starts at start[i]
    std::vector<QR> target;   // same number of sites
};

// what a module in transit is doing at the time of one picture frame
enum : uint8_t { HOLD = 0, RETRACT = 1, REPOINT = 2, EXTEND = 3, ROLLING = 4 };

struct Sample {      // a module in transit at the time of one picture frame
    int32_t frame, mod, site;
    int32_t hold;    // neighbour its magnet holds (HOLD, ROLLING), lets go of (RETRACT, REPOINT) or reaches for (EXTEND)
    int32_t to;      // ROLLING: the site it rolls to; REPOINT: the neighbour the magnet turns to; otherwise == site
    uint8_t phase;
    float frac;      // how far the phase has got, 0 .. 1
};

// The result of an algorithm: everything the simulator, the checker and the pictures need.
struct Plan {
    Grid grid;
    std::vector<int32_t> start_site;     // per module
    std::vector<int32_t> start_parent;   // per module: site its magnet holds at t = 0, -1 for the root
    std::vector<uint8_t> target;         // per site
    std::vector<Move> moves;
    std::vector<Action> actions;         // every roll and magnet switch; only if asked for (RunOptions::keep_actions)
    bool have_actions = false;
    bool complete = false;               // every target site filled
    double frame_t0 = 0.0;               // time of picture frame 0
    double frame_dt = 0.0;               // time between picture frames (0 = no samples)
    int frame_count = 0;
    std::vector<Sample> samples;         // modules in transit at the frame times frame_t0 + k * frame_dt
    // every step once more in a compact form, for the interactive viewer (RunOptions::compact_steps):
    // one byte per step, 0..5 = roll to the neighbour in that direction, 6..11 = magnet to the neighbour
    // in direction (code - 6); + 128 if the module waited before the step, the waits are in step_wait
    std::vector<uint32_t> move_first;    // per move the index of its first step, and one more entry at the end
    std::vector<uint8_t> step_code;
    std::vector<double> step_wait;
};

struct Physics {                    // SI units. The defaults are EXAMPLE values, not the data of a particular robot
    double radius = 0.040;          // of a module, m
    double mass = 0.500;            // kg
    double mu_floor = 0.35;         // module on the floor
    double mu_shell = 0.45;         // shell on shell
    double magnet_force = 65.0;     // N, pull between two touching modules when one magnet is extended
    double hold_torque = 1.25;      // N m at the shell that the spin drive of a module holds against
    double feet = 0.7;              // the floor carries a module on a ring of this radius, in module radii
    bool contacts = true;           // neighbours that only touch can push on each other
    double roller_friction = 1.0;   // the floor friction of the module that rolls, as a multiple of that of the others
                                    // (1 = all alike; 2 = the rolling module happens to stand twice as sticky)
    double g = 9.81;

    double drag() const { return mu_floor * mass * g; }   // N, the largest floor friction of one module
};

struct RunOptions {
    bool keep_actions = false;           // record every step (needed for the check and for the route map)
    double frame_t0 = 0.0;               // picture frames: the first one is at this time,
    double frame_dt = 0.0;               //   then one every frame_dt seconds (0 = none),
    int frame_count = 0;                 //   this many in all
    bool compact_steps = false;          // record every step in the compact form of the viewer
    class ForceModel* forces = nullptr;  // if set: plan only rolls whose pivot is held with a support factor of at
    double min_support = 0.0;            //   least min_support by the modules around it (see forces.hpp)
    // Planning again in the middle of a run (see adaptive.hpp):
    const Grid* grid = nullptr;                      // use this lattice instead of one fitted to the shapes
    bool partial = false;                            // there may be fewer modules than target sites, and modules that are
                                                     // not connected to the rest: those stay out of the plan
    const std::vector<int32_t>* bonds = nullptr;     // per module the site its magnet holds now (-1: none); kept where
                                                     // the rules of the bond tree allow it
    const std::vector<int32_t>* blocked = nullptr;   // sites nothing may enter (something stands there off the lattice)
    int root = -1;                                   // the module that holds the bond tree (-1: chosen as usual)
    const std::vector<char>* frozen = nullptr;       // per module: it stays where it is, whatever site that is
    const std::vector<QR>* parks = nullptr;          // sites outside the target where one module is to wait (see
                                                     // SurfacePlanner::corners): filled like target sites, before them
    bool loose = false;                              // the target is a REGION with room to spare (more sites than there
    bool skip_levels = false;           // when no place of a layer can be filled any more, go on with the next layer
    bool seams = false;                 // the shape lies against something that stands there for good (`blocked`): a place
                                        // is not filled while that would shut in an empty place next to it for ever, and
                                        // the place that would be shut in is filled first, whatever layer it belongs to
    double rank[3] = {0, 0, 0};         // which free place is filled next, learnt: gathering, per neighbour; a shape, per neighbour and per step from the middle
    std::vector<QR> centres;            // (loose) several lumps: a free place counts by its distance to the nearest of these
                                                     // are modules): the modules that stand outside it come in and
                                                     // settle against what stands in it already. Which free place is
                                                     // filled next: the one for which (steps to the modules that are
                                                     // still outside) + loose_pull x (steps to the centre) is least -
                                                     // near where they arrive, but drawn towards the middle, so that
                                                     // the lump grows solid from the middle and they do not have to
                                                     // walk around it. What comes of it need not be neat: a place
                                                     // that cannot be filled stays empty. The plan is complete when
                                                     // no module that can move stands outside the region. (Set
                                                     // `partial` as well.)
    int centre_q = 0, centre_r = 0;
    double loose_pull = 4.0;
    int peel = 0;                                    // in which order what has to leave is taken (the bonds of those
                                                     // modules decide it: a module can go when nobody holds it).
                                                     // 0: each holds one nearer to the root of the bond tree.
                                                     // 1: each holds one that lies deeper in (further from the empty
                                                     //    floor): taken from the open surface inwards.
                                                     // 2: each holds one nearer to the modules that stay: taken from
                                                     //    the far side, and what is left lies against the part that
                                                     //    stays to the end, as a lining, never as a loose chain
    bool lock_bonds = false;                         // choose the bonds so that the modules are locked: a module with one
                                                     // magnet can swing around the neighbour it holds, unless the two sites
                                                     // next to both of them are occupied. Among the neighbours the tree
                                                     // rules allow, each module then holds the one that locks it best.
    // Rolls that failed in the real motion are not planned again while the six sites around their start are occupied
    // as they were then (a module wedged between its pivot and the module opposite stays wedged; once one of them has
    // gone it is another roll).
    const std::vector<uint8_t>* banned = nullptr;    // per site: bit j is set if a roll from there in direction j is listed
    const std::vector<uint32_t>* ban_list = nullptr; // the list: site << 9 | direction << 6 | which of the six sites were occupied
    // Balancing the pushes (see SurfacePlanner::rebalance). A module that rolls past pushes the module it rolls around
    // away from itself a little, and a thin part of the structure does not come back. With balance > 0 the planner keeps
    // an account per standing module of the directions it was pushed in, and prefers a route - up to a few times
    // longer - whose rolls push the other way to one that pushes the same modules the same way once more.
    double balance = 0.0;                            // what one more push the same way costs, in rolls (0: off)
    const std::vector<float>* push_x = nullptr;      // per module: the account so far (in pushes), when a run is
    const std::vector<float>* push_y = nullptr;      //   planned again in the middle
};

}  // namespace lat
