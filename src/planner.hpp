// Surface planner: turns the start shape into the target shape.
//
// One move at a time is PLANNED, but moves are EXECUTED at the same time whenever the rules allow:
//   1. next target site: target sites are filled layer by layer, growing outwards from the part
//      of the target that is already occupied; inside a layer the site with the most occupied
//      neighbours first (so a layer grows without gaps)
//   2. module for it: breadth-first search over the free sites next to the structure, starting at
//      the target site, until it reaches a module that is not needed where it is, holds no other
//      module (a leaf of the bond tree) and can roll out of its place
//   3. timing: every step starts as early as possible, but after every earlier-planned module has
//      left the sites next to it (spacing), has finished using the same pivot, and after the
//      terrain it relies on is in place
// The simulator (simulator.hpp) replays the result and tests every rule again, independently.
#pragma once
#include <functional>
#include <queue>
#include <string>
#include <vector>

#include "algorithm.hpp"
#include "forces.hpp"
#include "core.hpp"

namespace lat {

class SurfacePlanner : public Algorithm {
public:
    SurfacePlanner(const Problem& pb, const Params& pr, const RunOptions& ro);
    bool run() override;
    std::string diagnose() override;
    int root_module() const { return root; }    // the module that never moves and holds the bond tree
    // With the start rule (Params::start_mask) a module that has rolled into a corner of 60 degrees lies against four
    // others and cannot go on: the way past that corner is closed to everybody. If one module stays in the corner, the
    // next one finds two corners of 120 degrees there and passes. After a run() that got stuck: the sites of that kind
    // that a free module can get to, the one nearest to a free target site first (RunOptions::parks for the next plan).
    std::vector<QR> corners();

protected:
    Params P;
    Grid G;
    bool keep;
    double frame_t0, frame_dt;              // frame_dt > 0: record what modules in transit do at the frame times
    long frame_n;
    bool compact;                           // record the steps in the compact form of the viewer
    ForceModel* fm;                         // force model, or nullptr
    double need;                            // support factor a roll must have
    int root = -1;                          // module that never moves and holds the bond tree
    bool why = false;               // (debugging, LAT_WHY in the environment) note for every place that is passed over why
    std::string why_log;
    const std::vector<char>* frozen = nullptr;   // per module: it is not to be moved (RunOptions::frozen)
    const std::vector<uint8_t>* banned = nullptr;   // rolls that are not to be planned (RunOptions::banned, ban_list)
    const std::vector<uint32_t>* ban_list = nullptr;
    bool is_banned(int from, int j, int ign) const;
    std::vector<int32_t> occ;               // per site: module, -1 free, -2 reserved
    std::vector<uint8_t> tgt;               // per site: belongs to the target shape
    std::vector<uint8_t> park;              // per site: a waiting place (RunOptions::parks); it counts as target as well
    std::vector<int32_t> park_sites;        //   those that are empty: offered with every layer, counted in none
    std::vector<int32_t> depth;             // per site: layer of an empty target site (>= 1), else -1
    std::vector<double> tb;                 // per site: nobody else may come next to it before this time
    std::vector<double> tp;                 // per site: its module is busy as a pivot until this time
    std::vector<int32_t> stamp, bpar, bdist; // breadth-first search
    int32_t stamp_id = 0;
    std::vector<int32_t> fstamp, fpar, fdist, fqueue, tried;   // second search, from a module towards the target
    int32_t fstamp_id = 0;
    std::vector<int32_t> bfs_queue;
    std::vector<int32_t> msite, mpar, mnch; // per module: site, bond parent (site), number of bond children

    std::vector<std::vector<int32_t>> level_sites;
    std::vector<int32_t> unfilled;
    int level = 1, remaining = 0;
    bool loose = false;                         // RunOptions::loose
    bool skip_levels = false;        // a layer that cannot be filled further does not keep the next ones waiting
    double rank[3] = {0, 0, 0};       // weights of the learnt order of the free places (RunOptions::rank)
    int left_out = 0;                           //   modules that can move and stand outside the region
    std::vector<int32_t> near_out;              //   per site: steps to the nearest of them at the start; for the free places
                                                //   of the region then the key they are filled by (RunOptions::loose)
    struct Cand {
        int count;
        double d2;
        int site;
        int key = 0;                            // (loose: minus the distance to the modules outside; the largest first)
        bool operator<(const Cand& o) const {
            if (key != o.key) return key < o.key;
            if (count != o.count) return count < o.count;
            if (d2 != o.d2) return d2 < o.d2;
            return site > o.site;
        }
    };
    std::priority_queue<Cand> heap;
    std::vector<int32_t> deferred;
    bool progress = false;
    double cx = 0.0, cy = 0.0;              // centre of the modules that have to leave
    std::priority_queue<double, std::vector<double>, std::greater<double>> cap_heap;

    bool is_free(int s) const { return occ[s] == -1; }
    bool is_mod(int s) const { return occ[s] >= 0; }
    int occ_count(int s) const;
    bool has_perm_nb(int s) const;
    bool enterable(int s) const;
    bool wedge_safe(int s);
    bool may_enter(int y) const;                               // could a module ever roll into the empty place y, as the sites around it are?
    bool seams = false;                                        // RunOptions::seams
    int doom = -1;                                             // the place that filling the place just asked about would shut in for ever
    int start_code(int from, int p, int to, int ign) const;    // what lies against a module that rolls from `from` round p towards `to`
    bool can_start(int a) const;                               // has the module on site a any roll it can start with?
    bool traps(int s);                                         // would filling s take the last possible start from a module that has to go?
    bool trap_rule = false;
    int trapped = 0;
    bool eligible(int s);
    double d2(int s) const;
    // pivot of the unit move a -> a + off[j] (site `ign` counts as empty), or -1 if the move is not possible.
    // With a force model the pivot must also be held well enough by the standing modules around it;
    // backwards = true asks that for the move in the other direction, a + off[j] -> a (searches that run from the target).
    int pivot_of(int a, int j, int ign = -1, bool backwards = false) const;

    void push_cand(int s);
    int pick_target();
    int find_source(int g, std::vector<int32_t>& route, std::vector<int32_t>& piv);
    bool route_from(int a, std::vector<int32_t>& route, std::vector<int32_t>& piv) const;
    bool route_forward(int a, int g, int max_len, std::vector<int32_t>& route, std::vector<int32_t>& piv);
    // balancing the pushes (RunOptions::balance)
    double balance = 0.0;
    std::vector<float> acx, acy;                // per site: the pushes the module standing there has had, as a sum of directions
    std::vector<double> fcost;
    void push_dir(int from, int to, int p, double& nx, double& ny) const;   // the direction a roll pushes its pivot in
    double push_cost(int from, int to, int p) const;                        // what that roll costs, in rolls
    void rebalance(int g, std::vector<int32_t>& route, std::vector<int32_t>& piv);
    void book(const std::vector<int32_t>& route, const std::vector<int32_t>& piv);
  public:
    long rerouted = 0, reroute_extra = 0;       // moves that took a longer route to balance the pushes, and the rolls that cost
  protected:
    // pivots of a given route for the module on route[0]; false if a step is not possible in the current structure
    bool pivots_for(const std::vector<int32_t>& route, std::vector<int32_t>& piv) const;
    // checks the route against the current structure, times it, records it and updates the structure
    bool schedule(int m, const std::vector<int32_t>& route, const std::vector<int32_t>& piv);
    void sample(int m, int site, int hold, int to, uint8_t phase, double from, double until);   // frames with from <= time < until
    void finish();
};

}  // namespace lat
