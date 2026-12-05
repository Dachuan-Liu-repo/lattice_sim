// The files of a run. They are plain text so that other programs (the pictures in tools/, a
// spreadsheet, another simulator) can read them, and so that a plan made elsewhere can be checked.
//   PREFIX_start.csv    module, q, r, and the site its magnet holds at the start
//   PREFIX_target.txt   q r of every target site
//   PREFIX_moves.csv    one line per module that moves: from, to, departure, arrival, ...
//   PREFIX_steps.csv    every roll and magnet switch (optional, large)
//   PREFIX_frames.csv   where the modules in transit are at each picture frame (optional)
#pragma once
#include <string>

#include "core.hpp"

namespace lat {

void write_run(const std::string& prefix, const Problem& pb, const Plan& plan, bool steps);
// reads start, target, moves and steps into a Plan (for --check); throws std::runtime_error
Plan read_run(const std::string& prefix);
// the number after "key": in a small JSON file, or `fallback`
double json_number(const std::string& path, const std::string& key, double fallback);

}  // namespace lat
