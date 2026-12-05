#include "planner.hpp"

#include <algorithm>
#include <cstdlib>

#include <queue>

#include <cmath>
#include <deque>
#include <sstream>
#include <stdexcept>

namespace lat {

static const int32_t DUMMY = 0x3fffffff;   // "some module" while testing what a placement would do

SurfacePlanner::SurfacePlanner(const Problem& pb, const Params& pr, const RunOptions& ro) : P(pr), keep(ro.keep_actions), frame_t0(ro.frame_t0), frame_dt(ro.frame_dt), frame_n(ro.frame_count), compact(ro.compact_steps), fm(ro.forces), need(ro.min_support) {
    const int n = (int)pb.start.size();
    if (n == 0) throw std::runtime_error("no modules");
    if (pb.target.size() != pb.start.size() && !ro.partial)
        throw std::runtime_error("start has " + std::to_string(n) + " modules but the target has " +
                                 std::to_string(pb.target.size()) + " sites");
    int qmin = pb.start[0].q, qmax = qmin, rmin = pb.start[0].r, rmax = rmin;
    for (const auto* v : {&pb.start, &pb.target})
        for (const QR& s : *v) {
            qmin = std::min(qmin, s.q), qmax = std::max(qmax, s.q);
            rmin = std::min(rmin, s.r), rmax = std::max(rmax, s.r);
        }
    G.init(qmin, qmax, rmin, rmax, 4);
    if (ro.grid) G = *ro.grid;
    const int NS = G.size();
    occ.assign(NS, -1);
    tgt.assign(NS, 0);
    depth.assign(NS, -1);
    tb.assign(NS, 0.0);
    tp.assign(NS, 0.0);
    stamp.assign(NS, 0);
    bpar.assign(NS, -1);
    bdist.assign(NS, 0);
    fstamp.assign(NS, 0);
    fpar.assign(NS, -1);
    fdist.assign(NS, 0);
    tried.assign(n, 0);
    msite.resize(n);
    mpar.assign(n, -1);
    mnch.assign(n, 0);
    for (int i = 0; i < n; i++) {
        int s = G.idx(pb.start[i].q, pb.start[i].r);
        if (occ[s] != -1) throw std::runtime_error("two modules start on the same site");
        occ[s] = i;
        msite[i] = s;
    }
    for (const QR& t : pb.target) {
        int s = G.idx(t.q, t.r);
        if (tgt[s]) throw std::runtime_error("a target site is listed twice");
        tgt[s] = 1;
    }
    park.assign(NS, 0);
    if (ro.parks)
        for (const QR& t : *ro.parks) {
            const int s = G.idx(t.q, t.r);
            if (!tgt[s]) tgt[s] = 1, park[s] = 1;
        }
    frozen = ro.frozen;
    banned = ro.banned, ban_list = ro.ban_list;
    balance = ro.balance;
    if (balance > 0) {
        acx.assign(NS, 0.0f), acy.assign(NS, 0.0f), fcost.assign(NS, 0.0);
        if (ro.push_x && ro.push_y)
            for (int i = 0; i < n; i++) acx[msite[i]] = (*ro.push_x)[i], acy[msite[i]] = (*ro.push_y)[i];
    }
    if (ro.blocked)
        for (int s : *ro.blocked)
            if (occ[s] == -1) occ[s] = -2;

    // root: a module that stays, in the lowest row of those, nearest to the middle of that row
    std::vector<int> keepers;
    for (int i = 0; i < n; i++)
        if (tgt[msite[i]] && !park[msite[i]]) keepers.push_back(i);
    if (keepers.empty()) throw std::runtime_error("start and target do not overlap: place the target on the start shape");
    int rlow = G.r(msite[keepers[0]]);
    for (int i : keepers) rlow = std::min(rlow, G.r(msite[i]));
    double mid = 0;
    int cnt = 0;
    for (int i : keepers)
        if (G.r(msite[i]) == rlow) mid += G.q(msite[i]), cnt++;
    mid /= cnt;
    for (int i : keepers)
        if (G.r(msite[i]) == rlow && (root < 0 || std::fabs(G.q(msite[i]) - mid) < std::fabs(G.q(msite[root]) - mid))) root = i;
    if (ro.root >= 0) {
        if (!tgt[msite[ro.root]]) throw std::runtime_error("the module that holds the bond tree is not on a target site");
        root = ro.root;
    }

    // bonds. Modules that stay hold on to modules that stay; modules that leave hold on to a module
    // that stays or to one nearer to the root, so the outermost ones are free to go first.
    std::vector<int32_t> d0(n, -1);
    std::vector<int32_t> order;
    {
        std::deque<int> dq;
        d0[root] = 0;
        dq.push_back(root);
        while (!dq.empty()) {
            int m = dq.front();
            dq.pop_front();
            order.push_back(m);
            for (int k = 0; k < 6; k++) {
                int o = occ[msite[m] + G.off[k]];
                if (o >= 0 && d0[o] < 0) d0[o] = d0[m] + 1, dq.push_back(o);
            }
        }
        if ((int)order.size() != n && !ro.partial) throw std::runtime_error("the start shape is not connected");
        if ((int)order.size() != n) {           // what is not connected to the root only stands there
            for (int i = 0; i < n; i++)
                if (d0[i] < 0) occ[msite[i]] = -2;
            std::vector<int> still;
            for (int i : keepers)
                if (d0[i] >= 0) still.push_back(i);
            keepers.swap(still);
        }
    }
    auto holds_now = [&](int m) {               // the site the magnet of m holds now, if that is a module of the plan next to it
        if (!ro.bonds) return -1;
        const int s = (*ro.bonds)[m];
        return s >= 0 && occ[s] >= 0 && G.dist(msite[m], s) == 1 ? s : -1;
    };
    std::vector<char> held(n, 0);   // connected to the root through modules that stay
    std::vector<int32_t> korder, kpos(n, -1);
    {
        std::deque<int> dq;
        held[root] = 1;
        dq.push_back(root);
        while (!dq.empty()) {
            int m = dq.front();
            dq.pop_front();
            kpos[m] = (int)korder.size(), korder.push_back(m);
            for (int k = 0; k < 6; k++) {
                int s = msite[m] + G.off[k], o = occ[s];
                if (o >= 0 && tgt[s] && !held[o]) held[o] = 1, mpar[o] = msite[m], dq.push_back(o);
            }
        }
    }
    // how well the module at site s is locked when it holds the module at site h: it can swing around that one to two
    // sides, and on each side a module 60 or 120 degrees from h stops it. The number of sides that are closed:
    auto lock = [&](int s, int h) {
        const int k = G.dir(s, h);
        if (k < 0) return -1;
        auto there = [&](int d) { return occ[s + G.off[d % 6]] >= 0; };
        return (there(k + 1) || there(k + 2) ? 1 : 0) + (there(k + 5) || there(k + 4) ? 1 : 0);
    };
    if (ro.lock_bonds && !ro.bonds) // a module that stays holds the one that locks it best, among those found before it from
        for (int m : korder) {      // the root (so the bonds lead to the root); if several do, the one it holds now
            if (m == root) continue;
            const int now = holds_now(m);
            int best = mpar[m], bs = lock(msite[m], best);
            for (int k = 0; k < 6; k++) {
                const int s = msite[m] + G.off[k], o = occ[s];
                if (o < 0 || !held[o] || kpos[o] > kpos[m] || s == best) continue;
                const int sc = lock(msite[m], s);
                if (sc > bs || (sc == bs && s == now)) best = s, bs = sc;
            }
            mpar[m] = best;
        }
    else if (ro.bonds)              // a module that stays keeps the bond it has, if that leaves the tree a tree
        for (int m : order) {
            const int s = holds_now(m);
            if (!held[m] || m == root || s < 0 || s == mpar[m] || !held[occ[s]]) continue;
            bool below = false;     // is the module it holds held by m itself, directly or through others?
            for (int x = occ[s], steps = 0; x != root && steps <= n; x = occ[mpar[x]], steps++)
                if (x == m) {
                    below = true;
                    break;
                }
            if (!below) mpar[m] = s;
        }
    int loose_keepers = 0;
    std::vector<char> placed(n, 0);
    if (ro.peel == 2) {         // distance to the modules that stay (through the ones that leave) in place of the distance to the root
        std::deque<int> dq;
        std::vector<int32_t> dk(n, -1);
        for (int m : order)
            if (held[m]) dk[m] = 0, dq.push_back(m);
        while (!dq.empty()) {
            const int m = dq.front();
            dq.pop_front();
            for (int k = 0; k < 6; k++) {
                const int o = occ[msite[m] + G.off[k]];
                if (o >= 0 && d0[o] >= 0 && dk[o] < 0) dk[o] = dk[m] + 1, dq.push_back(o);
            }
        }
        for (int m : order)
            if (!held[m] && dk[m] > 0) d0[m] = dk[m];
        for (int m : order)
            if (held[m]) d0[m] = 0;
    }
    if (ro.peel == 1) {
        // how deep each of them lies: 1 next to an empty site, one more with every step inwards
        std::vector<int32_t> deep(n, -1);
        std::deque<int> dq;
        for (int m : order) {
            if (held[m]) continue;
            for (int k = 0; k < 6; k++)
                if (occ[msite[m] + G.off[k]] == -1) {
                    deep[m] = 1, dq.push_back(m);
                    break;
                }
        }
        while (!dq.empty()) {
            const int m = dq.front();
            dq.pop_front();
            for (int k = 0; k < 6; k++) {
                const int o = occ[msite[m] + G.off[k]];
                if (o >= 0 && !held[o] && d0[o] >= 0 && deep[o] < 0) deep[o] = deep[m] + 1, dq.push_back(o);
            }
        }
        // they are hung on the held part one by one, the deepest that touches it first; each on the best of the
        // modules that hang there already. So the bonds lead inwards, and nobody holds the ones at the surface.
        struct Hang {
            int32_t deep, near, m;
            bool operator<(const Hang& o) const { return deep != o.deep ? deep < o.deep : near != o.near ? near > o.near : m > o.m; }
        };
        std::priority_queue<Hang> pq;
        std::vector<char> hung(n, 0), queued(n, 0);
        for (int m : order) hung[m] = held[m];
        auto reach = [&](int m) {
            for (int k = 0; k < 6; k++) {
                const int o = occ[msite[m] + G.off[k]];
                if (o >= 0 && d0[o] >= 0 && !hung[o] && !queued[o]) queued[o] = 1, pq.push(Hang{deep[o] < 0 ? 1 << 20 : deep[o], d0[o], o});
            }
        };
        for (int m : order)
            if (held[m]) reach(m);
        while (!pq.empty()) {
            const int m = pq.top().m;
            pq.pop();
            const int now = holds_now(m);
            int best = -1;
            long bkey = 0;
            for (int k = 0; k < 6; k++) {
                const int s = msite[m] + G.off[k], o = occ[s];
                if (o < 0 || !hung[o]) continue;
                // the best lock first (with lock_bonds), then the deepest (a module that stays counts as deepest), then the bond it has
                const long key = (ro.lock_bonds ? 4000000L * lock(msite[m], s) : 0) + 2L * (held[o] ? 1000000 : std::min(deep[o] < 0 ? 999999 : deep[o], 999999)) + (s == now ? 1 : 0);
                if (best < 0 || key > bkey) best = s, bkey = key;
            }
            mpar[m] = best, hung[m] = 1, placed[m] = 1;
            if (tgt[msite[m]]) loose_keepers++;
            reach(m);
        }
    }
    for (int m : order) {           // increasing distance from the root
        if (held[m] || placed[m]) continue;
        if (tgt[msite[m]]) loose_keepers++;
        const int now = holds_now(m);
        if (!ro.lock_bonds && now >= 0 && (held[occ[now]] || d0[occ[now]] < d0[m])) {
            mpar[m] = now;
            continue;
        }
        int best = -1, bk = 0, bd = 0, br = 0, bl = 0;
        for (int k = 0; k < 6; k++) {
            int s = msite[m] + G.off[k], o = occ[s];
            if (o < 0 || !(held[o] || d0[o] < d0[m])) continue;
            int kk = held[o] ? 0 : 1, dd = d0[o], rr = G.r(s);
            // (with lock_bonds: the best lock first, then the bond it has)
            const int ll = ro.lock_bonds ? 2 * lock(msite[m], s) + (s == now ? 1 : 0) : 0;
            if (best < 0 || ll > bl || (ll == bl && (kk < bk || (kk == bk && (dd < bd || (dd == bd && rr < br)))))) best = s, bk = kk, bd = dd, br = rr, bl = ll;
        }
        mpar[m] = best;
    }
    if (loose_keepers)
        warning = std::to_string(loose_keepers) + " modules that stay are connected to the rest only through modules that "
                  "have to leave; the planner may not be able to finish";
    for (int i = 0; i < n; i++)
        if (mpar[i] >= 0) mnch[occ[mpar[i]]]++;

    loose = ro.loose;
    skip_levels = ro.skip_levels;
    seams = ro.seams;
    for (int i = 0; i < 3; i++) rank[i] = ro.rank[i];
    if (loose) {
        std::deque<int> dq;
        near_out.assign(NS, 1 << 20);
        for (int m : order)
            if (!tgt[msite[m]] && !(frozen && (*frozen)[m])) left_out++, near_out[msite[m]] = 0, dq.push_back(msite[m]);
        while (!dq.empty()) {
            const int s = dq.front();
            dq.pop_front();
            for (int k = 0; k < 6; k++) {
                const int y = s + G.off[k];
                if (G.inner(y) && near_out[y] > near_out[s] + 1) near_out[y] = near_out[s] + 1, dq.push_back(y);
            }
        }
        // one layer: every free place of the region; which comes first is decided by the key above
        const int c = G.idx(ro.centre_q, ro.centre_r);
        level_sites.resize(2);
        for (const QR& t : pb.target) {
            const int s = G.idx(t.q, t.r);
            if (occ[s] != -1) continue;
            depth[s] = 1;
            level_sites[1].push_back(s);
            remaining++;
            int far = G.dist(s, c);
            if (!ro.centres.empty()) {
                far = 1 << 20;
                for (const QR& x : ro.centres) far = std::min(far, G.dist(s, G.idx(x.q, x.r)));
            }
            near_out[s] = -(int)std::lround(4 * (std::min(near_out[s], 1 << 16) + ro.loose_pull * far));     // (the key, in quarter steps)
        }
        for (int s = 0; s < NS; s++)
            if (park[s] && occ[s] == -1) park_sites.push_back(s), near_out[s] = 0;      // (before every other place)
        unfilled.assign(2, 0);
        unfilled[1] = (int)level_sites[1].size();
        n_levels = 1;
    } else
    // layers of the empty target sites, growing outwards from the occupied part of the target
    {
        std::deque<int> dq;
        std::vector<int32_t> dd(NS, -1);
        for (int i : keepers) dd[msite[i]] = 0, dq.push_back(msite[i]);
        while (!dq.empty()) {
            int s = dq.front();
            dq.pop_front();
            for (int k = 0; k < 6; k++) {
                int y = s + G.off[k];
                if (tgt[y] && dd[y] < 0) dd[y] = dd[s] + 1, dq.push_back(y);
            }
        }
        for (const QR& t : pb.target) {
            int s = G.idx(t.q, t.r);
            if (dd[s] < 0 && ro.partial) continue;
            if (dd[s] < 0) throw std::runtime_error("the target shape is not connected");
            if (occ[s] == -1) {
                depth[s] = dd[s];
                if ((int)level_sites.size() <= dd[s]) level_sites.resize(dd[s] + 1);
                level_sites[dd[s]].push_back(s);
                remaining++;
            }
        }
        for (int s = 0; s < NS; s++)
            if (park[s] && occ[s] == -1) park_sites.push_back(s);
        unfilled.resize(level_sites.size());
        for (size_t d = 0; d < level_sites.size(); d++) unfilled[d] = (int)level_sites[d].size();
        n_levels = (int)level_sites.size() > 0 ? (int)level_sites.size() - 1 : 0;
    }
    n_surplus = loose ? left_out : remaining;
    double sx = 0, sy = 0;
    int outside = 0;
    for (int i = 0; i < n; i++)
        if (!tgt[msite[i]]) sx += G.q(msite[i]) + 0.5 * G.r(msite[i]), sy += 0.8660254037844386 * G.r(msite[i]), outside++;
    if (outside) cx = sx / outside, cy = sy / outside;

    plan.grid = G;

    plan.start_site = msite;
    plan.start_parent = mpar;
    plan.target = tgt;
    plan.have_actions = keep;
    plan.frame_t0 = frame_t0;
    plan.frame_dt = frame_dt;
    plan.frame_count = (int)frame_n;
    level = 0;
}

int SurfacePlanner::occ_count(int s) const {
    int c = 0;
    for (int k = 0; k < 6; k++) c += occ[s + G.off[k]] != -1;
    return c;
}

bool SurfacePlanner::has_perm_nb(int s) const {
    for (int k = 0; k < 6; k++) {
        int y = s + G.off[k];
        if (occ[y] >= 0 && (tgt[y] || park[s])) return true;
    }
    return false;
}

// a module can roll into s (or out of s) only past a neighbour that is followed by two empty neighbours
bool SurfacePlanner::enterable(int s) const {
    bool f[6], o[6];
    for (int k = 0; k < 6; k++) {
        int v = occ[s + G.off[k]];
        f[k] = v == -1;
        o[k] = v >= 0;
    }
    for (int k = 0; k < 6; k++)
        if (o[k] && ((f[(k + 1) % 6] && f[(k + 2) % 6]) || (f[(k + 5) % 6] && f[(k + 4) % 6]))) return true;
    return false;
}

// filling s must not turn an empty target site next to it into a hole nobody can roll into
bool SurfacePlanner::wedge_safe(int s) {
    int nb[6], nn = 0;
    for (int k = 0; k < 6; k++) {
        int y = s + G.off[k];
        if (occ[y] == -1 && tgt[y] && enterable(y)) nb[nn++] = y;
    }
    // (seams) nor into a hole nobody will ever be able to roll into: a place that lies against something that stands
    // there for good can only be entered while the row behind it is still open
    int later[6], nl = 0;
    if (seams)
        for (int k = 0; k < 6; k++) {
            int y = s + G.off[k];
            if (occ[y] == -1 && tgt[y] && !park[y] && may_enter(y)) later[nl++] = y;
        }
    int32_t keep_occ = occ[s];
    occ[s] = DUMMY;
    bool ok = true;
    for (int i = 0; i < nn && ok; i++) ok = enterable(nb[i]);
    for (int i = 0; i < nl && ok; i++)
        if (!may_enter(later[i])) ok = false, doom = later[i];
    occ[s] = keep_occ;
    return ok;
}

// Could a module ever roll into the empty place y? It needs a neighbour to roll round (a module, or a place of the
// shape that is filled later), followed by two sites that are empty now (what stands there for good never goes away,
// and a place of the shape that is filled stays filled).
bool SurfacePlanner::may_enter(int y) const {
    bool f[6], o[6];
    for (int k = 0; k < 6; k++) {
        const int x = y + G.off[k], v = occ[x];
        f[k] = v == -1;
        o[k] = v >= 0 || (v == -1 && tgt[x]);
    }
    for (int k = 0; k < 6; k++)
        if (o[k] && ((f[(k + 1) % 6] && f[(k + 2) % 6]) || (f[(k + 5) % 6] && f[(k + 4) % 6]))) return true;
    return false;
}

// What lies against a module that starts to roll from `from` round its pivot p towards `to`: bit 0 the site behind it
// next to the pivot, bit 1 the one after that, bit 2 the one straight opposite the pivot (Params::start_mask).
int SurfacePlanner::start_code(int from, int p, int to, int ign) const {
    const int dp = G.dir(from, p), dt = G.dir(from, to), turn = (dt - dp + 6) % 6 == 1 ? 1 : -1;
    int code = 0;
    for (int k = 1; k <= 3; k++) {
        const int x = from + G.off[((dp - turn * k) % 6 + 6) % 6];
        if (x != ign && (occ[x] >= 0 || occ[x] == -2)) code |= 1 << (k - 1);       // (-2: something stands there off the lattice, and its shell pulls as well)
    }
    return code;
}

// Is there a roll the module on site a could start with, as the structure stands (only the geometry and the starts
// that are possible: no forces, no bans)?
bool SurfacePlanner::can_start(int a) const {
    for (int j = 0; j < 6; j++) {
        const int b = a + G.off[j];
        if (occ[b] != -1) continue;
        const int c1 = a + G.off[(j + 5) % 6], c2 = a + G.off[(j + 1) % 6];
        const bool o1 = occ[c1] >= 0, o2 = occ[c2] >= 0, f1 = occ[c1] == -1, f2 = occ[c2] == -1;
        const int p = (o1 && f2) ? c1 : (o2 && f1) ? c2 : -1;
        if (p < 0) continue;
        if (P.open_rolls && occ[2 * a - p] != -1) continue;
        if ((P.start_mask >> start_code(a, p, b, -1)) & 1) return true;
    }
    return false;
}

// Filling s must not take the last possible start away from a module next to it that still has to go.
bool SurfacePlanner::traps(int s) {
    if (!trap_rule) return false;
    for (int k = 0; k < 6; k++) {
        const int y = s + G.off[k];
        if (occ[y] < 0 || occ[y] == DUMMY || tgt[y] || !can_start(y)) continue;
        const int32_t keep_occ = occ[s];
        occ[s] = DUMMY;
        const bool still = can_start(y);
        occ[s] = keep_occ;
        if (!still) return true;
    }
    return false;
}

bool SurfacePlanner::eligible(int s) {
    doom = -1;
    if (!(has_perm_nb(s) && enterable(s) && wedge_safe(s))) return false;
    if (traps(s)) {
        trapped++;
        return false;
    }
    return true;
}

double SurfacePlanner::d2(int s) const {
    double x = G.q(s) + 0.5 * G.r(s) - cx, y = 0.8660254037844386 * G.r(s) - cy;
    return x * x + y * y;
}

// has this roll failed before, with the same sites around its start occupied?
bool SurfacePlanner::is_banned(int from, int j, int ign) const {
    if (!(((*banned)[from] >> j) & 1)) return false;
    uint32_t mask = 0;
    for (int d = 0; d < 6; d++) {
        const int s = from + G.off[d];
        if (s != ign && occ[s] >= 0) mask |= 1u << d;
    }
    const uint32_t code = ((uint32_t)from << 9) | ((uint32_t)j << 6) | mask;
    for (uint32_t c : *ban_list)
        if (c == code) return true;
    return false;
}

int SurfacePlanner::pivot_of(int a, int j, int ign, bool backwards) const {
    int b = a + G.off[j];
    if (occ[b] != -1 && b != ign) return -1;
    if (banned && (backwards ? is_banned(b, (j + 3) % 6, ign) : is_banned(a, j, ign))) return -1;
    int c1 = a + G.off[(j + 5) % 6], c2 = a + G.off[(j + 1) % 6];
    int v1 = c1 == ign ? -1 : occ[c1], v2 = c2 == ign ? -1 : occ[c2];
    int p = (v1 >= 0 && v2 == -1) ? c1 : (v2 >= 0 && v1 == -1) ? c2 : -1;
    if (p >= 0 && P.open_rolls) {   // not out of a pocket: nothing straight opposite the pivot where the roll starts
        const int from = backwards ? b : a, opp = 2 * from - p;
        if (occ[opp] != -1 && opp != ign) return -1;
    }
    if (p >= 0 && P.start_mask != 0xff && !((P.start_mask >> start_code(backwards ? b : a, p, backwards ? a : b, ign)) & 1)) return -1;
    if (p >= 0 && P.leave_most >= 0) {
        // Magnets in the shells: every module the rolling one lies against and rolls away from pulls it back. Those
        // are the two sites behind it (next to its pivot on the far side from where it goes, and the one after that);
        // the site straight opposite the pivot is left sideways, which costs nothing at the start.
        const int from = backwards ? b : a, to = backwards ? a : b;
        const int dp = G.dir(from, p), dt = G.dir(from, to), turn = (dt - dp + 6) % 6 == 1 ? 1 : -1;
        int left = 0;
        for (int k = 1; k <= 2; k++) {
            const int x = from + G.off[((dp - turn * k) % 6 + 6) % 6];
            left += x != ign && occ[x] >= 0;
        }
        if (left > P.leave_most) return -1;
    }
    if (p < 0 || !fm) return p;
    // forces: the standing modules around the pivot must be able to hold it against the drag of the rolling module
    Support sp = fm->roll(G, backwards ? b : a, backwards ? a : b, p, [&](int s) {
        int m = occ[s];
        if (m < 0 || s == ign) return -2;
        return mpar[m] >= 0 ? G.dir(s, mpar[m]) : -1;
    }, need);
    return sp.factor >= need ? p : -1;
}

// Which free place is filled next. By hand: (gathering) the one nearest to the modules outside and to the middle; (a
// shape) within a layer the one with most neighbours, then the furthest out. The three weights of RunOptions::rank
// put a learnt order in front of that: a place scores by its number of neighbours and how far out it lies.
void SurfacePlanner::push_cand(int s) {
    const int c = occ_count(s);
    const int key = loose ? near_out[s] + (int)std::lround(4 * rank[0] * c) : (int)std::lround(100 * (rank[1] * c + rank[2] * std::sqrt(d2(s))));
    heap.push(Cand{c, d2(s), s, key});
}

int SurfacePlanner::pick_target() {
    for (;;) {
        if (heap.empty()) {
            if (level < (int)unfilled.size() && unfilled[level] == 0) {
                while (level < (int)unfilled.size() && unfilled[level] == 0) level++;
                if (level >= (int)unfilled.size()) return -1;
                deferred.clear();
                trap_rule = P.keep_free, trapped = 0;
                for (int s : level_sites[level]) push_cand(s);
                for (int s : park_sites)        // (a waiting place belongs to whatever layer is being filled: it keeps no layer waiting)
                    if (occ[s] == -1) depth[s] = level, push_cand(s);
                continue;
            }
            if (!deferred.empty() && progress) {
                progress = false;
                for (int s : deferred)
                    if (occ[s] == -1) push_cand(s);
                deferred.clear();
                continue;
            }
            if (trap_rule && trapped > 0 && !deferred.empty()) {
                // Nothing more of this layer can be filled without shutting somebody in: then it has to be (the modules
                // shut in wait until those around them have gone). Before the layer is given up: a lump would keep a hole there.
                trap_rule = false, trapped = 0;
                for (int s : deferred)
                    if (occ[s] == -1) push_cand(s);
                deferred.clear();
                continue;
            }
            // a lump need not be neat: what cannot be filled in this ring stays empty. The same when a run that is
            // allowed to go wrong is planned again: a place of this layer that nobody can get to (a hole in the lump, a
            // face behind modules that have given up) must not keep every other place waiting
            if ((loose || skip_levels) && level + 1 < (int)unfilled.size()) {
                level++;
                trap_rule = P.keep_free, trapped = 0;
                deferred.clear();
                for (int s : level_sites[level]) push_cand(s);
                for (int s : park_sites)
                    if (occ[s] == -1) depth[s] = level, push_cand(s);
                continue;
            }
            return -1;
        }
        Cand c = heap.top();
        heap.pop();
        if (occ[c.site] != -1 || depth[c.site] != level) continue;
        int now = occ_count(c.site);
        if (now != c.count) {
            heap.push(Cand{now, c.d2, c.site, c.key});
            continue;
        }
        if (!eligible(c.site)) {
            deferred.push_back(c.site);
            if (doom >= 0 && occ[doom] == -1 && depth[doom] > 0 && depth[doom] != level && depth[doom] < (int)unfilled.size()) {
                // the place that would be shut in comes first, whatever layer it belongs to
                unfilled[depth[doom]]--, unfilled[level]++;
                depth[doom] = level;
                push_cand(doom);
            }
            continue;
        }
        return c.site;
    }
}

// Route for the module on site a to the target of the current search.
// The search tree was built with the module still in place, and a module changes which rolls are
// possible right next to it: with it gone, a roll between two of its neighbours needs another pivot.
// So the first steps are searched again on the six sites around a, with a counted as empty, and the
// route then follows the search tree from the best of those sites that the search has reached.
bool SurfacePlanner::route_from(int a, std::vector<int32_t>& route, std::vector<int32_t>& piv) const {
    int rd[6], rp[6], q[6], qn = 0;
    for (int i = 0; i < 6; i++) {
        rd[i] = -1, rp[i] = -1;
        if (pivot_of(a, i, a) >= 0) rd[i] = 1, q[qn++] = i;
    }
    for (int h = 0; h < qn; h++) {
        int i = q[h], u = a + G.off[i];
        for (int step : {1, 5}) {
            int k = (i + step) % 6;
            if (rd[k] >= 0) continue;
            int j = G.dir(u, a + G.off[k]);
            if (j >= 0 && pivot_of(u, j, a) >= 0) rd[k] = rd[i] + 1, rp[k] = i, q[qn++] = k;
        }
    }
    int order[6], no = 0;
    for (int i = 0; i < 6; i++)
        if (rd[i] >= 0 && stamp[a + G.off[i]] == stamp_id) order[no++] = i;
    auto len = [&](int i) { return rd[i] + bdist[a + G.off[i]]; };
    for (int x = 1; x < no; x++)            // shortest first (at most six entries)
        for (int y = x; y > 0 && len(order[y]) < len(order[y - 1]); y--) std::swap(order[y], order[y - 1]);
    for (int t = 0; t < no; t++) {
        int i = order[t];
        route.clear();
        for (int k = i; k >= 0; k = rp[k]) route.push_back(a + G.off[k]);
        route.push_back(a);
        std::reverse(route.begin(), route.end());
        for (int s = bpar[a + G.off[i]]; s >= 0; s = bpar[s]) route.push_back(s);
        if (pivots_for(route, piv)) return true;
    }
    return false;
}

// The exact search for one module: from its site a (counted as empty) to the target g.
// Used when the quick way above fails, e.g. when every path of the search tree climbs over the
// module itself.
bool SurfacePlanner::route_forward(int a, int g, int max_len, std::vector<int32_t>& route, std::vector<int32_t>& piv) {
    ++fstamp_id;
    fqueue.clear();
    fqueue.push_back(a);
    fstamp[a] = fstamp_id;
    fpar[a] = -1;
    fdist[a] = 0;
    for (size_t head = 0; head < fqueue.size(); head++) {
        int u = fqueue[head];
        search_visits++;
        if (u == g) {
            route.clear();
            for (int s = g; s >= 0; s = fpar[s]) route.push_back(s);
            std::reverse(route.begin(), route.end());
            return pivots_for(route, piv);
        }
        if (fdist[u] >= max_len) continue;
        for (int j = 0; j < 6; j++) {
            int b = u + G.off[j];
            if (fstamp[b] == fstamp_id || pivot_of(u, j, a) < 0) continue;
            fstamp[b] = fstamp_id;
            fpar[b] = u;
            fdist[b] = fdist[u] + 1;
            fqueue.push_back(b);
        }
    }
    return false;
}

// A module that rolls from one site to the next pushes the module it rolls around away from itself: in the direction
// from the middle between the two sites to the pivot.
void SurfacePlanner::push_dir(int from, int to, int p, double& nx, double& ny) const {
    const double S = 0.8660254037844386;
    const double mq = 0.5 * (G.q(from) + G.q(to)), mr = 0.5 * (G.r(from) + G.r(to));
    nx = (G.q(p) + 0.5 * G.r(p)) - (mq + 0.5 * mr), ny = S * (G.r(p) - mr);
    const double l = std::hypot(nx, ny);
    nx /= l, ny /= l;
}

// One roll, and on top of it up to `balance` rolls if its pivot has been pushed the same way three times or more already
double SurfacePlanner::push_cost(int from, int to, int p) const {
    double nx, ny;
    push_dir(from, to, p, nx, ny);
    const double same = nx * acx[p] + ny * acy[p];
    return 1.0 + balance * std::min(std::max(same, 0.0), 3.0) / 3.0;
}

void SurfacePlanner::book(const std::vector<int32_t>& route, const std::vector<int32_t>& piv) {
    double nx, ny;
    for (size_t i = 0; i + 1 < route.size(); i++) {
        push_dir(route[i], route[i + 1], piv[i], nx, ny);
        acx[piv[i]] += (float)nx, acy[piv[i]] += (float)ny;
    }
    acx[route.front()] = acy[route.front()] = 0.0f;     // the module that left takes no account with it
    acx[route.back()] = acy[route.back()] = 0.0f;
}

// The route in hand is the shortest. Is there one, not more than about three times as long, that pushes less on what
// has been pushed the same way before? (Dijkstra over the surface, from the module to its target.)
void SurfacePlanner::rebalance(int g, std::vector<int32_t>& route, std::vector<int32_t>& piv) {
    const int a = route.front();
    double now = 0;
    for (size_t i = 0; i + 1 < route.size(); i++) now += push_cost(route[i], route[i + 1], piv[i]);
    const double plain = (double)route.size() - 1;
    if (now < plain + 0.5) return;                      // nothing on the way has been pushed that way
    const double limit = std::min(now - 1e-6, 3.0 * plain + 12);
    ++fstamp_id;
    typedef std::pair<double, int32_t> Item;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
    fstamp[a] = fstamp_id, fpar[a] = -1, fcost[a] = 0;
    open.push({0.0, a});
    bool found = false;
    while (!open.empty()) {
        const Item it = open.top();
        open.pop();
        const int u = it.second;
        if (it.first > fcost[u] + 1e-12) continue;
        search_visits++;
        if (u == g) {
            found = true;
            break;
        }
        for (int j = 0; j < 6; j++) {
            const int b = u + G.off[j];
            const int p = pivot_of(u, j, a);
            if (p < 0) continue;
            const double c = it.first + push_cost(u, b, p);
            if (c > limit || (fstamp[b] == fstamp_id && c >= fcost[b] - 1e-12)) continue;
            fstamp[b] = fstamp_id, fpar[b] = u, fcost[b] = c;
            open.push({c, b});
        }
    }
    if (!found) return;
    std::vector<int32_t> r2, p2;
    for (int s = g; s >= 0; s = fpar[s]) r2.push_back(s);
    std::reverse(r2.begin(), r2.end());
    if (r2.size() < 2 || r2.front() != a || !pivots_for(r2, p2)) return;
    rerouted++, reroute_extra += (long)r2.size() - (long)route.size();
    route.swap(r2), piv.swap(p2);
}

bool SurfacePlanner::pivots_for(const std::vector<int32_t>& route, std::vector<int32_t>& piv) const {
    piv.clear();
    for (size_t i = 1; i < route.size(); i++) {
        int j = G.dir(route[i - 1], route[i]);
        int p = j < 0 ? -1 : pivot_of(route[i - 1], j, route[0]);
        if (p < 0) return false;
        piv.push_back(p);
    }
    return route.size() >= 2;
}

int SurfacePlanner::find_source(int g, std::vector<int32_t>& route, std::vector<int32_t>& piv) {
    ++stamp_id;
    std::vector<int32_t> later;   // modules next to the search that found no short route
    bfs_queue.clear();
    bfs_queue.push_back(g);
    stamp[g] = stamp_id;
    bpar[g] = -1;
    bdist[g] = 0;
    for (size_t head = 0; head < bfs_queue.size(); head++) {
        int y = bfs_queue[head];
        search_visits++;
        for (int k = 0; k < 6; k++) {
            int a = y + G.off[k], m = occ[a];
            if (m < 0 || tgt[a] || mnch[m] != 0 || (frozen && (*frozen)[m])) continue;
            if (route_from(a, route, piv)) return m;
            if (tried[m] == stamp_id || !enterable(a)) continue;
            tried[m] = stamp_id;
            if (route_forward(a, g, 2 * bdist[y] + 12, route, piv)) return m;
            later.push_back(m);
        }
        for (int j = 0; j < 6; j++) {
            int b = y + G.off[j];
            if (stamp[b] == stamp_id) continue;
            if (pivot_of(y, j, -1, true) < 0) {
                // This search has every module in place. A module that stands next to b may be all that keeps a roll
                // from b to y from starting (with the start rule, what lies against the rolling module counts), and
                // it would not be there if it were the one that goes: then the search never comes next to it, though
                // its way is free. Those modules are tried here.
                if (P.start_mask == 0xff || occ[b] != -1) continue;
                for (int k = 0; k < 6; k++) {
                    const int a = b + G.off[k], m = occ[a];
                    if (m < 0 || tgt[a] || mnch[m] != 0 || (frozen && (*frozen)[m]) || tried[m] == stamp_id || !enterable(a)) continue;
                    if (pivot_of(y, j, a, true) < 0) continue;
                    tried[m] = stamp_id;
                    if (route_forward(a, g, 2 * bdist[y] + 14, route, piv)) return m;
                    later.push_back(m);
                }
                continue;
            }
            stamp[b] = stamp_id;
            bpar[b] = y;
            bdist[b] = bdist[y] + 1;
            bfs_queue.push_back(b);
        }
    }
    for (int m : later)
        if (route_forward(msite[m], g, 1 << 30, route, piv)) return m;
    return -1;
}

bool SurfacePlanner::schedule(int m, const std::vector<int32_t>& route, const std::vector<int32_t>& piv) {
    const int a0 = route[0], g = route.back();
    const double tsw = P.t_switch(), tro = P.t_roll;
    // the route must fit the structure as it is now (it always does for routes from find_source)
    if (msite[m] != a0 || mnch[m] != 0 || tgt[a0] || occ[g] != -1 || !tgt[g]) return false;
    for (size_t i = 1; i < route.size(); i++) {
        int j = G.dir(route[i - 1], route[i]);
        if (j < 0 || pivot_of(route[i - 1], j, a0) != piv[i - 1]) return false;
    }
    int attach = piv.back();
    if (!tgt[attach]) {            // the last pivot will leave later: hold on to a module that stays
        attach = -1;
        for (int k = 0; k < 6; k++) {
            int y = g + G.off[k];
            if (occ[y] >= 0 && tgt[y] && y != a0 && (attach < 0 || tb[y] < tb[attach])) attach = y;
        }
        if (attach < 0 && park[g]) {    // a waiting place among modules that have to go: it holds the one nearest to the part that stays
            int best = 1 << 30;
            for (int k = 0; k < 6; k++) {
                const int y = g + G.off[k];
                if (occ[y] < 0 || y == a0) continue;
                int steps = 0;
                for (int x = occ[y]; mpar[x] >= 0 && occ[mpar[x]] >= 0 && steps < (int)msite.size(); x = occ[mpar[x]]) steps++;
                if (steps < best) best = steps, attach = y;
            }
        }
        if (attach < 0) return false;
    }

    // earliest start: nobody still pivots on this module, no earlier module is passing next to it
    double t = tp[a0];
    for (int k = 0; k < 6; k++) t = std::max(t, tb[a0 + G.off[k]]);
    if (P.max_movers > 0 && (int)cap_heap.size() >= P.max_movers) t = std::max(t, cap_heap.top());

    int cur = mpar[m];
    double depart = -1.0, seen = 0.0;   // seen: the picture frames up to this time are written
    int nr = 0, ns = 0;
    const uint32_t first_step = (uint32_t)plan.step_code.size();
    double prev_end = -1.0;             // when the step before ended
    auto note = [&](int code, double start, double duration) {
        bool waited = prev_end >= 0 && start > prev_end;
        plan.step_code.push_back((uint8_t)(code | (waited ? 128 : 0)));
        if (waited) plan.step_wait.push_back(start - prev_end);
        prev_end = start + duration;
    };
    auto do_switch = [&](int at, int to) {
        double ts = std::max(t, std::max(tp[to], tb[to]));
        if (depart < 0) depart = seen = ts;
        if (cur >= 0) tp[cur] = std::max(tp[cur], ts + tsw);
        if (keep) plan.actions.push_back(Action{m, at, at, to, ts, ts + tsw, SWITCH});
        if (compact) note(6 + G.dir(at, to), ts, tsw);
        if (frame_dt > 0) {
            double t1 = ts + P.t_stroke, t2 = t1 + P.t_repoint;
            sample(m, at, cur, at, HOLD, seen, ts);
            sample(m, at, cur, at, RETRACT, ts, t1);
            sample(m, at, cur, to, REPOINT, t1, t2);
            sample(m, at, to, at, EXTEND, t2, ts + tsw);
            seen = ts + tsw;
        }
        t = ts + tsw;
        cur = to;
        ns++;
    };
    for (size_t i = 1; i < route.size(); i++) {
        int a = route[i - 1], b = route[i], p = piv[i - 1];
        if (p != cur) do_switch(a, p);
        double tr = std::max(t, std::max(tp[p], tb[p]));
        tr = std::max(tr, tb[b]);
        for (int k = 0; k < 6; k++) tr = std::max(tr, tb[b + G.off[k]]);
        if (depart < 0) depart = seen = tr;
        if (keep) plan.actions.push_back(Action{m, a, b, p, tr, tr + tro, ROLL});
        if (compact) note(G.dir(a, b), tr, tro);
        if (frame_dt > 0) {
            sample(m, a, p, a, HOLD, seen, tr);
            sample(m, a, p, b, ROLLING, tr, tr + tro);
            seen = tr + tro;
        }
        t = tr + tro;
        tb[a] = std::max(tb[a], t);
        nr++;
    }
    if (attach != cur) do_switch(g, attach);
    tp[attach] = std::max(tp[attach], t);
    tb[g] = std::max(tb[g], t);

    // the structure after this move
    occ[a0] = -1;
    occ[g] = m;
    msite[m] = g;
    if (mpar[m] >= 0) mnch[occ[mpar[m]]]--;
    mpar[m] = attach;
    mnch[occ[attach]]++;
    if (!park[g]) unfilled[depth[g]]--, remaining--;     // (a waiting place is no place of the target)
    if (loose) left_out--;
    progress = true;
    for (int s : {g, a0})
        for (int k = 0; k < 6; k++) {
            int y = s + G.off[k];
            if (occ[y] == -1 && depth[y] == level) push_cand(y);
        }
    if (P.max_movers > 0) {
        cap_heap.push(t);
        if ((int)cap_heap.size() > P.max_movers) cap_heap.pop();
    }
    plan.moves.push_back(Move{m, a0, g, attach, depart, t, nr, ns});
    if (compact) plan.move_first.push_back(first_step);
    n_rolls += nr;
    n_switches += ns;
    makespan = std::max(makespan, t);
    sum_transit += t - depart;
    return true;
}

void SurfacePlanner::sample(int m, int site, int hold, int to, uint8_t phase, double from, double until) {
    if (until <= from) return;
    long k = (long)std::ceil((from - frame_t0) / frame_dt - 1e-9);
    if (k < 0) k = 0;
    for (; k < frame_n && frame_t0 + k * frame_dt < until; k++) {
        double f = (frame_t0 + k * frame_dt - from) / (until - from);
        plan.samples.push_back(Sample{(int32_t)k, m, site, hold, to, phase, (float)std::min(1.0, std::max(0.0, f))});
    }
}

void SurfacePlanner::finish() {
    plan.complete = loose ? left_out == 0 : remaining == 0;
    if (compact) plan.move_first.push_back((uint32_t)plan.step_code.size());
    std::vector<std::pair<double, int>> ev;
    ev.reserve(plan.moves.size() * 2);
    for (const Move& mv : plan.moves) ev.emplace_back(mv.depart, 1), ev.emplace_back(mv.arrive, -1);
    std::sort(ev.begin(), ev.end());
    int cur = 0;
    max_in_transit = 0;
    for (auto& e : ev) cur += e.second, max_in_transit = std::max(max_in_transit, cur);
    mean_in_transit = makespan > 0 ? sum_transit / makespan : 0.0;
}

bool SurfacePlanner::run() {
    std::vector<int32_t> route, piv;
    trap_rule = P.keep_free;
    why = std::getenv("LAT_WHY") != nullptr;
    while (remaining > 0 && !(loose && left_out == 0)) {
        int g = pick_target();
        if (g < 0 && loose) {
            stuck_reason = std::to_string(left_out) + " modules are still outside the lump: none of them can reach a free place on it";
            break;
        }
        if (g < 0) {
            stuck_reason = "no target site of layer " + std::to_string(level) + " can be filled: " + std::to_string(remaining) +
                           " sites left (no free module can reach them, or filling them would close a gap" +
                           (fm ? ", or the rolls on the way have too little support: see --min-support" : "") + ")";
            break;
        }
        int m = find_source(g, route, piv);
        if (m >= 0 && balance > 0) rebalance(g, route, piv);
        if (m < 0 || !schedule(m, route, piv)) {
            if (why) why_log += "    place (" + std::to_string(G.q(g)) + "," + std::to_string(G.r(g)) + "): " + (m < 0 ? "no module found that can get there" : "module " + std::to_string(m) + " found, but its way could not be scheduled") + "\n";
            deferred.push_back(g);
            continue;
        }
        if (balance > 0) book(route, piv);
    }
    finish();
    return plan.complete;
}

std::vector<QR> SurfacePlanner::corners() {
    std::vector<QR> out;
    if (P.start_mask == 0xff) return out;
    std::vector<int32_t> free_tgt;
    for (size_t x = 0; x < occ.size(); x++)
        if (tgt[x] && !park[x] && occ[x] == -1) free_tgt.push_back((int32_t)x);
    std::vector<int32_t> best(occ.size(), -1);      // per site: steps of the shortest way a free module has to it
    std::vector<int32_t> seen(occ.size(), -1), dist(occ.size(), 0), q;
    for (size_t m = 0; m < msite.size(); m++) {
        const int a0 = msite[m];
        if (tgt[a0] || mnch[m] != 0 || !enterable(a0) || (frozen && (*frozen)[m])) continue;
        q.assign(1, a0);
        seen[a0] = (int32_t)m, dist[a0] = 0;
        for (size_t h = 0; h < q.size(); h++) {
            const int u = q[h];
            for (int j = 0; j < 6; j++) {
                const int b = u + G.off[j];
                if (occ[b] != -1 && b != a0) continue;
                if (pivot_of(u, j, a0) >= 0) {
                    if (seen[b] != (int32_t)m) seen[b] = (int32_t)m, dist[b] = dist[u] + 1, q.push_back(b);
                    continue;
                }
                if (u == a0 || tgt[u] || (banned && is_banned(u, j, a0))) continue;
                const int c1 = u + G.off[(j + 5) % 6], c2 = u + G.off[(j + 1) % 6];
                const int v1 = c1 == a0 ? -1 : occ[c1], v2 = c2 == a0 ? -1 : occ[c2];
                const int pp = (v1 >= 0 && v2 == -1) ? c1 : (v2 >= 0 && v1 == -1) ? c2 : -1;
                if (pp < 0 || start_code(u, pp, b, a0) != 7 || (P.start_mask >> 7 & 1)) continue;     // (only the corner of 60 degrees: pivot and three more)
                if (best[u] < 0 || dist[u] < best[u]) best[u] = dist[u];
            }
        }
    }
    struct C { int far, steps, site; };
    std::vector<C> c;
    for (size_t x = 0; x < occ.size(); x++) {
        if (best[x] < 0) continue;
        int far = 1 << 20;
        for (int t : free_tgt) far = std::min(far, G.dist((int)x, t));
        c.push_back(C{far, best[x], (int)x});
    }
    std::sort(c.begin(), c.end(), [](const C& a, const C& b) { return a.far != b.far ? a.far < b.far : a.steps != b.steps ? a.steps < b.steps : a.site < b.site; });
    for (const C& x : c) out.push_back(QR{G.q(x.site), G.r(x.site)});
    return out;
}

std::string SurfacePlanner::diagnose() {
    std::ostringstream o;
    int shown = 0, n_left = 0, n_leaf = 0, n_exit = 0;
    for (size_t m = 0; m < msite.size(); m++) {
        int s = msite[m];
        if (tgt[s]) continue;
        n_left++;
        bool leaf = mnch[m] == 0, ex = enterable(s);
        n_leaf += leaf;
        n_exit += leaf && ex;
        if (shown++ < 8) {
            o << "    module " << m << " at (" << G.q(s) << "," << G.r(s) << "): " << (leaf ? "holds nobody" : "another module holds on to it")
              << ", " << (ex ? "can roll out" : "cannot roll out (no two empty neighbours in a row)");
            if (!leaf) {
                o << "; held by";
                for (size_t c = 0; c < msite.size(); c++)
                    if (mpar[c] == s) o << " " << c << (tgt[msite[c]] ? "(stays)" : "(leaves)");
            }
            o << "\n";
        }
    }
    o << "  modules that still have to leave: " << n_left << " (" << n_leaf << " hold nobody, " << n_exit << " of those can roll out)\n";
    shown = 0;
    int n_tgt = 0;
    for (int d = level; d < (int)level_sites.size() && d <= level; d++)
        for (int s : level_sites[d]) {
            if (occ[s] != -1) continue;
            n_tgt++;
            if (shown++ < 8)
                o << "    target (" << G.q(s) << "," << G.r(s) << ") layer " << d << ": " << occ_count(s) << " occupied neighbours, "
                  << (has_perm_nb(s) ? "" : "no fixed neighbour, ") << (enterable(s) ? "can be entered" : "cannot be entered")
                  << (wedge_safe(s) ? "" : ", filling it would close a gap") << "\n";
        }
    o << "  empty target sites in layer " << level << ": " << n_tgt << "\n";
    if (std::getenv("LAT_WHY")) {   // (for whoever debugs a run that stopped) a map of what the free modules can get to
        o << why_log;
        std::vector<char> mark(occ.size(), 0);     // 1 reached, 2 a step to it was refused by the start rule, 3 by a ban
        long refused = 0, barred = 0;
        for (size_t m = 0; m < msite.size(); m++) {
            const int a0 = msite[m];
            if (tgt[a0] || mnch[m] != 0 || !enterable(a0) || (frozen && (*frozen)[m])) continue;
            std::vector<int> q{a0};
            std::vector<char> seen(occ.size(), 0);
            seen[a0] = 1;
            for (size_t h = 0; h < q.size(); h++) {
                const int u = q[h];
                for (int j = 0; j < 6; j++) {
                    const int b = u + G.off[j];
                    if (seen[b] || (occ[b] != -1 && b != a0)) continue;
                    if (pivot_of(u, j, a0) >= 0) {
                        seen[b] = 1, q.push_back(b);
                        if (b != a0) mark[b] = 1;
                        continue;
                    }
                    const int c1 = u + G.off[(j + 5) % 6], c2 = u + G.off[(j + 1) % 6];
                    const int v1 = c1 == a0 ? -1 : occ[c1], v2 = c2 == a0 ? -1 : occ[c2];
                    const int pp = (v1 >= 0 && v2 == -1) ? c1 : (v2 >= 0 && v1 == -1) ? c2 : -1;
                    if (pp < 0) continue;
                    const bool ban = banned && is_banned(u, j, a0);
                    (ban ? barred : refused)++;
                    if (mark[b] != 1) mark[b] = ban ? 3 : 2;
                    if (std::getenv("LAT_WHY")[0] == '2')
                        o << "    refused: module " << m << " from (" << G.q(u) << "," << G.r(u) << ") to (" << G.q(b) << "," << G.r(b) << ") round (" << G.q(pp) << "," << G.r(pp)
                          << "): " << (ban ? "banned" : "start " + std::to_string(start_code(u, pp, b, a0))) << "\n";
                }
            }
        }
        o << "  steps refused by the start rule " << refused << ", by bans " << barred << "\n";
        int r0 = 1 << 30, r1 = -(1 << 30), x0 = 1 << 30, x1 = -(1 << 30);
        for (size_t x = 0; x < occ.size(); x++)
            if (occ[x] >= 0 || tgt[x] || mark[x]) {
                const int q = G.q((int)x), r = G.r((int)x);
                r0 = std::min(r0, r), r1 = std::max(r1, r), x0 = std::min(x0, 2 * q + r), x1 = std::max(x1, 2 * q + r);
            }
        for (int r = r1; r >= r0; r--) {
            std::string line(x1 - x0 + 1, ' ');
            for (size_t x = 0; x < occ.size(); x++) {
                if (G.r((int)x) != r) continue;
                const int c = 2 * G.q((int)x) + r - x0;
                if (c < 0 || c > x1 - x0) continue;
                char ch = 0;
                if (occ[x] >= 0) ch = tgt[x] ? '#' : frozen && (*frozen)[occ[x]] ? 'f' : mnch[occ[x]] != 0 ? 'o' : enterable((int)x) ? 'L' : 'l';
                else if (tgt[x]) ch = mark[x] == 1 ? ':' : mark[x] ? 'X' : '.';
                else if (mark[x]) ch = mark[x] == 1 ? '+' : mark[x] == 2 ? 'x' : 'b';
                if (ch) line[c] = ch;
            }
            o << "   " << (r < 0 ? "" : " ") << r << (std::abs(r) < 10 ? "  " : " ") << line << "\n";
        }
        o << "  # stays  o has to go, holds somebody  L holds nobody and can roll out  l holds nobody, shut in\n  . empty place  : empty place a free module can get to  + other site it can get to  x X site it would get to but for the start rule  b but for a ban\n";
    }
    return o.str();
}

}  // namespace lat
