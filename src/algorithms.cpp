// The table of algorithms. A new algorithm needs one more entry here.
#include "algorithm.hpp"
#include "planner.hpp"

namespace lat {

template <class T>
static std::unique_ptr<Algorithm> make(const Problem& pb, const Params& pr, const RunOptions& ro) {
    return std::unique_ptr<Algorithm>(new T(pb, pr, ro));
}

const std::vector<AlgorithmInfo>& algorithms() {
    static const std::vector<AlgorithmInfo> table = {
        {"surface", "centralized: fill the target layer by layer with the nearest free module; modules move at the same time under priority rules",
         &make<SurfacePlanner>},
    };
    return table;
}

}  // namespace lat
