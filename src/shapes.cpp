#include "shapes.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace lat {

void block_layout(int n, int& rows, int& cols) {
    rows = std::max(1, (int)std::lround(std::sqrt(0.8 * n)));
    cols = (n + rows - 1) / rows;
}

std::vector<QR> make_block(int rows, int cols) {
    std::vector<QR> s;
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < cols; c++) s.push_back(cr(c, r));
    return s;
}

std::vector<QR> make_line(int n, int cols) {
    std::vector<QR> s;
    int c0 = -((n - cols) / 2);
    for (int c = 0; c < n; c++) s.push_back(cr(c0 + c, 0));
    return s;
}

// base: rows 0 .. thick-1 over the full width; above it two arms of `thick` columns.
// The arms grow row by row until n sites are used; an incomplete top row is filled from the outside in.
//
// The rows of the lattice lie half a site off each other, so the upright faces of the arms are zigzags, and where the
// inner face of an arm meets the base it makes a corner of 120 degrees on one side of the U and of 60 degrees on the
// other. A module that has rolled into the 60 degree corner lies against four others (two of the base, two of the arm)
// and with magnets in the shells it does not get out again (README, "Weak magnets in the shells"): nothing can go from the base up that arm.
// open_corners: the arm on that side is shifted one site inwards in every second row (its zigzag is turned the other
// way round), so that both corners are 120 degrees (three modules to lie against). The opening is then one site
// narrower in every second row; the number of modules in a row stays the same.
std::vector<QR> make_u(int n, int width, int thick, bool open_corners) {
    if (thick < 1 || width - 2 * thick < (open_corners ? 2 : 1)) throw std::runtime_error("U: need width > 2 * thickness");
    if (n < width * thick + 2 * thick) throw std::runtime_error("U: too few modules for this width and thickness");
    std::vector<QR> s;
    const bool top_odd = (thick - 1) & 1;       // the top row of the base lies half a site to the right
    for (int r = 0; (int)s.size() < n; r++) {
        if (r < thick) {
            for (int c = 0; c < width && (int)s.size() < n; c++) s.push_back(cr(c, r));
        } else {
            const bool off = open_corners && ((r - thick + 1) & 1);     // a row half a site off the top row of the base
            const int left = off && top_odd ? 1 : 0, right = off && !top_odd ? width - 2 : width - 1;
            for (int k = 0; k < thick && (int)s.size() < n; k++) {
                s.push_back(cr(left + k, r));
                if ((int)s.size() < n) s.push_back(cr(right - k, r));
            }
        }
    }
    return s;
}

std::vector<QR> make_u_side(int n, int across, int thick) {
    if (thick < 1 || across - 2 * thick < 1) throw std::runtime_error("U: need width > 2 * thickness");
    if (n < across * thick + 2 * thick) throw std::runtime_error("U: too few modules for this width and thickness");
    std::vector<QR> s;
    for (int c = 0; (int)s.size() < n; c++) {
        if (c < thick) {
            for (int r = 0; r < across && (int)s.size() < n; r++) s.push_back(cr(c, r));
        } else {                            // an incomplete last column is filled from the outside in, both arms alike
            for (int k = 0; k < thick && (int)s.size() < n; k++) {
                s.push_back(cr(c, k));
                if ((int)s.size() < n) s.push_back(cr(c, across - 1 - k));
            }
        }
    }
    return s;
}

std::vector<QR> make_blob(int n, long seed, double ragged) {
    if (n < 1) throw std::runtime_error("blob: no modules");
    // the n sites nearest to the middle, each counted a random bit further out than it is
    uint64_t x = 0x9E3779B97F4A7C15ull ^ (uint64_t)seed * 0xD1B54A32D192ED03ull;
    auto rnd = [&]() {                      // splitmix64: the same numbers on every machine
        uint64_t z = (x += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return (double)((z ^ (z >> 31)) >> 11) / 9007199254740992.0;
    };
    const int R = (int)std::ceil(std::sqrt(n / 2.7)) + 4;
    for (double rag = ragged;; rag *= 0.5) {
        struct C { double d; QR s; };
        std::vector<C> c;
        for (int r = -R; r <= R; r++)
            for (int q = -R; q <= R; q++) {
                const double px = q + 0.5 * r, py = 0.8660254037844386 * r;
                c.push_back(C{std::hypot(px, py) + rag * rnd(), QR{q, r}});
            }
        std::sort(c.begin(), c.end(), [](const C& a, const C& b) { return a.d != b.d ? a.d < b.d : a.s.r != b.s.r ? a.s.r < b.s.r : a.s.q < b.s.q; });
        std::vector<QR> s;
        for (int i = 0; i < n; i++) s.push_back(c[i].s);
        // one piece?
        std::vector<char> seen(n, 0);
        std::vector<int> st{0};
        seen[0] = 1;
        int got = 1;
        while (!st.empty()) {
            const QR a = s[st.back()];
            st.pop_back();
            for (int i = 0; i < n; i++)
                if (!seen[i]) {
                    const int dq = s[i].q - a.q, dr = s[i].r - a.r;
                    if ((dq == 1 && dr == 0) || (dq == -1 && dr == 0) || (dq == 0 && dr == 1) || (dq == 0 && dr == -1) || (dq == 1 && dr == -1) || (dq == -1 && dr == 1))
                        seen[i] = 1, got++, st.push_back(i);
                }
        }
        if (got == n || rag < 1e-3) return s;
    }
}

int fit_target(const std::vector<QR>& start, std::vector<QR>& target, int& dq, int& dr) {
    dq = dr = 0;
    if (start.empty() || target.empty()) return 0;
    int q0 = start[0].q, q1 = q0, r0 = start[0].r, r1 = r0, tq0 = target[0].q, tq1 = tq0, tr0 = target[0].r, tr1 = tr0;
    for (const QR& s : start) q0 = std::min(q0, s.q), q1 = std::max(q1, s.q), r0 = std::min(r0, s.r), r1 = std::max(r1, s.r);
    for (const QR& t : target) tq0 = std::min(tq0, t.q), tq1 = std::max(tq1, t.q), tr0 = std::min(tr0, t.r), tr1 = std::max(tr1, t.r);
    // every shift that puts some target site on some start site: dq in [q0 - tq1, q1 - tq0], dr likewise
    const int w = q1 - tq0 - (q0 - tq1) + 1, h = r1 - tr0 - (r0 - tr1) + 1;
    std::vector<int32_t> count((size_t)w * h, 0);
    for (const QR& t : target)
        for (const QR& s : start) count[(size_t)(s.r - t.r - (r0 - tr1)) * w + (s.q - t.q - (q0 - tq1))]++;
    int best = -1;
    long best_far = 0;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            const int c = count[(size_t)j * w + i], a = i + (q0 - tq1), b = j + (r0 - tr1);
            const long far = (long)a * a + (long)b * b + (long)a * b;     // (among equal ones: the smallest shift)
            if (c > best || (c == best && far < best_far)) best = c, best_far = far, dq = a, dr = b;
        }
    for (QR& t : target) t.q += dq, t.r += dr;
    return best;
}

int fit_target_open(const std::vector<QR>& start, std::vector<QR>& target, int& dq, int& dr, double shut_in, int& inside, double reach) {
    dq = dr = 0, inside = 0;
    if (start.empty() || target.empty()) return 0;
    int q0 = start[0].q, q1 = q0, r0 = start[0].r, r1 = r0, tq0 = target[0].q, tq1 = tq0, tr0 = target[0].r, tr1 = tr0;
    for (const QR& s : start) q0 = std::min(q0, s.q), q1 = std::max(q1, s.q), r0 = std::min(r0, s.r), r1 = std::max(r1, s.r);
    for (const QR& t : target) tq0 = std::min(tq0, t.q), tq1 = std::max(tq1, t.q), tr0 = std::min(tr0, t.r), tr1 = std::max(tr1, t.r);
    // the openings of the shape, in its own box
    const int bw = tq1 - tq0 + 1, bh = tr1 - tr0 + 1;
    std::vector<char> is((size_t)bw * bh, 0);
    for (const QR& t : target) is[(size_t)(t.r - tr0) * bw + (t.q - tq0)] = 1;
    auto shape = [&](int q, int r) { return q >= tq0 && q <= tq1 && r >= tr0 && r <= tr1 && is[(size_t)(r - tr0) * bw + (q - tq0)]; };
    static const int LQ[3] = {1, 0, 1}, LR[3] = {0, 1, -1};
    std::vector<QR> open;
    for (int r = tr0; r <= tr1; r++)
        for (int q = tq0; q <= tq1; q++) {
            if (shape(q, r)) continue;
            bool in = false;
            for (int l = 0; l < 3 && !in; l++) {
                bool a = false, b = false;
                for (int k = 1; k <= bw + bh && !a; k++) a = shape(q + k * LQ[l], r + k * LR[l]);
                for (int k = 1; k <= bw + bh && !b; k++) b = shape(q - k * LQ[l], r - k * LR[l]);
                in = a && b;
            }
            if (in) open.push_back(QR{q, r});
        }
    const int w = q1 - tq0 - (q0 - tq1) + 1, h = r1 - tr0 - (r0 - tr1) + 1;
    std::vector<int32_t> count((size_t)w * h, 0), shut((size_t)w * h, 0);
    for (const QR& t : target)
        for (const QR& s : start) count[(size_t)(s.r - t.r - (r0 - tr1)) * w + (s.q - t.q - (q0 - tq1))]++;
    for (const QR& t : open)
        for (const QR& s : start) shut[(size_t)(s.r - t.r - (r0 - tr1)) * w + (s.q - t.q - (q0 - tq1))]++;
    // how far the shape reaches from the sites that are occupied (steps from site to site of the shape)
    const int nt = (int)target.size();
    std::vector<int> id((size_t)bw * bh, -1);
    for (int k = 0; k < nt; k++) id[(size_t)(target[k].r - tr0) * bw + (target[k].q - tq0)] = k;
    std::vector<std::vector<int>> nb(nt);
    static const int NQ[6] = {1, 0, -1, -1, 0, 1}, NR[6] = {0, 1, 1, 0, -1, -1};
    for (int k = 0; k < nt; k++)
        for (int d = 0; d < 6; d++) {
            const int q = target[k].q + NQ[d], r = target[k].r + NR[d];
            if (shape(q, r)) nb[k].push_back(id[(size_t)(r - tr0) * bw + (q - tq0)]);
        }
    const int sw = q1 - q0 + 1, sh = r1 - r0 + 1;
    std::vector<char> occ((size_t)sw * sh, 0);
    for (const QR& s : start) occ[(size_t)(s.r - r0) * sw + (s.q - q0)] = 1;
    auto taken = [&](int q, int r) { return q >= q0 && q <= q1 && r >= r0 && r <= r1 && occ[(size_t)(r - r0) * sw + (q - q0)]; };
    std::vector<int> dist(nt), queue;
    auto depth = [&](int a, int b) {
        std::fill(dist.begin(), dist.end(), -1);
        queue.clear();
        for (int k = 0; k < nt; k++)
            if (taken(target[k].q + a, target[k].r + b)) dist[k] = 0, queue.push_back(k);
        int far = 0;
        for (size_t hd = 0; hd < queue.size(); hd++)
            for (int y : nb[queue[hd]])
                if (dist[y] < 0) dist[y] = dist[queue[hd]] + 1, far = std::max(far, dist[y]), queue.push_back(y);
        return far;
    };
    int best = -1;
    double best_score = -1e300;
    long best_far = 0;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            const int c = count[(size_t)j * w + i], a = i + (q0 - tq1), b = j + (r0 - tr1);
            if (c == 0) continue;
            const double score = c - shut_in * shut[(size_t)j * w + i] - (reach > 0 ? reach * depth(a, b) : 0.0);
            const long far = (long)a * a + (long)b * b + (long)a * b;
            if (score > best_score || (score == best_score && far < best_far))
                best_score = score, best = c, best_far = far, dq = a, dr = b, inside = shut[(size_t)j * w + i];
        }
    for (QR& t : target) t.q += dq, t.r += dr;
    return std::max(best, 0);
}

std::vector<QR> make_rect(int n, int width) {
    if (width < 1) throw std::runtime_error("rectangle: width must be at least 1");
    std::vector<QR> s;
    for (int r = 0; (int)s.size() < n; r++)
        for (int c = 0; c < width && (int)s.size() < n; c++) s.push_back(cr(c, r));
    return s;
}

// The last line of the file is row 0. A module is any of # X O @; everything else is empty.
std::vector<QR> read_art(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot open " + path);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(f, line)) lines.push_back(line);
    while (!lines.empty() && lines.back().find_first_not_of(" \t\r") == std::string::npos) lines.pop_back();
    std::vector<QR> s;
    for (size_t i = 0; i < lines.size(); i++) {
        int r = (int)(lines.size() - 1 - i);
        for (size_t c = 0; c < lines[i].size(); c++)
            if (std::string("#XO@").find(lines[i][c]) != std::string::npos) s.push_back(cr((int)c, r));
    }
    return s;
}

std::vector<QR> read_sites(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot open " + path);
    std::vector<QR> s;
    std::string line;
    while (std::getline(f, line)) {
        size_t h = line.find('#');
        if (h != std::string::npos) line.erase(h);
        for (char& ch : line)
            if (ch == ',' || ch == ';') ch = ' ';
        std::istringstream is(line);
        int q, r;
        if (is >> q >> r) s.push_back(QR{q, r});
    }
    return s;
}

bool write_sites(const std::string& path, const std::vector<QR>& s) {
    std::ofstream f(path);
    if (!f) return false;
    f << "# q r\n";
    for (const QR& x : s) f << x.q << ' ' << x.r << '\n';
    return true;
}

}  // namespace lat
