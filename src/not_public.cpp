// The force model, the local motion model, the magnet law and the adaptive runs are not part of the public
// version of lattice_sim. These stand in for them so that the rest builds; calling one stops the run with a message.
#include "adaptive.hpp"
#include "forces.hpp"
#include "magnet.hpp"
#include "slide.hpp"
#include <stdexcept>

namespace lat {

[[noreturn]] static void not_public(const char* what) {
    throw std::runtime_error(std::string(what) + " is not part of the public version of lattice_sim (run with --forces no)");
}

std::string limit_text(uint8_t) { return ""; }

ForceModel::ForceModel(const Physics& p) : ph(p) {}
Support ForceModel::roll(const Grid&, int, int, int, const Standing&, double) { not_public("the force model"); }
Support ForceModel::roll_in(const std::vector<QR>&, const std::vector<int>&, QR, QR, int, int) { not_public("the force model"); }
double ForceModel::grip() const { return 0.0; }          // (only written into the summary)
double ForceModel::servo_need() const { return 0.0; }

MagnetLaw::MagnetLaw(const Physics&) : radius_(0), face_(0), reach_(0), step_(0) {}

SlideModel::SlideModel(const Physics& p, double roll_time, const SlideOptions& opt) : ph(p), t_roll(roll_time), o(opt), law_(p) {}
int SlideModel::roll(const Grid&, int, int, int, const Standing&, int) { not_public("the local motion model"); }
Slide SlideModel::roll_in(const std::vector<QR>&, const std::vector<int>&, QR, QR, int, int) const { not_public("the local motion model"); }
Slide SlideModel::move_real(std::vector<RealBody>&, int, int, int) const { not_public("the local motion model"); }

AdaptiveRun run_adaptive(const Problem&, const Params&, const RunOptions&, ForceModel*, double, SlideModel*, double, const AdaptiveOptions&) {
    not_public("running with real positions (--carry adapt, --gather)");
}

}  // namespace lat
