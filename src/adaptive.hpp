#pragma once
// Interface only: the implementation is not part of the public version of lattice_sim.
#include <string>
#include <vector>

#include "core.hpp"
#include "forces.hpp"
#include "simulator.hpp"
#include "slide.hpp"

namespace lat {

struct AdaptiveOptions {
    int tries = 4;
    double seat = 1.0;
    bool finish = true;
    bool ban = true;
    bool amnesty = true;
    bool resync = true;
    double foreign_shuts = 0.7;
    double time_limit = 0;
    std::string trace;
    bool resync_contact = false;
    bool lock = true;
    int peel = 2;
    bool open_first = false;
    bool gather = false;
    int centre_q = 0, centre_r = 0, gather_radius = 0, gather_step = 1;
    int tighten = 0;
    std::vector<QR> still;
    std::vector<QR> foreign;
    std::vector<double> foreign_x, foreign_y;
    std::vector<QR> real_at;
    std::vector<double> real_x, real_y;
    bool park = false;
    double fit_open = 0.0;
    bool fit_ot = false;
    bool crawl = false;
    bool travel = false;
    int travel_step = 2;
    int to_q = 0, to_r = 0;
    bool travel_legs = false;
    bool regather_at_tail = false;
    int regather = 8;
    double travel_in = 2.0 / 3;
    bool via = false;
    int via_q = 0, via_r = 0;
    int crawl_span = 7, crawl_step = 2;
    double gather_room = 1.3;
    bool walk = false;
    int walk_steps = 60, walk_patience = 6;
    bool patch_out = false;
    int thaw = 0;
    bool cover_out = false;
    bool leave_out = false;
    bool snap = false;
    bool fresh_bonds = false;
    bool skip_levels = false;
    double gather_pull = 4.0;
    std::vector<QR> then_shape;
    bool keep = false;
    bool quiet = true;
};

struct AdaptiveStats {
    int plans = 0;
    long failed = 0;
    long refused = 0;
    long reseated = 0;
    long moved_site = 0;
    int stopped = 0;
    int lost = 0;
    long banned = 0;
    long squeezed = 0;
    long squeezed_ok = 0;
    int amnesties = 0;
    long resyncs = 0, resynced = 0;
    bool gathered = false;
    int gather_move = 0;
    int parks = 0, unparked = 0;
    std::vector<double> park_t, park_left_t;
    std::vector<int> park_q, park_r;
    int fit_inside = -1;
    int regathers = 0;
    int travel_steps = 0, travel_left = 0;
    double travel_t0 = -1, travel_t1 = -1;
    std::vector<double> way_t;
    std::vector<int> way_q, way_r;
    int gather_rounds = 0;
    int left_in = 0, patch = 0;
    int lumps = 0, lumps_joined = 0;
    long walks = 0, walked = 0;
    long touch_ended = 0;
    int thaws = 0;
    int left_behind = 0;
    long tightened = 0;
    int loose_pairs = 0;
    int loose_before = 0, loose_before6 = 0, loose_after = 0, loose_after6 = 0;
    int gather_in = 0, gather_out = 0;
    long gather_failed = 0;
    int gather_plans = 0;
    double gather_t = 0.0;
    double gather_mean = 0.0, gather_largest = 0.0;
    std::string gather_ended;
    int fit_dq = 0, fit_dr = 0, fit_both = 0;
    long locks = 0;
    long double_locks = 0;
    long rebonds = 0;
    double pauses = 0.0;
    int have_to_move = 0;
    int in_target = 0, target = 0;
    int standing_outside = 0;
    std::string ended;
    std::string detail;
    double planning_s = 0.0;
    double first_fail_t = -1.0;
};

struct FailedRoll {
    double t = 0;
    int32_t mod = 0, from = 0, to = 0, pivot = 0;
    int units = 1;
    double short_of = 0;
    bool ran = true;
    bool off_pivot = false;
    bool wedged = false;
};

struct AdaptiveRun {
    Plan plan;
    CheckResult chk;
    AdaptiveStats st;
    std::vector<int32_t> end_site;
    std::vector<FailedRoll> failed_rolls;
    std::string warning;
};

AdaptiveRun run_adaptive(const Problem& pb, const Params& pr, const RunOptions& ro, ForceModel* forces, double required,
                         SlideModel* slides, double slide_below, const AdaptiveOptions& ao);

}
