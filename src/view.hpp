// The interactive viewer: one HTML page that holds the whole run and plays it in a browser.
#pragma once
#include <string>
#include <vector>

#include "core.hpp"
#include "groups.hpp"
#include "slide.hpp"

namespace lat {

// Writes the page. The plan must have the compact steps (RunOptions::compact_steps).
// summary_json: the text of PREFIX_summary.json. template_file: another page to use instead of the built-in one.
// support: the support factor of every step that is a roll (see forces.hpp), in the order of the steps, or nullptr;
// factors from support_cap on were not worked out further; support_need is the factor a roll must have.
// The page keeps one byte per step: the factor in 200 parts of support_cap, rounded so that a roll is below
// support_need in the page exactly when it is below it here.
// slides: the motions that push something away (see slide.hpp): at which step each starts and which of `all` it is.
struct ViewSlides {
    const std::vector<Slide>* all = nullptr;
    const std::vector<uint32_t>* step = nullptr;
    const std::vector<int32_t>* id = nullptr;
    double tolerance = 0.0;              // m
    // a run that went on from where the modules really are: every change of place in time order (pitches, lattice coordinates)
    bool carry = false;
    bool adaptive = false;          // the run was planned again whenever a roll failed: a module can have several moves
    int goal = 0;                   //   and this many modules had to get into the target
    const std::vector<double>* real_t = nullptr;
    const std::vector<uint32_t>* real_m = nullptr;
    const std::vector<float>*real_x = nullptr, *real_y = nullptr, *real_a = nullptr;
    const std::vector<uint8_t>* real_f = nullptr;   // 0 on its site again, 1 at x, y, 2 the same and it has given up
    double max_off = 0.0;                // pitches: the furthest a module that goes on is from its site
    double pitch = 0.0;                  // m
    double stop_t = -1.0;                // s: when the run stops in reality (-1: it does not)
    std::string stop_why;
};
void write_view(const std::string& path, const Plan& plan, const Params& pr, const std::string& summary_json, const std::string& template_file,
                const std::vector<float>* support = nullptr, double support_cap = 0.0, double support_need = 0.0,
                const ViewSlides* slides = nullptr, const std::vector<GroupInfo>* groups = nullptr);

// how large the page will be, in bytes (to warn before writing a huge one)
double view_size(const Plan& plan, bool with_support = false);

void open_in_browser(const std::string& path);

}  // namespace lat
