// The simulation engine: the state of all modules, the rules of the model, and a clock.
//
// An algorithm (or a recorded plan) asks for steps; the engine starts a step only if every rule
// allows it at that moment, and finishes it when its time is up. The rules:
//   roll      the module's magnet holds a neighbour that is part of the structure (the pivot);
//             the site it rolls to is next to both, is empty, and so is the site on the far side
//             of the gap it rolls through
//   switch    the new neighbour is part of the structure and no other module in transit holds it
//   leaving   a module leaves the structure with its first step: it must not be on a target site,
//             no module may hold on to it, no module may be pivoting on it
//   spacing   two modules in transit are never on neighbouring sites
//   settle    a module in transit becomes part of the structure again: it must be on a target site
//             and hold a neighbour that is part of the target
// Used in two ways: replay_plan() checks a finished plan step by step (independent of whatever
// produced it), and an online algorithm can drive the engine directly with roll / switch_to / settle.
#pragma once
#include <limits>
#include <queue>
#include <string>
#include <vector>

#include "core.hpp"
#include "forces.hpp"
#include "slide.hpp"

namespace lat {

// support factors up to this value are worked out exactly when a run is judged; larger ones only as "at least this"
const double REPORT_UP_TO = 2.0;

// what the force model said about the rolls of a run
struct ForceStats {
    long rolls = 0;                 // rolls that were judged
    long weak = 0, failing = 0;     // with a support factor below the required one; below 1
    double lowest = 0.0;            // the smallest support factor, and where it was
    double lowest_t = 0.0;
    int lowest_mod = -1, lowest_pivot = -1;
    uint8_t lowest_limits = 0;
};

// what the motion model said about the rolls of a run (see slide.hpp)
struct SlideStats {
    long motions = 0;               // rolling motions that were simulated (several steps of 60 degrees in a row count as one)
    long not_held = 0;              // of these: something does not end where the lattice says (one or more of the next lines)
    long pushed = 0;                //   a standing module ends further from its place than the tolerance
    long failed = 0;                //   the rolling module does not get to its site at all
    double largest = 0.0;           // m: the largest distance a standing module ended from its place, and where
    double largest_t = 0.0;
    int largest_mod = -1, largest_pivot = -1;
    double first_t = -1.0;          // the first motion that was pushed: when, which module, around which site, how far
    int first_mod = -1, first_pivot = -1;
    double first_push = 0.0, first_miss = 0.0;    // m: a standing module from its place, the rolling module from its site
    // only when the run goes on from where the modules really are (Simulator::use_carry):
    long rests = 0;                 // times the modules around a magnet that had just taken hold were let come to rest
};

// Where the modules really are, against the lattice (when a run goes on from there).
struct RealStats {
    bool on = false;
    long off = 0;                   // modules further from their lattice site than the tolerance
    double largest = 0.0;           // m: the furthest of them, and which
    int largest_mod = -1;
    double mean = 0.0;              // m: the mean over all modules
    long stuck = 0;                 // modules that gave up: a roll of theirs ended more than 15 degrees short of its site,
                                    // or they came off their pivot. They stay where they are; they are not in the figures above
    long stuck_pocket = 0;          // of those: wedged at the start between the pivot and a module straight opposite
    long free_steps = 0;            // steps a module walked on by real contact, no lattice roll behind them
    long repivots = 0;              // rolls around another module than the lattice had it: the one the module really lay against
    long stuck_no_pivot = 0;        // of those: the module to roll around was not where the plan has it
    bool halted = false;            // the run was to stop at the first of them, and did (--carry stop)
    double halt_t = 0.0;            // the first of them: when, which, around which site
    int halt_mod = -1, halt_pivot = -1;
    double halt_short = 0.0;        // rad
    bool halt_off_pivot = false;
    bool halt_pocket = false;       // it started with a module straight opposite its pivot
};

// a module is somewhere else from now on (for the viewer): in pitches, in the coordinates of the lattice
struct RealEvent {
    double t;
    int32_t m;
    float x, y, a;                  // a: direction of its magnet, rad
    uint8_t flag;                   // 0: on its lattice site again, 1: at x, y, 2: at x, y and it has given up
};

class Simulator {
public:
    Simulator(const Grid& grid, const std::vector<int32_t>& start_site, const std::vector<int32_t>& start_holds,
              const std::vector<uint8_t>& target, const Params& pr);

    // state
    double now() const { return t_; }
    int modules() const { return n_; }
    int site_of(int m) const { return site_[m]; }
    int holds(int m) const { return mag_[m]; }            // site its magnet holds; -1: retracted, or the root
    bool in_transit(int m) const { return transit_[m] != 0; }
    bool busy(int m) const { return busy_[m] != 0; }      // in the middle of a step
    int module_at(int s) const { return occ_[s]; }        // -1: empty
    bool is_target(int s) const { return target_[s] != 0; }
    void set_target(const std::vector<uint8_t>& t) { target_ = t; }     // a run in stages: from now on this is where the modules belong
    // The lattice is read again from where the modules really stand (an adaptive run, nobody in transit): module m is
    // on site[m] from now on (-1: as before) and holds the module on hold[m] (-1: nobody). Nothing moves by this.
    std::string reregister(const std::vector<int32_t>& site, const std::vector<int32_t>& hold);
    int n_in_transit() const { return in_transit_; }
    const Grid& grid() const { return G; }

    // Steps. Each returns "" if the step has started, otherwise the reason why it is not allowed now.
    std::string roll(int m, int to);                      // 60 deg around the neighbour the magnet holds
    std::string switch_to(int m, int neighbour);          // retract, point at `neighbour`, extend
    std::string settle(int m);                            // become part of the structure

    void advance(double t);                               // let time pass until t; steps that end by then are finished
    double next_end() const { return running_.empty() ? std::numeric_limits<double>::infinity() : running_.top().end; }
    std::string end_check(bool want_target) const;        // "" if nobody is left in transit, (the shape is the target,) and the bonds hold

    // Forces: every roll is judged by the model (see forces.hpp). With refuse = true a roll whose pivot has less
    // support than `required` is not started; otherwise it is only counted in `forces`.
    void use_forces(ForceModel* model, double required, bool refuse) { fm_ = model, required_ = required, refuse_ = refuse; }
    ForceStats forces;
    double last_support = 0.0;      // support factor of the roll that started last

    // Motion: a roll whose support factor is below `below` is simulated with the modules around it (see slide.hpp).
    // Needs the force model. That never stops a roll; the result is counted in `slides`.
    void use_slides(SlideModel* model, double below) { sm_ = model, slide_below_ = below; }
    int next_units = 1;             // set before roll(): how many steps of 60 degrees around this pivot follow each other,
                                    // this one included (they are simulated as one motion); roll() sets it back to 1
    int last_slide = -1;            // the roll that started last: its number in SlideModel::slides, or -1 if none was
                                    // simulated (strong enough, or it continues a motion that was simulated already)
    SlideStats slides;

    // Carry: the run goes on from where the modules really are. A module that a roll pushed away stays there, a module
    // that rolls on it ends where that leads, and every later motion near it starts from that (needs use_slides).
    // A module whose roll ends more than 15 degrees short of its site, or that comes off its pivot, gives up and stays
    // where it is; the others go on, and whatever needed that module where the plan has it fails in its turn.
    // stop_first: the whole run stops at the first such module instead (that is what a strict executor
    // does). keep: remember every motion for the viewer.
    void use_carry(bool stop_first, bool keep);

    // Adaptive: a roll that does not get to its site in the real motion is not the end of that module. The motion is
    // kept (everybody is where it left them), the module stays on the lattice site it started from, and the roll is
    // listed in `failures` for whoever steers the run (see adaptive.hpp): it can put the module on the site it really
    // stands on now, let it take hold of a module it can reach, and plan the rest of the run again.
    struct Failure {
        int32_t m, pivot, from, to;     // sites
        double t0, t1;
        double short_of;                // rad
        bool off_pivot, ran;            // it came off its pivot; the motion was simulated (false: the pivot was out of reach)
        bool moved = false;             // it did roll and came to lie against a module, but not where the lattice has its new site
    };
    void use_adaptive() { adaptive_ = true; }
    std::vector<Failure> failures;
    // a module in transit that is not in a step: it is on site `site` from now on, holding the module on `hold`
    // (its magnet takes hold there, and the modules around come to rest)
    std::string relocate(int m, int site, int hold);
    // a module in transit that is not in a step walks on by real contact: it takes hold of the module it really lies
    // against and can roll around this way (sense +1: the way the lattice directions count up), and rolls until it
    // comes to lie against the next one. 0: it did; 1: there is nothing it can roll around that way; 2: it did not
    // get anywhere (or came off). The clock goes on by one change of magnet and one roll.
    int free_step(int m, int sense);
    // a standing module turns its magnet to another neighbour (the bookkeeping of a pause in which the structure
    // changes its bonds; the modules around come to rest)
    std::string rebond(int m, int neighbour);
    // a module is not part of the lattice any more: it stays where it really is, as an obstacle
    void lose(int m);
    // A module of another group, which this run does not move: it stands at (x, y) (m, world) for good. It is an obstacle
    // like a module that is lost, and its shell pulls like any other, but nothing pushes it away (in the motions it
    // is a wall): the group it belongs to holds it.
    void fix_at(int m, double x, double y);
    void place_at(int m, double x, double y);   // module m really stands at (x, y) (m, world) and not on its lattice site: a run before this one left it there
    bool fixed(int m) const { return !fixed_.empty() && fixed_[m]; }
    bool lost(int m) const { return carry_ && stuck_[m]; }
    bool has_pose(int m) const { return carry_ && pose_[m].set; }
    bool carries() const { return carry_; }
    bool halted() const { return real_.halted; }
    RealStats real_stats(double tolerance) const;
    void world(int m, double& x, double& y) const;       // where a module really is, m
    // (an experiment, not something a robot can do: every module that stands is put exactly on its lattice site)
    void snap_to_lattice() {
        for (int m = 0; m < n_; m++)
            if (!stuck_[m]) pose_[m] = RealPose(), off_[m] = 0;
    }
    bool is_stuck(int m) const { return carry_ && stuck_[m]; }
    std::vector<RealEvent> real_events;
    double max_off = 0.0;                                 // pitches: the furthest a module that goes on was from its site

    bool loose = false;             // a module may become part of the structure again anywhere, not only on the target
                                    // (for plans of other planners, in which a standing module re-points its magnet)
    long rolls = 0, switches = 0;
    long failed_rolls = 0;          // adaptive: rolling motions that did not get the module to its site
    int max_in_transit = 0;
    double last_settle = 0.0;

private:
    struct Run {
        double end;
        int32_t m, from, to;
        uint8_t type;
        bool operator>(const Run& o) const { return end > o.end; }
    };
    Grid G;
    Params P;
    int n_;
    double t_ = 0.0;
    int in_transit_ = 0;
    std::vector<uint8_t> target_;
    std::vector<int32_t> occ_, body_;       // per site: module on it; module in transit on it or rolling into it
    std::vector<int32_t> site_, mag_;       // per module
    std::vector<char> transit_, busy_;
    std::vector<int32_t> users_, kids_;     // per module: modules in transit holding it; bonded modules holding it
    std::priority_queue<Run, std::vector<Run>, std::greater<Run>> running_;
    ForceModel* fm_ = nullptr;
    double required_ = 0.0;
    bool refuse_ = false;
    SlideModel* sm_ = nullptr;
    double slide_below_ = 0.0;
    std::vector<int32_t> covered_;          // per module: following rolls that belong to a motion simulated already
    int pieces_ = 0;                        // separate groups at the start
    bool carry_ = false, stop_first_ = false, keep_ = false, adaptive_ = false;
    std::vector<RealPose> pose_;            // per module: where it really is, in world coordinates (set = false: on the lattice)
    std::vector<RealPose> shown_;           // per module: what the viewer was told last
    std::vector<uint8_t> shown_flag_;
    std::vector<char> stuck_;               // per module: it has given up
    std::vector<char> fixed_;               // per module: it belongs to another group and stands for good (fix_at)
    mutable std::vector<int32_t> scratch_;
    double lattice_x(int s) const;
    double lattice_y(int s) const;
    void gather(int centre, int roller, int origin, std::vector<RealBody>& bodies, std::vector<int>& mods) const;
    void give_up(int m, int p, int from, double t, double short_of, bool off_pivot, bool ran);
    std::vector<char> off_;                 // per module: far enough from the lattice that motions near it start from there
    std::vector<char> rolling_;             // per module: in the middle of a roll
    RealStats real_;
    void put(int m, const RealPose& p, double t, int ref, bool standing);
    bool off_near(int roller, int p) const;
    int touch_pivot(int m, int sense, int& kf) const;    // the module that m really lies against and can roll around this way
    void rest(int m);

    bool clear_around(int s, int m) const;
    std::string can_leave(int m) const;
    void leave(int m);
    std::string where(int s) const;
};

struct CheckResult {
    bool ok = false;
    std::string problem;                 // the first rule that was broken, with time and place
    int max_in_transit = 0;
    long rolls = 0, switches = 0;
    double makespan = 0.0;
    ForceStats forces;                   // if a force model was given
    std::vector<float> support;          // if asked for: the support factor of every step that is a roll (0 for the others)
    SlideStats slides;                   // if a motion model was given
    RealStats real;                      // if the run went on from where the modules really are
    std::vector<RealEvent> real_events;  // if asked for (with the support factors): every change of place, in time order
    std::vector<double> real_x, real_y;  // where every module is at the end (or when the run stopped), m, in world coordinates
    std::vector<char> real_stuck;        // which of them gave up on the way
    double max_off = 0.0;                // pitches
    std::vector<uint32_t> slide_step;    // if asked for: the steps at which a motion starts that pushes something away,
    std::vector<int32_t> slide_id;       //               and its number in SlideModel::slides
};

// Replays plan.actions and plan.moves in time order through a fresh Simulator.
// With a force model every roll is judged as well (that never makes the plan invalid; see CheckResult::forces).
// With a motion model as well, the rolls with a support factor below `slide_below` are simulated.
// loose: a module may have several moves, one after the other, and may come to stand on any site.
// carry: 0 no, 1 the run goes on from where the modules really are, and a module that cannot go on gives up while the
// others go on; 2 the same, but the whole run stops at the first such module (see Simulator::use_carry).
CheckResult replay_plan(const Plan& plan, const Params& pr, ForceModel* forces = nullptr, double required = 0.0, bool keep_support = false,
                        SlideModel* slides = nullptr, double slide_below = 0.0, int carry = 0, bool loose = false);

}  // namespace lat
