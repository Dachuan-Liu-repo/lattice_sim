// Several groups on the floor at the same time. Every group is a block of its own that turns into a shape of
// its own; a module can only roll on other modules, so the groups do not exchange modules. They are planned
// one by one with the same algorithm and then put side by side into one plan, which the simulator checks,
// judges and shows as a whole.
#pragma once
#include <string>
#include <vector>

#include "core.hpp"

namespace lat {

struct GroupSpec {
    std::string shape;          // u, rect or line
    int n = 0;                  // modules asked for (a block is always full, so it can be a few more)
    int rows = 0, cols = 0;     // of its block (0 = 4 : 5, as for a single group)
};

// "6": six groups of different sizes and shapes with about n_total modules together.
// "u:300,rect:200,line:24,u:120:6x20": as listed (shape:modules, or shape:modules:ROWSxCOLS for the block).
std::vector<GroupSpec> parse_groups(const std::string& spec, int n_total);

struct GroupPart {              // one group, in its own coordinates
    Problem pb;
    std::string name;           // "block 12 x 15 -> U"
    int rows = 0, cols = 0;
    std::string warning;
};
GroupPart make_group(const GroupSpec& g);

struct GroupInfo {              // where a group is in the merged plan
    std::string name;
    int first = 0, n = 0;       // its modules are first .. first + n - 1
    QR shift{0, 0};             // added to its own sites
    double x0 = 0, x1 = 0, y0 = 0, y1 = 0;   // its box on the floor in pitches, start and target together
    int to_move = 0;
    long moves = 0;
    double makespan = 0;
    bool complete = false;
};

// where each group goes: the boxes side by side in rows, `gap` sites apart (as shifts of the sites)
std::vector<GroupInfo> lay_out(const std::vector<GroupPart>& parts, int gap);

Problem merge_problems(const std::vector<GroupPart>& parts, const std::vector<GroupInfo>& where);

// one plan from the plans of the groups, each shifted to its place; no picture frames
Plan merge_plans(const std::vector<const Plan*>& parts, const std::vector<GroupInfo>& where);

// Many small random groups that all become one U. The groups are chains (straight ones and bent ones) and lumps of
// about `size` modules. A module can only roll on other modules, so the groups are joined into one loose net: each
// hangs on to an earlier one with one module, and keeps three sites clear of everything else, so that a module can
// walk past everywhere. The net lies around the place of the U; one chain reaches into it, and that is where the U
// begins to grow.
struct RandomSpec {
    int groups = 100;
    int size = 10;              // modules in a group, about (7 to 13 for 10)
    double chains = 0.6;        // share of the groups that are chains (six in ten of those straight, the rest bent)
    uint64_t seed = 1;
};
struct RandomScene {
    Problem pb;                 // start: the net, group after group; target: the U
    std::vector<int> first;     // first module of every group, and the number of modules at the end
    std::vector<char> kind;     // per group: 's' the chain into the U, 'c' straight chain, 'b' bent chain, 'l' lump
    int width = 0, thick = 0, rows = 0;   // of the U
    int straight = 0, bent = 0, lumps = 0;
};
RandomScene make_random_groups(const RandomSpec& spec);

// modules in transit at the same time in a plan: the most and the average over the run
void transit_figures(const Plan& plan, double makespan, int& most, double& mean);

}  // namespace lat
