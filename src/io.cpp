#include "io.hpp"

#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

#include "shapes.hpp"

namespace lat {

void write_run(const std::string& prefix, const Problem& pb, const Plan& plan, bool steps) {
    const Grid& G = plan.grid;
    {
        std::ofstream f(prefix + "_start.csv");
        f << "module,q,r,holds_q,holds_r\n";
        for (size_t i = 0; i < plan.start_site.size(); i++) {
            int s = plan.start_site[i], p = plan.start_parent[i];
            f << i << ',' << G.q(s) << ',' << G.r(s) << ',';
            if (p >= 0) f << G.q(p) << ',' << G.r(p) << '\n';
            else f << ",\n";
        }
    }
    write_sites(prefix + "_target.txt", pb.target);
    {
        std::ofstream f(prefix + "_moves.csv");
        f << "module,from_q,from_r,to_q,to_r,depart_s,arrive_s,rolls,switches,holds_q,holds_r\n" << std::setprecision(17);
        for (const Move& m : plan.moves)
            f << m.mod << ',' << G.q(m.src) << ',' << G.r(m.src) << ',' << G.q(m.dst) << ',' << G.r(m.dst) << ',' << m.depart << ',' << m.arrive
              << ',' << m.rolls << ',' << m.switches << ',' << G.q(m.parent) << ',' << G.r(m.parent) << '\n';
    }
    if (steps && plan.have_actions) {
        std::ofstream f(prefix + "_steps.csv");
        f << "module,type,from_q,from_r,to_q,to_r,pivot_q,pivot_r,t0_s,t1_s\n" << std::setprecision(17);
        for (const Action& a : plan.actions)
            f << a.mod << ',' << (a.type == ROLL ? "roll" : "switch") << ',' << G.q(a.from) << ',' << G.r(a.from) << ',' << G.q(a.to) << ','
              << G.r(a.to) << ',' << G.q(a.piv) << ',' << G.r(a.piv) << ',' << a.t0 << ',' << a.t1 << '\n';
    }
    if (plan.frame_dt > 0) {
        std::ofstream f(prefix + "_frames.csv");
        // phase: 0 holds a neighbour, 1 magnet retracts, 2 retracted magnet turns, 3 magnet extends, 4 rolls
        // holds = the neighbour the magnet is on (its own site if none); to = where it rolls to (phase 4) or
        // the neighbour the magnet turns to (phase 2); part = how far the phase has got, 0 .. 1
        f << "frame,module,q,r,holds_q,holds_r,phase,to_q,to_r,part\n";
        for (const Sample& s : plan.samples) {
            int h = s.hold >= 0 ? s.hold : s.site;
            f << s.frame << ',' << s.mod << ',' << G.q(s.site) << ',' << G.r(s.site) << ',' << G.q(h) << ',' << G.r(h) << ',' << (int)s.phase
              << ',' << G.q(s.to) << ',' << G.r(s.to) << ',' << s.frac << '\n';
        }
    }
}

static std::vector<std::vector<std::string>> read_csv(const std::string& path, bool must_exist) {
    std::ifstream f(path);
    if (!f) {
        if (must_exist) throw std::runtime_error("cannot open " + path);
        return {};
    }
    std::vector<std::vector<std::string>> rows;
    std::string line;
    std::getline(f, line);   // header
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::vector<std::string> cells;
        std::string cell;
        std::istringstream is(line);
        while (std::getline(is, cell, ',')) cells.push_back(cell);
        if (line.back() == ',') cells.push_back("");
        rows.push_back(cells);
    }
    return rows;
}

Plan read_run(const std::string& prefix) {
    auto start = read_csv(prefix + "_start.csv", true);
    auto moves = read_csv(prefix + "_moves.csv", true);
    auto steps = read_csv(prefix + "_steps.csv", false);
    std::vector<QR> target = read_sites(prefix + "_target.txt");
    if (start.empty()) throw std::runtime_error(prefix + "_start.csv has no modules");
    if (steps.empty()) throw std::runtime_error(prefix + "_steps.csv is missing or empty: run with --steps yes to be able to check");
    auto I = [](const std::string& s) { return std::stoi(s); };
    int qmin = I(start[0][1]), qmax = qmin, rmin = I(start[0][2]), rmax = rmin;
    auto grow = [&](int q, int r) {
        qmin = std::min(qmin, q), qmax = std::max(qmax, q), rmin = std::min(rmin, r), rmax = std::max(rmax, r);
    };
    for (auto& r : start) {
        if (r.size() < 3) throw std::runtime_error("bad line in " + prefix + "_start.csv");
        grow(I(r[1]), I(r[2]));
    }
    for (const QR& t : target) grow(t.q, t.r);
    for (auto& r : steps) {
        if (r.size() < 10) throw std::runtime_error("bad line in " + prefix + "_steps.csv");
        grow(I(r[2]), I(r[3])), grow(I(r[4]), I(r[5])), grow(I(r[6]), I(r[7]));
    }
    Plan plan;
    plan.grid.init(qmin, qmax, rmin, rmax, 4);
    const Grid& G = plan.grid;
    const int n = (int)start.size();
    plan.start_site.assign(n, -1);
    plan.start_parent.assign(n, -1);
    for (auto& r : start) {
        int m = I(r[0]);
        if (m < 0 || m >= n) throw std::runtime_error("module numbers in _start.csv must be 0 .. n-1");
        plan.start_site[m] = G.idx(I(r[1]), I(r[2]));
        if (r.size() >= 5 && !r[3].empty() && !r[4].empty()) plan.start_parent[m] = G.idx(I(r[3]), I(r[4]));
    }
    for (int s : plan.start_site)
        if (s < 0) throw std::runtime_error("a module is missing in _start.csv");
    plan.target.assign(G.size(), 0);
    for (const QR& t : target) plan.target[G.idx(t.q, t.r)] = 1;
    for (auto& r : moves) {
        if (r.size() < 11) throw std::runtime_error("bad line in " + prefix + "_moves.csv");
        plan.moves.push_back(Move{I(r[0]), G.idx(I(r[1]), I(r[2])), G.idx(I(r[3]), I(r[4])), G.idx(I(r[9]), I(r[10])), std::stod(r[5]), std::stod(r[6]),
                                  I(r[7]), I(r[8])});
    }
    for (auto& r : steps)
        plan.actions.push_back(Action{I(r[0]), G.idx(I(r[2]), I(r[3])), G.idx(I(r[4]), I(r[5])), G.idx(I(r[6]), I(r[7])), std::stod(r[8]), std::stod(r[9]),
                                      (uint8_t)(r[1] == "roll" ? ROLL : SWITCH)});
    plan.have_actions = true;
    int filled = 0;
    {
        std::vector<int32_t> at(plan.start_site);
        for (const Move& m : plan.moves) at[m.mod] = m.dst;
        for (int s : at) filled += plan.target[s] ? 1 : 0;
    }
    plan.complete = filled == n && (int)target.size() == n;
    return plan;
}

double json_number(const std::string& path, const std::string& key, double fallback) {
    std::ifstream f(path);
    if (!f) return fallback;
    std::stringstream ss;
    ss << f.rdbuf();
    std::string text = ss.str(), k = "\"" + key + "\":";
    size_t p = text.find(k);
    if (p == std::string::npos) return fallback;
    try {
        return std::stod(text.substr(p + k.size()));
    } catch (...) {
        return fallback;
    }
}

}  // namespace lat
