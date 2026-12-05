// Start and target shapes. "Offset rows": column c of row r is the site (q = c - floor(r / 2), r),
// so a block looks like a rectangle.
#pragma once
#include <string>
#include <vector>

#include "core.hpp"

namespace lat {

inline QR cr(int c, int r) { return QR{c - (r >= 0 ? r / 2 : -((-r + 1) / 2)), r}; }

void block_layout(int n, int& rows, int& cols);                 // 4 : 5 block for about n modules
std::vector<QR> make_block(int rows, int cols);
std::vector<QR> make_line(int n, int cols);                     // row 0, centred under a block of `cols`
std::vector<QR> make_u(int n, int width, int thick, bool open_corners = false);            // U with exactly n sites, open at the top
std::vector<QR> make_rect(int n, int width);                    // rows of `width` from the bottom, n sites
// U on its side, open to the right, with exactly n sites: a back of `thick` columns over `across` rows, and the two
// arms (the top and the bottom `thick` rows) running along the lattice rows. Such arms have smooth sides.
std::vector<QR> make_u_side(int n, int across, int thick);
// a roundish cluster of n modules with a ragged edge (the same seed gives the same cluster); ragged in module diameters
std::vector<QR> make_blob(int n, long seed, double ragged = 0.9);
// Slide the target over the start so that as many of its sites as possible are occupied already (it is not turned).
// Returns the number of such sites; dq, dr: how far the target was moved.
int fit_target(const std::vector<QR>& start, std::vector<QR>& target, int& dq, int& dr);
// The same, but a module that would come to lie in an opening of the shape counts `shut_in` against the placement: a
// site that is not of the shape and has sites of the shape on both sides along one of the three lines of the lattice
// (the inside of a U). Such a module is walled in by the shape and has to be dug out from between its neighbours.
// With a big shut_in the shape is put where its openings lie outside the modules. inside: how many are in an opening.
// Among such placements it also counts how far the shape reaches from the modules: the number of steps, from site
// to site of the shape, from the sites that are occupied to the furthest one (`reach` against the placement for each
// step). So a U is put with the lump under the middle of its bottom, from where both arms are equally far, and not with
// the lump on one arm, from where the other arm is a long thin way off.
int fit_target_open(const std::vector<QR>& start, std::vector<QR>& target, int& dq, int& dr, double shut_in, int& inside, double reach = 1.0);
std::vector<QR> read_art(const std::string& path);              // a drawing: every '#' is a module, lines are rows
std::vector<QR> read_sites(const std::string& path);            // lines "q r" (or "q,r"); '#' comments
bool write_sites(const std::string& path, const std::vector<QR>& s);

}  // namespace lat
