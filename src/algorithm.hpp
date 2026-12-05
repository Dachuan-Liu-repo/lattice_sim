// What every reconfiguration algorithm provides to the framework.
//
// An algorithm gets the problem (start sites, target sites), the timing parameters and the run
// options, and produces a Plan: which module goes where, when, by which steps. Everything after
// that - the rule check in the simulator, the files, the pictures, the scaling measurements -
// works on the Plan and does not care which algorithm made it.
//
// To add an algorithm: derive a class from Algorithm, implement run(), and add one line to the
// table in algorithms.cpp. It can then be chosen with --algorithm NAME.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "core.hpp"

namespace lat {

class Algorithm {
public:
    virtual ~Algorithm() {}
    virtual bool run() = 0;                       // fills `plan`; false if it could not finish
    virtual std::string diagnose() { return ""; } // after an unfinished run: what is left and why

    Plan plan;
    // figures every algorithm reports
    long n_rolls = 0, n_switches = 0;
    double makespan = 0.0;                        // time on the real robot until the last module has arrived
    double sum_transit = 0.0;                     // sum over modules of (arrival - departure)
    int n_surplus = 0;                            // modules that have to move
    int n_levels = 0;
    int max_in_transit = 0;
    double mean_in_transit = 0.0;
    long search_visits = 0;
    std::string stuck_reason, warning;
};

struct AlgorithmInfo {
    const char* name;
    const char* text;
    std::unique_ptr<Algorithm> (*make)(const Problem&, const Params&, const RunOptions&);
};

const std::vector<AlgorithmInfo>& algorithms();   // all registered algorithms (algorithms.cpp)

}  // namespace lat
