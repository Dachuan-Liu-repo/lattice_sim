#include "groups.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

#include "shapes.hpp"

namespace lat {

namespace {
int column(const QR& s) { return s.q + (s.r >= 0 ? s.r / 2 : -((-s.r + 1) / 2)); }

struct Box {
    int c0 = 1 << 30, c1 = -(1 << 30), r0 = 1 << 30, r1 = -(1 << 30);
    void add(const QR& s) {
        int c = column(s);
        c0 = std::min(c0, c), c1 = std::max(c1, c), r0 = std::min(r0, s.r), r1 = std::max(r1, s.r);
    }
};
Box box_of(const Problem& pb) {
    Box b;
    for (const QR& s : pb.start) b.add(s);
    for (const QR& s : pb.target) b.add(s);
    return b;
}
}  // namespace

std::vector<GroupSpec> parse_groups(const std::string& spec, int n_total) {
    std::vector<GroupSpec> out;
    if (spec.empty()) return out;
    if (spec.find_first_not_of("0123456789") == std::string::npos) {
        // a number: that many groups, each about 0.72 of the one before, with the shapes taken in turn
        const int k = std::stoi(spec);
        if (k < 1 || k > 64) throw std::runtime_error("--groups: between 1 and 64 groups");
        if (n_total < 6 * k) throw std::runtime_error("--groups: too few modules for " + spec + " groups (at least 6 each)");
        std::vector<double> w(k);
        double sum = 0;
        for (int i = 0; i < k; i++) sum += w[i] = std::pow(0.72, i);
        const char* turn[3] = {"u", "rect", "u"};
        int given = 0;
        for (int i = 0; i < k; i++) {
            GroupSpec g;
            g.n = std::max(6, (int)std::lround(n_total * w[i] / sum));
            g.shape = turn[i % 3];
            if (i % 3 == 2) {   // a flat, wide block for a change
                g.rows = std::max(2, (int)std::lround(std::sqrt(g.n / 3.0)));
                g.cols = (g.n + g.rows - 1) / g.rows;
            }
            given += g.n;
            out.push_back(g);
        }
        if (k >= 3) {           // the smallest becomes a line: of all shapes that is the one a rolling module bends most
            GroupSpec& g = out.back();
            g.shape = "line", g.rows = g.cols = 0;
            if (g.n > 30) given -= g.n - 30, g.n = 30;
        }
        out[0].n = std::max(6, out[0].n + n_total - given);
        return out;
    }
    std::stringstream ss(spec);
    std::string item;
    while (std::getline(ss, item, ',')) {
        if (item.empty()) continue;
        GroupSpec g;
        size_t a = item.find(':');
        if (a == std::string::npos) throw std::runtime_error("--groups: '" + item + "' is not shape:modules (for example u:300)");
        g.shape = item.substr(0, a);
        size_t b = item.find(':', a + 1);
        try {
            g.n = std::stoi(item.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1));
            if (b != std::string::npos) {
                size_t x = item.find('x', b + 1);
                if (x == std::string::npos) throw std::runtime_error("");
                g.rows = std::stoi(item.substr(b + 1, x - b - 1)), g.cols = std::stoi(item.substr(x + 1));
            }
        } catch (...) {
            throw std::runtime_error("--groups: cannot read '" + item + "' (shape:modules or shape:modules:ROWSxCOLS)");
        }
        if (g.shape != "u" && g.shape != "rect" && g.shape != "line") throw std::runtime_error("--groups: unknown shape '" + g.shape + "' (u, rect or line)");
        if (g.n < 2 || g.rows < 0 || g.cols < 0) throw std::runtime_error("--groups: '" + item + "' has too few modules");
        out.push_back(g);
    }
    if (out.empty()) throw std::runtime_error("--groups: no group given");
    return out;
}

GroupPart make_group(const GroupSpec& g) {
    GroupPart p;
    int rows = g.rows, cols = g.cols;
    if (rows == 0 || cols == 0) block_layout(g.n, rows, cols);
    p.rows = rows, p.cols = cols;
    p.pb.start = make_block(rows, cols);
    const int n = (int)p.pb.start.size();
    std::string target, shape = g.shape;
    int thick = std::max(1, (int)std::lround(cols / 4.0));
    if (shape == "u") {
        // the opening has to be two modules wide at least, and the walls two rows high above a floor as thick as they are
        while (thick > 1 && (cols - 2 * thick < 2 || n < (cols + 4) * thick)) thick--;
        if (cols - 2 * thick < 2 || n < (cols + 4) * thick) {
            shape = "rect";
            p.warning = "too small for a U with an opening: it becomes a rectangle instead";
        }
    }
    if (shape == "line") {
        p.pb.target = make_line(n, cols);
        target = "line";
    } else if (shape == "rect") {
        const int w = std::max(1, cols / 2);
        p.pb.target = make_rect(n, w);
        target = "rectangle " + std::to_string(w) + " wide";
    } else {
        p.pb.target = make_u(n, cols, thick);
        target = "U";
    }
    p.name = "block " + std::to_string(rows) + " x " + std::to_string(cols) + " -> " + target;
    return p;
}

std::vector<GroupInfo> lay_out(const std::vector<GroupPart>& parts, int gap) {
    std::vector<Box> boxes;
    double area = 0;
    int widest = 0;
    for (const GroupPart& p : parts) {
        boxes.push_back(box_of(p.pb));
        const Box& b = boxes.back();
        area += double(b.c1 - b.c0 + 1 + gap) * (b.r1 - b.r0 + 1 + gap);
        widest = std::max(widest, b.c1 - b.c0 + 1);
    }
    // rows of groups, about twice as wide as high on the screen (a row of sites is 0.87 of a column high)
    const int limit = std::max(widest, (int)std::lround(std::sqrt(area * 2.0 * 0.866)));
    std::vector<GroupInfo> out;
    int x = 0, base = 0, top = 0, first = 0;
    for (size_t i = 0; i < parts.size(); i++) {
        const Box& b = boxes[i];
        const int w = b.c1 - b.c0 + 1;
        if (x > 0 && x + w > limit) x = 0, base = top + gap;
        int rise = base - b.r0;
        if (rise % 2 != 0) rise++;                               // whole pairs of rows: the brick pattern of the rows stays as it is
        GroupInfo g;
        g.name = parts[i].name;
        g.first = first, g.n = (int)parts[i].pb.start.size();
        g.shift = QR{x - b.c0 - rise / 2, rise};
        g.x0 = x - 0.5, g.x1 = x + w, g.y0 = 0.8660254037844386 * (b.r0 + rise), g.y1 = 0.8660254037844386 * (b.r1 + rise);
        out.push_back(g);
        first += g.n;
        x += w + gap;
        top = std::max(top, b.r1 + rise + 1);
    }
    return out;
}

Problem merge_problems(const std::vector<GroupPart>& parts, const std::vector<GroupInfo>& where) {
    Problem pb;
    for (size_t i = 0; i < parts.size(); i++) {
        const QR d = where[i].shift;
        for (const QR& s : parts[i].pb.start) pb.start.push_back(QR{s.q + d.q, s.r + d.r});
        for (const QR& s : parts[i].pb.target) pb.target.push_back(QR{s.q + d.q, s.r + d.r});
    }
    return pb;
}

Plan merge_plans(const std::vector<const Plan*>& parts, const std::vector<GroupInfo>& where) {
    Plan out;
    int qmin = 1 << 30, qmax = -(1 << 30), rmin = 1 << 30, rmax = -(1 << 30);
    for (size_t i = 0; i < parts.size(); i++) {                 // every site a group may use is inside its own grid
        const Grid& g = parts[i]->grid;
        const QR d = where[i].shift;
        qmin = std::min(qmin, g.q0 + d.q), qmax = std::max(qmax, g.q0 + g.W - 1 + d.q);
        rmin = std::min(rmin, g.r0 + d.r), rmax = std::max(rmax, g.r0 + g.H - 1 + d.r);
    }
    out.grid.init(qmin, qmax, rmin, rmax, 1);
    const Grid& G = out.grid;
    out.target.assign(G.size(), 0);
    out.have_actions = true, out.complete = true;
    bool steps = true;
    for (const Plan* p : parts) steps = steps && p->move_first.size() == p->moves.size() + 1;
    for (size_t i = 0; i < parts.size(); i++) {
        const Plan& p = *parts[i];
        const Grid& g = p.grid;
        const QR d = where[i].shift;
        const int first = where[i].first;
        auto site = [&](int s) { return s < 0 ? -1 : G.idx(g.q(s) + d.q, g.r(s) + d.r); };
        for (size_t m = 0; m < p.start_site.size(); m++) out.start_site.push_back(site(p.start_site[m])), out.start_parent.push_back(site(p.start_parent[m]));
        for (int s = 0; s < g.size(); s++)
            if (p.target[s]) out.target[site(s)] = 1;
        for (Move m : p.moves) {
            m.mod += first, m.src = site(m.src), m.dst = site(m.dst), m.parent = site(m.parent);
            out.moves.push_back(m);
        }
        for (Action a : p.actions) {
            a.mod += first, a.from = site(a.from), a.to = site(a.to), a.piv = site(a.piv);
            out.actions.push_back(a);
        }
        out.have_actions = out.have_actions && p.have_actions;
        out.complete = out.complete && p.complete;
        if (steps) {
            const uint32_t base = (uint32_t)out.step_code.size();
            for (size_t k = 0; k < p.moves.size(); k++) out.move_first.push_back(base + p.move_first[k]);
            out.step_code.insert(out.step_code.end(), p.step_code.begin(), p.step_code.end());
            out.step_wait.insert(out.step_wait.end(), p.step_wait.begin(), p.step_wait.end());
        }
    }
    if (steps) out.move_first.push_back((uint32_t)out.step_code.size());
    if (!out.have_actions) out.actions.clear();
    return out;
}

namespace {
// the same numbers on every machine (the distributions of the standard library differ between compilers)
struct Dice {
    uint64_t s;
    explicit Dice(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 0x1234567ull) {}
    uint64_t next() {
        s += 0x9E3779B97F4A7C15ull;
        uint64_t z = s;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull, z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    int below(int n) { return (int)(next() % (uint64_t)n); }
    double unit() { return (double)(next() >> 11) / 9007199254740992.0; }
};
long long key(int q, int r) { return ((long long)(q + (1 << 20)) << 22) | (long long)(r + (1 << 20)); }

// a chain of n sites from (0, 0): every new site touches only the one before it; bend: how often it turns by 60 degrees
std::vector<QR> random_chain(int n, Dice& dice, double bend) {
    for (;;) {
        std::vector<QR> s{QR{0, 0}};
        int d = dice.below(6), stuck = 0;
        while ((int)s.size() < n && stuck < 40) {
            if (dice.unit() < bend) d = (d + (dice.below(2) ? 1 : 5)) % 6;
            QR c{s.back().q + DQ[d], s.back().r + DR[d]};
            int touch = 0;
            bool taken = false;
            for (const QR& x : s) {
                if (x.q == c.q && x.r == c.r) taken = true;
                if (hexdist(x.q, x.r, c.q, c.r) == 1) touch++;
            }
            if (taken || touch > 1) {
                d = (d + (dice.below(2) ? 1 : 5)) % 6, stuck++;
                continue;
            }
            s.push_back(c);
        }
        if ((int)s.size() == n) return s;
    }
}

// a lump of n sites: a stem of two modules from (0, 0), and at its end a lump that grows where it already has most
// neighbours, but never back towards where the stem began (so that there is room to walk around where it hangs on)
std::vector<QR> random_lump(int n, Dice& dice) {
    std::vector<QR> s{QR{0, 0}, QR{1, 0}, QR{2, 0}};
    s.resize(std::min(n, 3));
    while ((int)s.size() < n) {
        std::vector<QR> cand;
        std::vector<int> weight;
        long total = 0;
        for (const QR& a : s)
            for (int k = 0; k < 6; k++) {
                QR c{a.q + DQ[k], a.r + DR[k]};
                bool in = false, seen = false;
                for (const QR& x : s) in = in || (x.q == c.q && x.r == c.r);
                for (const QR& x : cand) seen = seen || (x.q == c.q && x.r == c.r);
                if (in || seen || 2 * c.q + c.r < 4) continue;
                int nb = 0;
                for (const QR& x : s) nb += hexdist(x.q, x.r, c.q, c.r) == 1;
                cand.push_back(c), weight.push_back(nb * nb), total += nb * nb;
            }
        long pick = (long)(dice.next() % (uint64_t)total);
        size_t i = 0;
        while (pick >= weight[i]) pick -= weight[i++];
        s.push_back(cand[i]);
    }
    return s;
}
}  // namespace

RandomScene make_random_groups(const RandomSpec& spec) {
    if (spec.groups < 2 || spec.groups > 100000) throw std::runtime_error("--random-groups: between 2 and 100000 groups");
    if (spec.size < 4 || spec.size > 200) throw std::runtime_error("--group-size: between 4 and 200 modules");
    Dice dice(spec.seed);
    RandomScene sc;
    // the groups first, so that the number of modules is known
    std::vector<std::vector<QR>> shapes;
    int n = 0;
    for (int g = 0; g < spec.groups; g++) {
        const double spread = dice.unit() + dice.unit() + dice.unit() - 1.5;        // about -1 .. 1, mostly near 0
        const int size = std::max(4, (int)std::lround(spec.size * (1.0 + 0.3 * spread)));
        const double what = dice.unit();
        if (g == 0) shapes.push_back({}), sc.kind.push_back('s');
        else if (what < 0.6 * spec.chains) shapes.push_back(random_chain(size, dice, 0.0)), sc.kind.push_back('c'), sc.straight++;
        else if (what < spec.chains) shapes.push_back(random_chain(size, dice, 0.25)), sc.kind.push_back('b'), sc.bent++;
        else shapes.push_back(random_lump(size, dice)), sc.kind.push_back('l'), sc.lumps++;
        if (g == 0) shapes[0].resize(2 * ((std::max(8, size) + 1) / 2) + 7);     // a slab of two rows and a chain of seven
        n += (int)shapes.back().size();
    }
    // the U: n sites in columns and rows, its lower left corner at column 0, row 0
    const int W = std::max(6, (int)std::lround(std::sqrt((double)n) * 1.15)), T = std::max(2, (int)std::lround(W / 4.0));
    int rows = 0;
    for (int r = 0; (int)sc.pb.target.size() < n; r++, rows = r) {
        auto put = [&](int c) {
            if ((int)sc.pb.target.size() < n) sc.pb.target.push_back(QR{c - (r >= 0 ? r / 2 : -((-r + 1) / 2)), r});
        };
        if (r < T) for (int c = 0; c < W; c++) put(c);
        else for (int k = 0; k < T; k++) put(k), put(W - 1 - k);
    }
    sc.width = W, sc.thick = T, sc.rows = rows;
    auto in_zone = [&](int q, int r) {       // the place of the U and three sites around it: only the first chain goes there
        const int c = q + (r >= 0 ? r / 2 : -((-r + 1) / 2));
        return c >= -3 && c < W + 3 && r >= -3 && r < rows + 3;
    };
    const double cx = (W - 1) / 2.0, cy = (rows - 1) * 0.8660254037844386 / 2.0, around = 0.75 * std::max(W, rows);
    std::unordered_map<long long, int> occ;                  // site -> group
    std::vector<QR> all;                                     // every module, for picking where the next group hangs on
    // the first group: a slab in the middle of the two bottom rows of the U (the U begins to grow there), and from
    // under it a chain straight down and out of the place of the U
    {
        const int half = ((int)shapes[0].size() - 7) / 2;
        size_t i = 0;
        for (int r = 0; r < 2; r++)
            for (int c = W / 2 - half / 2; c < W / 2 - half / 2 + half; c++) shapes[0][i++] = QR{c - r / 2, r};
        int q = W / 2 + 1, r = -1;
        for (int k = 0; i < shapes[0].size(); k++) {
            shapes[0][i++] = QR{q, r};
            if (k % 2 == 1) q += 1, r -= 1;
            else r -= 1;
        }
        sc.first.push_back(0);
        for (const QR& s : shapes[0]) occ[key(s.q, s.r)] = 0, all.push_back(s), sc.pb.start.push_back(s);
    }
    for (int g = 1; g < spec.groups; g++) {
        const std::vector<QR>& shape = shapes[g];
        const int m = (int)shape.size();
        std::vector<QR> placed(m);
        std::vector<int> dist(m);
        bool done = false;
        for (long attempt = 0; attempt < 400000 && !done; attempt++) {
            const QR a = all[dice.below((int)all.size())];
            const int k = dice.below(6);
            const QR p{a.q + DQ[k], a.r + DR[k]};
            if (occ.count(key(p.q, p.r)) || in_zone(p.q, p.r)) continue;
            // around the U rather than far out; the longer it takes, the further out it may be
            const double far = std::hypot(p.q + 0.5 * p.r - cx, p.r * 0.8660254037844386 - cy) - around - attempt / 4000.0;
            if (far > 0 && dice.unit() > std::exp(-far / 10.0)) continue;
            int touch = 0;
            for (int j = 0; j < 6; j++) touch += (int)occ.count(key(p.q + DQ[j], p.r + DR[j]));
            if (touch != 1) continue;
            // mostly straight away from the module it hangs on
            int head = 0;
            for (int j = 0; j < 6; j++)
                if (m > 1 && shape[1].q - shape[0].q == DQ[j] && shape[1].r - shape[0].r == DR[j]) head = j;
            const int turn = dice.unit() < 0.7 ? (k - head + 6) % 6 : dice.below(6);
            bool ok = true;
            for (int i = 0; i < m && ok; i++) {
                int q = shape[i].q, r = shape[i].r;
                for (int t = 0; t < turn; t++) {
                    const int nq = -r, nr = q + r;
                    q = nq, r = nr;
                }
                placed[i] = QR{q + p.q, r + p.r};
                ok = !occ.count(key(placed[i].q, placed[i].r)) && !in_zone(placed[i].q, placed[i].r);
            }
            if (!ok) continue;
            // room to walk past: away from where it hangs on, a group keeps three sites from everything else
            std::fill(dist.begin(), dist.end(), -1);
            dist[0] = 0;
            std::vector<int> todo{0};
            for (size_t h = 0; h < todo.size(); h++)
                for (int i = 0; i < m; i++)
                    if (dist[i] < 0 && hexdist(placed[i].q, placed[i].r, placed[todo[h]].q, placed[todo[h]].r) == 1) dist[i] = dist[todo[h]] + 1, todo.push_back(i);
            for (int i = 1; i < m && ok; i++) {
                const int clear = std::min(3, dist[i] + 1) - 1;                   // sites around it that have to be empty
                for (int dq = -clear; dq <= clear && ok; dq++)
                    for (int dr = -clear; dr <= clear && ok; dr++)
                        if (hexdist(dq, dr, 0, 0) <= clear && occ.count(key(placed[i].q + dq, placed[i].r + dr))) ok = false;
            }
            if (!ok) continue;
            done = true;
        }
        if (!done) throw std::runtime_error("--random-groups: found no room for group " + std::to_string(g + 1) + " (try another --seed)");
        sc.first.push_back((int)sc.pb.start.size());
        for (const QR& s : placed) occ[key(s.q, s.r)] = g, all.push_back(s), sc.pb.start.push_back(s);
    }
    sc.first.push_back((int)sc.pb.start.size());
    return sc;
}

void transit_figures(const Plan& plan, double makespan, int& most, double& mean) {
    std::vector<std::pair<double, int>> ev;
    double sum = 0;
    for (const Move& m : plan.moves) ev.push_back({m.depart, 1}), ev.push_back({m.arrive, -1}), sum += m.arrive - m.depart;
    std::sort(ev.begin(), ev.end());                            // at equal times the arrivals come first
    int now = 0;
    most = 0;
    for (const auto& e : ev) now += e.second, most = std::max(most, now);
    mean = makespan > 0 ? sum / makespan : 0.0;
}

}  // namespace lat
