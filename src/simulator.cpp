#include "simulator.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <stdexcept>

namespace lat {

namespace {
const double PI = 3.14159265358979323846;
}

Simulator::Simulator(const Grid& grid, const std::vector<int32_t>& start_site, const std::vector<int32_t>& start_holds,
                     const std::vector<uint8_t>& target, const Params& pr)
    : G(grid), P(pr), n_((int)start_site.size()), target_(target), site_(start_site), mag_(start_holds) {
    occ_.assign(G.size(), -1);
    body_.assign(G.size(), -1);
    transit_.assign(n_, 0);
    busy_.assign(n_, 0);
    users_.assign(n_, 0);
    kids_.assign(n_, 0);
    for (int i = 0; i < n_; i++) occ_[site_[i]] = i;
    for (int i = 0; i < n_; i++)
        if (mag_[i] >= 0 && occ_[mag_[i]] >= 0) kids_[occ_[mag_[i]]]++;
    for (int i = 0; i < n_; i++)
        if (mag_[i] < 0) pieces_++;           // one module that holds nothing per separate group
    pieces_ = std::max(pieces_, 1);
}

std::string Simulator::where(int s) const {
    std::ostringstream o;
    o << "(" << G.q(s) << "," << G.r(s) << ")";
    return o.str();
}

bool Simulator::clear_around(int s, int m) const {
    if (body_[s] != -1 && body_[s] != m) return false;
    for (int k = 0; k < 6; k++) {
        int b = body_[s + G.off[k]];
        if (b != -1 && b != m) return false;
    }
    return true;
}

std::string Simulator::can_leave(int m) const {
    if (target_[site_[m]]) return "it is on a target site and has to stay";
    if (kids_[m] != 0) return "another module holds on to it";
    if (users_[m] != 0) return "another module is pivoting on it";
    if (P.max_movers > 0 && in_transit_ >= P.max_movers) return "too many modules in transit already";
    if (!clear_around(site_[m], m)) return "a module in transit is next to it";
    return "";
}

void Simulator::leave(int m) {
    if (mag_[m] >= 0 && occ_[mag_[m]] >= 0) {   // its bond becomes the grip of a module in transit
        kids_[occ_[mag_[m]]]--;
        users_[occ_[mag_[m]]]++;
    }
    transit_[m] = 1;
    body_[site_[m]] = m;
    in_transit_++;
    max_in_transit = std::max(max_in_transit, in_transit_);
}

std::string Simulator::roll(int m, int to) {
    if (busy_[m]) return "its previous step has not ended";
    int from = site_[m], p = mag_[m];
    if (p < 0) return "its magnet holds nothing";
    int pm = occ_[p];
    if (pm < 0 || transit_[pm] || G.dist(from, p) != 1) return "its magnet does not hold a fixed neighbour";
    if (G.dist(from, to) != 1 || G.dist(to, p) != 1) return "the roll is not 60 deg around its pivot " + where(p);
    int far = from + to - p;   // the site on the other side of the gap
    if (occ_[to] != -1 || body_[to] != -1) return "the site " + where(to) + " is occupied";
    if (occ_[far] != -1 || body_[far] != -1) return "the gap at " + where(to) + " is too narrow";
    if (!clear_around(to, m)) return "it would roll next to another module in transit at " + where(to);
    if (P.open_rolls && (occ_[2 * from - p] != -1 || body_[2 * from - p] != -1)) return "it would start wedged between its pivot and the module at " + where(2 * from - p);
    if (!transit_[m]) {
        std::string why = can_leave(m);
        if (!why.empty()) return why;
        if (users_[pm] != 0) return "another module in transit holds its pivot " + where(p);
    }
    const int units = next_units;
    bool failed_now = false;            // adaptive: the real motion does not get the module to its site
    next_units = 1;
    last_slide = -1;
    if (fm_) {   // can the standing modules around the pivot hold it while this module is dragged around it?
        auto standing = [&](int s) {
            int o = occ_[s];
            if (o < 0 || o == m || transit_[o]) return -2;
            return mag_[o] >= 0 ? G.dir(s, mag_[o]) : -1;
        };
        Support sp = fm_->roll(G, from, to, p, standing, std::max(required_, REPORT_UP_TO));
        if (refuse_ && sp.factor < required_) {
            std::ostringstream o;
            o << "the modules around its pivot " << where(p) << " cannot hold it: support factor " << sp.factor << ", " << limit_text(sp.limits);
            return o.str();
        }
        last_support = sp.factor;
        if (forces.rolls == 0 || sp.factor < forces.lowest)
            forces.lowest = sp.factor, forces.lowest_t = t_, forces.lowest_mod = m, forces.lowest_pivot = p, forces.lowest_limits = sp.limits;
        forces.rolls++;
        if (sp.factor < required_) forces.weak++;
        if (sp.factor < 1.0) forces.failing++;
        if (sm_ && !real_.halted) {   // and what really happens there (a run that has stopped is only checked against the rules)
            if (covered_.empty()) covered_.assign(n_, 0);
            if (covered_[m] > 0) covered_[m]--;
            else {
                // the weakest step of the motion decides whether it is simulated (the later steps are looked at now
                // as the structure stands; they are judged again when their turn comes)
                double weakest = sp.factor;
                const int kf = G.dir(p, from), sense = ((G.dir(p, to) - kf + 6) % 6 == 1) ? 1 : -1;
                for (int k = 1; k < units && weakest >= slide_below_; k++) {
                    int a = p + G.off[((kf + sense * k) % 6 + 6) % 6], b = p + G.off[((kf + sense * (k + 1)) % 6 + 6) % 6];
                    weakest = std::min(weakest, fm_->roll(G, a, b, p, standing, std::max(required_, REPORT_UP_TO)).factor);
                }
                covered_[m] = units - 1;
                const bool real = carry_;
                bool simulate = weakest < slide_below_, ran = true;
                if (real && stuck_[m]) simulate = false;        // it has given up: it stays where it is
                else if (real && !simulate) {
                    simulate = off_[m] || off_near(m, p);
                    // a strong pivot with everything near it on the lattice: the module rolls as the lattice says
                    if (!simulate && pose_[m].set) put(m, RealPose(), t_, from, false);
                }
                if (simulate) {
                    Slide mine;
                    if (real) {   // from where everything really is, and it stays where it ends
                        const double pitch = 2 * sm_->physics().radius, t_end = t_ + units * P.t_roll;
                        const int goal = p + G.off[((kf + sense * units) % 6 + 6) % 6];
                        double px, py, mx, my;
                        world(pm, px, py), world(m, mx, my);
                        int kf2 = -1;
                        const int c = std::hypot(mx - px, my - py) > pitch + 0.006 && sm_->options().touch && adaptive_ ? touch_pivot(m, sense, kf2) : -1;
                        if (c >= 0) {
                            // The module the lattice has it rolling around is out of reach, but it does lie against
                            // another one: it takes hold of that one and rolls on the same way round, as far as the
                            // next module it comes to lie against. Where that is on the lattice is read afterwards.
                            std::vector<RealBody> bodies;
                            std::vector<int> mods;
                            const int pc = site_[c];
                            gather(c, m, pc, bodies, mods);
                            const double ox = lattice_x(pc), oy = lattice_y(pc), t1 = t_ + P.t_roll;
                            RealBody& me = bodies.back();           // its magnet is on that module now
                            me.a = std::atan2((oy + bodies[0].y) - my, (ox + bodies[0].x) - mx), me.e = 0.0, me.magnet = true;
                            mine = sm_->move_real(bodies, kf2, ((kf2 + sense) % 6 + 6) % 6, 1);
                            for (size_t i = 0; i < bodies.size(); i++) {
                                if (bodies[i].wall) continue;
                                RealPose q;
                                q.set = true, q.x = ox + bodies[i].x, q.y = oy + bodies[i].y, q.a = bodies[i].a, q.e = bodies[i].e;
                                put(mods[i], q, t1, i + 1 == bodies.size() ? from : site_[mods[i]], i + 1 != bodies.size());
                            }
                            failed_now = true;
                            failures.push_back(Failure{m, p, from, to, t_, t1, mine.short_of, mine.off_pivot, true, !mine.off_pivot && mine.arrived});
                            real_.repivots++;
                            if (keep_) {
                                sm_->slides.push_back(mine), sm_->used.push_back(1);
                                last_slide = (int)sm_->slides.size() - 1;
                            }
                        } else if (std::hypot(mx - px, my - py) > pitch + 0.006) {
                            // the module it should roll around is not there: its magnet holds nothing
                            ran = false;
                            if (adaptive_) failed_now = true, failures.push_back(Failure{m, p, from, to, t_, t_end, units * PI / 3, true, false});
                            else give_up(m, p, from, t_end, units * PI / 3, true, false);
                        } else {
                            std::vector<RealBody> bodies;
                            std::vector<int> mods;
                            gather(pm, m, p, bodies, mods);
                            mine = sm_->move_real(bodies, kf, G.dir(p, to), units);
                            const double ox = lattice_x(p), oy = lattice_y(p);
                            bool failed = mine.off_pivot || std::fabs(mine.short_of) > 15 * PI / 180, moved = false;
                            if (sm_->options().touch && !mine.off_pivot && mine.arrived) {
                                // it lies against a module: near enough to the new site, that is where it is; otherwise
                                // it has got somewhere, and the lattice is read again from where it really stands
                                if (std::fabs(mine.short_of) <= 30 * PI / 180) failed = false;
                                else moved = true;
                            }
                            if (failed && !adaptive_) stuck_[m] = 1;   // (before its place is noted, so that the viewer is told)
                            for (size_t i = 0; i < bodies.size(); i++) {
                                if (bodies[i].wall) continue;
                                const bool roller = i + 1 == bodies.size();
                                RealPose q;
                                q.set = true, q.x = ox + bodies[i].x, q.y = oy + bodies[i].y, q.a = bodies[i].a, q.e = bodies[i].e;
                                put(mods[i], q, t_end, roller ? (failed && adaptive_ ? from : goal) : site_[mods[i]], !roller);
                            }
                            if (failed && adaptive_) failed_now = true, failures.push_back(Failure{m, p, from, to, t_, t_end, mine.short_of, mine.off_pivot, true, moved});
                            else if (failed) give_up(m, p, from, t_end, mine.short_of, mine.off_pivot, true);
                            if (keep_) {
                                sm_->slides.push_back(mine), sm_->used.push_back(1);
                                last_slide = (int)sm_->slides.size() - 1;
                            }
                        }
                    } else {
                        last_slide = sm_->roll(G, from, to, p, standing, units);
                        mine = sm_->slides[last_slide];
                        mine.tracks.clear();
                    }
                    const Slide& sl = mine;
                    const double tol = sm_->options().tolerance;
                    if (ran) slides.motions++;
                    if (ran && !sl.held) {
                        slides.not_held++;
                        if (sl.most_push > tol) slides.pushed++;
                        if (!sl.arrived) slides.failed++;
                        if (slides.first_t < 0)
                            slides.first_t = t_, slides.first_mod = m, slides.first_pivot = p, slides.first_push = sl.most_push, slides.first_miss = sl.roller_miss;
                    }
                    if (sl.most_push > slides.largest) slides.largest = sl.most_push, slides.largest_t = t_, slides.largest_mod = m, slides.largest_pivot = p;
                }
            }
        }
    }
    if (!transit_[m]) leave(m);
    if (failed_now) {                   // it stays on the site it started from; the time of the attempt passes
        covered_[m] = 0;
        busy_[m] = 1;
        failed_rolls++;
        running_.push(Run{t_ + units * P.t_roll, m, from, from, ATTEMPT});
        return "";
    }
    body_[to] = m;
    busy_[m] = 1;
    if (carry_) rolling_[m] = 1;
    rolls++;
    running_.push(Run{t_ + P.t_roll, m, from, to, ROLL});
    return "";
}

std::string Simulator::switch_to(int m, int nb) {
    if (busy_[m]) return "its previous step has not ended";
    if (G.dist(site_[m], nb) != 1) return where(nb) + " is not a neighbour";
    int pm = occ_[nb];
    if (pm < 0 || transit_[pm]) return "there is no fixed module at " + where(nb);
    if (users_[pm] != 0 && mag_[m] != nb) return "another module in transit holds " + where(nb);
    if (!transit_[m]) {
        std::string why = loose ? "" : can_leave(m);    // loose: a standing module may re-point while others hold on to it
        if (!why.empty()) return why;
        leave(m);
    }
    if (mag_[m] >= 0 && occ_[mag_[m]] >= 0) users_[occ_[mag_[m]]]--;   // lets go at once
    mag_[m] = -1;
    users_[pm]++;                                                      // nobody else may take the new pivot meanwhile
    busy_[m] = 1;
    switches++;
    running_.push(Run{t_ + P.t_switch(), m, site_[m], nb, SWITCH});
    return "";
}

std::string Simulator::settle(int m) {
    if (!transit_[m]) return "it is not in transit";
    if (busy_[m]) return "its last step has not ended";
    if (!loose && !target_[site_[m]]) return "it is not on a target site";
    int p = mag_[m];
    if (p < 0 || occ_[p] < 0 || transit_[occ_[p]] || (!loose && !target_[p]) || G.dist(site_[m], p) != 1) return "it does not hold a neighbour that stays";
    users_[occ_[p]]--;
    kids_[occ_[p]]++;
    transit_[m] = 0;
    body_[site_[m]] = -1;
    in_transit_--;
    last_settle = t_;
    return "";
}

void Simulator::advance(double t) {
    // a step that ends "now" up to rounding of the clock counts as ended
    const double tol = 1e-12 * std::max(1.0, std::fabs(t));
    while (!running_.empty() && running_.top().end <= t + tol) {
        Run r = running_.top();
        running_.pop();
        t_ = std::max(t_, r.end);
        busy_[r.m] = 0;
        if (r.type == ATTEMPT) continue;
        if (r.type == ROLL) {
            // (a motion of several 60 degree steps around one pivot is one roll: it is rolling until the last of them)
            if (carry_ && (covered_.empty() || covered_[r.m] == 0)) rolling_[r.m] = 0;
            occ_[r.from] = -1;
            body_[r.from] = -1;
            occ_[r.to] = r.m;
            site_[r.m] = r.to;
        } else {
            mag_[r.m] = r.to;
            if (carry_ && !real_.halted) rest(r.m);
        }
    }
    t_ = std::max(t_, t);
}

// ---------------------------------------------------------------- where the modules really are

void Simulator::use_carry(bool stop_first, bool keep) {
    if (!sm_) throw std::runtime_error("carry: needs the motion model");
    carry_ = true, stop_first_ = stop_first, keep_ = keep;
    pose_.assign(n_, RealPose());
    shown_.assign(n_, RealPose());
    shown_flag_.assign(n_, 0);
    off_.assign(n_, 0);
    rolling_.assign(n_, 0);
    stuck_.assign(n_, 0);
    real_.on = true;
}

double Simulator::lattice_x(int s) const { return 2 * sm_->physics().radius * (G.q(s) + 0.5 * G.r(s)); }
double Simulator::lattice_y(int s) const { return 2 * sm_->physics().radius * std::sqrt(3.0) / 2 * G.r(s); }

// where module m really is, m (its lattice site if nothing ever moved it from there)
void Simulator::world(int m, double& x, double& y) const {
    if (carry_ && pose_[m].set) x = pose_[m].x, y = pose_[m].y;
    else x = lattice_x(site_[m]), y = lattice_y(site_[m]);
}

// Module m is at p from now on, in world coordinates (p.set = false: on its lattice site). ref: the site the plan has
// it on then; standing: it stands there (a rolling module is on its way, the direction of its magnet says nothing).
void Simulator::put(int m, const RealPose& p, double t, int ref, bool standing) {
    const double pitch = 2 * sm_->physics().radius;
    pose_[m] = p;
    if (!p.set) off_[m] = 0;
    else {
        const double away = std::hypot(p.x - lattice_x(ref), p.y - lattice_y(ref));
        double turned = 0.0;
        if (standing && mag_[m] >= 0 && !stuck_[m]) {
            turned = p.a - G.dir(site_[m], mag_[m]) * PI / 3;
            while (turned > PI) turned -= 2 * PI;
            while (turned < -PI) turned += 2 * PI;
        }
        // motions near a module start from where it really is once it is this far from the lattice (the servo that
        // steers a roll is content within 0.3 degrees, which is 0.4 mm at the centre of the rolling module)
        off_[m] = stuck_[m] || away > 0.0005 || std::fabs(turned) > 0.5 * PI / 180;
        if (!stuck_[m]) max_off = std::max(max_off, away / pitch);
    }
    if (keep_) {   // for the viewer, once it differs visibly from what the viewer was told last
        RealPose& was = shown_[m];
        const uint8_t flag = !p.set ? 0 : stuck_[m] ? 2 : 1;
        double turn = p.a - was.a;
        while (turn > PI) turn -= 2 * PI;
        while (turn < -PI) turn += 2 * PI;
        if (flag != shown_flag_[m] || (p.set && (std::hypot(p.x - was.x, p.y - was.y) > 2e-5 || (mag_[m] >= 0 && std::fabs(turn) > 0.2 * PI / 180)))) {
            real_events.push_back(RealEvent{t, m, (float)(p.x / pitch), (float)(p.y / pitch),
                                            p.set && (mag_[m] >= 0 || stuck_[m]) ? (float)p.a : std::numeric_limits<float>::quiet_NaN(), flag});
            was = p, shown_flag_[m] = flag;
        }
    }
}

// Is a module that is off the lattice near the pivot on site p (near by where the plan has it, or by where it really
// is)? Then the roll around that pivot starts from the real places.
bool Simulator::off_near(int roller, int p) const {
    const int rad = sm_->options().radius;
    const double reach = (rad + 1) * 2 * sm_->physics().radius;
    double px, py, x, y;
    world(occ_[p], px, py);
    for (int o = 0; o < n_; o++) {
        if (!off_[o] || o == roller) continue;
        if (G.dist(site_[o], p) <= rad) return true;
        world(o, x, y);
        if (std::fabs(x - px) <= reach && std::fabs(y - py) <= reach && std::hypot(x - px, y - py) <= reach) return true;
    }
    return false;
}

// The modules around module `centre`, taken by where they really are: the centre first, `roller` (or nobody) last.
// origin: the lattice site their places are counted from. A module that is in the middle of a roll is left out.
void Simulator::gather(int centre, int roller, int origin, std::vector<RealBody>& bodies, std::vector<int>& mods) const {
    const int rad = sm_->options().radius;
    const double pitch = 2 * sm_->physics().radius, free = rad * pitch, reach = (rad + 1) * pitch;
    const double ox = lattice_x(origin), oy = lattice_y(origin);
    double cx, cy, x, y;
    world(centre, cx, cy);
    std::vector<int32_t>& index = scratch_;
    if ((int)index.size() != n_) index.assign(n_, -1);
    auto add = [&](int o, bool wall) {
        RealBody b;
        world(o, x, y);
        b.dq = G.q(site_[o]) - G.q(origin), b.dr = G.r(site_[o]) - G.r(origin);
        if (stuck_[o]) b.dq += 100000;                          // it is on no lattice site: nobody's neighbour by the plan
        b.x = x - ox, b.y = y - oy;
        // (with magnets in the shells, a module that stands has its own drawn in; the one that rolls has it out, on its pivot)
        b.magnet = sm_->options().surface > 0 && sm_->options().drawn_in && o != roller ? false : mag_[o] >= 0 || stuck_[o];
        b.a = pose_[o].set ? pose_[o].a : (mag_[o] >= 0 ? G.dir(site_[o], mag_[o]) * PI / 3 : 0.0);
        b.e = pose_[o].set ? pose_[o].e : 0.0;
        b.wall = wall;
        index[o] = (int)bodies.size();
        bodies.push_back(b), mods.push_back(o);
    };
    add(centre, false);
    for (int o = 0; o < n_; o++) {
        if (o == centre || o == roller || rolling_[o]) continue;
        world(o, x, y);
        if (std::fabs(x - cx) > reach || std::fabs(y - cy) > reach) continue;
        const double d = std::hypot(x - cx, y - cy);
        if (d <= reach) add(o, d > free || fixed(o));
    }
    if (roller >= 0) add(roller, false);
    for (size_t i = 0; i < bodies.size(); i++) {                // who holds whom, by the plan
        const int o = mods[i];
        if (o == roller) bodies[i].hold = 0, bodies[i].magnet = true;
        else if (!stuck_[o] && mag_[o] >= 0 && occ_[mag_[o]] >= 0) bodies[i].hold = index[occ_[mag_[o]]];
    }
    for (int o : mods) index[o] = -1;
}

// A roll of module m ended more than 15 degrees short of its site, or it came off its pivot (or the pivot was not
// there to begin with). A strict executor would stop the whole run at that. Here the module gives up and
// stays where it is, and the others go on (or, if asked for, the run stops as well).
// Module m is to roll on with the given sense (+1: the way the lattice directions count up), and the module the lattice
// has it rolling around is out of reach. Of the modules it really lies against, the one it can roll around that way
// without running into another one of them at once: the module it came to lie against last. kf: the lattice direction
// nearest to where m stands as seen from that module. -1: there is none.
int Simulator::touch_pivot(int m, int sense, int& kf) const {
    const double pitch = 2 * sm_->physics().radius;
    double mx, my, x, y;
    world(m, mx, my);
    // which way round the lattice directions count in the plane
    const int s0 = site_[m];
    const double ax = lattice_x(s0 + G.off[0]) - lattice_x(s0), ay = lattice_y(s0 + G.off[0]) - lattice_y(s0);
    const double bx = lattice_x(s0 + G.off[1]) - lattice_x(s0), by = lattice_y(s0 + G.off[1]) - lattice_y(s0);
    const double turn = (ax * by - ay * bx > 0 ? 1.0 : -1.0) * sense;
    std::vector<int> touch;
    for (int k = 0; k < n_; k++) {              // (a walker may be far from the site the lattice has it on)
        if (k == m || transit_[k] || occ_[site_[k]] != k) continue;
        world(k, x, y);
        if (std::fabs(x - mx) <= pitch + 0.002 && std::hypot(x - mx, y - my) <= pitch + 0.002) touch.push_back(k);
    }
    int best = -1;
    double best_clear = -0.15;          // (it may graze another one a little: the roll itself decides)
    for (int c : touch) {
        world(c, x, y);
        const double rx = mx - x, ry = my - y, l = std::hypot(rx, ry);
        const double vx = -turn * ry / l, vy = turn * rx / l;       // the way m sets off around c
        double clear = 1.0;
        for (int t : touch) {
            if (t == c) continue;
            double tx, ty;
            world(t, tx, ty);
            const double ux = mx - tx, uy = my - ty;
            clear = std::min(clear, (vx * ux + vy * uy) / std::hypot(ux, uy));
        }
        if (clear > best_clear) best_clear = clear, best = c;
    }
    if (best < 0) return -1;
    world(best, x, y);
    double most = -2;
    const int sc = site_[best];
    for (int d = 0; d < 6; d++) {
        const double dx = lattice_x(sc + G.off[d]) - lattice_x(sc), dy = lattice_y(sc + G.off[d]) - lattice_y(sc);
        const double dot = (dx * (mx - x) + dy * (my - y)) / (std::hypot(dx, dy) * std::hypot(mx - x, my - y));
        if (dot > most) most = dot, kf = d;
    }
    return best;
}

int Simulator::free_step(int m, int sense) {
    if (!carry_ || !sm_ || !transit_[m] || !running_.empty()) return 2;
    int kf = -1;
    const int c = touch_pivot(m, sense, kf);
    if (c < 0) return 1;
    double mx, my, x0, y0, x1, y1;
    world(m, mx, my);
    x0 = mx, y0 = my;
    std::vector<RealBody> bodies;
    std::vector<int> mods;
    const int pc = site_[c];
    gather(c, m, pc, bodies, mods);
    const double ox = lattice_x(pc), oy = lattice_y(pc), t1 = t_ + P.t_switch() + P.t_roll;
    RealBody& me = bodies.back();               // its magnet is on that module now
    me.a = std::atan2((oy + bodies[0].y) - my, (ox + bodies[0].x) - mx), me.e = 0.0, me.magnet = true;
    const Slide mine = sm_->move_real(bodies, kf, ((kf + sense) % 6 + 6) % 6, 1);
    for (size_t i = 0; i < bodies.size(); i++) {
        if (bodies[i].wall) continue;
        RealPose q;
        q.set = true, q.x = ox + bodies[i].x, q.y = oy + bodies[i].y, q.a = bodies[i].a, q.e = bodies[i].e;
        put(mods[i], q, t1, site_[mods[i]], i + 1 != bodies.size());
    }
    slides.motions++, real_.free_steps++;
    advance(t1);
    world(m, x1, y1);
    const double pitch = 2 * sm_->physics().radius;
    return mine.off_pivot || std::hypot(x1 - x0, y1 - y0) < 0.1 * pitch ? 2 : 0;
}

void Simulator::give_up(int m, int p, int from, double t, double short_of, bool off_pivot, bool ran) {
    stuck_[m] = 1;
    real_.stuck++;
    const bool pocket = ran && !off_pivot && occ_[2 * from - p] >= 0;
    if (pocket) real_.stuck_pocket++;
    if (!ran) real_.stuck_no_pivot++;
    if (real_.halt_mod < 0)
        real_.halt_t = t, real_.halt_mod = m, real_.halt_pivot = p, real_.halt_short = short_of, real_.halt_off_pivot = off_pivot, real_.halt_pocket = pocket;
    if (stop_first_) real_.halted = true;
    RealPose q = pose_[m];
    if (!q.set) {                                               // it never moved: it is still on the site it started this roll from
        q.set = true, q.x = lattice_x(from), q.y = lattice_y(from);
        q.a = mag_[m] >= 0 ? G.dir(site_[m], mag_[m]) * PI / 3 : 0.0;
    }
    put(m, q, t, from, false);
}

// The magnet of module m has just taken hold of a neighbour: it points at where that module really is, and its pull
// brings the two together. If one of them is off the lattice, the modules around come to rest in a short simulation.
void Simulator::rest(int m) {
    if (stuck_[m]) return;
    const int pm = occ_[mag_[m]];
    if (pm < 0 || !(off_[m] || off_[pm] || pose_[m].set)) return;
    const double pitch = 2 * sm_->physics().radius;
    RealPose mine;
    double tx, ty;
    mine.set = true;
    world(m, mine.x, mine.y), world(pm, tx, ty);
    mine.a = std::atan2(ty - mine.y, tx - mine.x), mine.e = 0;
    pose_[m] = mine;
    if (std::hypot(tx - mine.x, ty - mine.y) > 1.25 * pitch) {   // too far for the magnet: it holds nothing
        put(m, mine, t_, site_[m], false);
        return;
    }
    std::vector<RealBody> bodies;
    std::vector<int> mods;
    gather(m, -1, site_[m], bodies, mods);
    sm_->move_real(bodies, 0, 1, 0);
    slides.rests++;
    const double ox = lattice_x(site_[m]), oy = lattice_y(site_[m]);
    for (size_t i = 0; i < bodies.size(); i++) {
        if (bodies[i].wall) continue;
        RealPose q;
        q.set = true, q.x = ox + bodies[i].x, q.y = oy + bodies[i].y, q.a = bodies[i].a, q.e = bodies[i].e;
        put(mods[i], q, t_, site_[mods[i]], i != 0);
    }
}

std::string Simulator::relocate(int m, int site, int hold) {
    if (!transit_[m] || busy_[m]) return "it is not a module in transit between two steps";
    if (site != site_[m] && (occ_[site] != -1 || body_[site] != -1)) return "the site " + where(site) + " is occupied";
    const int pm = hold >= 0 ? occ_[hold] : -1;
    if (pm < 0 || pm == m || transit_[pm] || G.dist(site, hold) != 1) return "there is no fixed module next to " + where(site) + " to hold";
    if (mag_[m] >= 0 && occ_[mag_[m]] >= 0) users_[occ_[mag_[m]]]--;
    occ_[site_[m]] = -1, body_[site_[m]] = -1;
    site_[m] = site, occ_[site] = m, body_[site] = m;
    mag_[m] = hold, users_[pm]++;
    rolling_[m] = 0;
    if (pose_[m].set) rest(m);
    return "";
}

std::string Simulator::reregister(const std::vector<int32_t>& site, const std::vector<int32_t>& hold) {
    if (in_transit_ > 0) return "modules are in transit";
    for (int m = 0; m < n_; m++) {
        if (stuck_[m] || site[m] < 0) continue;
        if (!pose_[m].set && (site[m] != site_[m] || hold[m] != mag_[m])) {     // it stays where it is: that is no lattice site any more
            pose_[m].set = true, pose_[m].x = lattice_x(site_[m]), pose_[m].y = lattice_y(site_[m]);
            pose_[m].a = mag_[m] >= 0 ? G.dir(site_[m], mag_[m]) * PI / 3 : 0.0, pose_[m].e = 0;
        }
        occ_[site_[m]] = -1;
    }
    for (int m = 0; m < n_; m++) {
        if (stuck_[m] || site[m] < 0) continue;
        if (occ_[site[m]] != -1) return "two modules on the site " + where(site[m]);
        if (site[m] != site_[m]) off_[m] = 1;
        site_[m] = site[m], occ_[site[m]] = m;
    }
    std::fill(kids_.begin(), kids_.end(), 0);
    for (int m = 0; m < n_; m++) {
        if (stuck_[m]) continue;
        if (site[m] >= 0) mag_[m] = hold[m];
        if (mag_[m] >= 0 && occ_[mag_[m]] >= 0) kids_[occ_[mag_[m]]]++;
    }
    return "";
}

std::string Simulator::rebond(int m, int nb) {
    if (transit_[m] || busy_[m]) return "it is in transit";
    const int pm = occ_[nb];
    if (pm < 0 || pm == m || transit_[pm] || G.dist(site_[m], nb) != 1) return "there is no fixed module at " + where(nb);
    if (mag_[m] >= 0 && occ_[mag_[m]] >= 0) kids_[occ_[mag_[m]]]--;
    mag_[m] = nb, kids_[pm]++;
    switches++;
    if (carry_ && (pose_[m].set || off_[pm]) && !(sm_ && sm_->options().surface > 0 && sm_->options().drawn_in)) rest(m);     // (magnets in the shells: who holds whom is book-keeping only, no magnet moves)
    return "";
}

void Simulator::lose(int m) {
    if (mag_[m] >= 0 && occ_[mag_[m]] >= 0) (transit_[m] ? users_ : kids_)[occ_[mag_[m]]]--;
    if (transit_[m]) transit_[m] = 0, in_transit_--;
    occ_[site_[m]] = -1, body_[site_[m]] = -1;
    mag_[m] = -1;
    stuck_[m] = 1, rolling_[m] = 0;
    real_.stuck++;
    RealPose q = pose_[m];
    if (!q.set) q.set = true, q.x = lattice_x(site_[m]), q.y = lattice_y(site_[m]);
    put(m, q, t_, site_[m], false);
}

void Simulator::fix_at(int m, double x, double y) {
    if (fixed_.empty()) fixed_.assign(n_, 0);
    pose_[m].set = true, pose_[m].x = x, pose_[m].y = y;
    lose(m);
    real_.stuck--;              // (it is not one that gave up)
    fixed_[m] = 1;
}

void Simulator::place_at(int m, double x, double y) {
    RealPose p;
    p.set = true, p.x = x, p.y = y;
    p.a = mag_[m] >= 0 ? G.dir(site_[m], mag_[m]) * PI / 3 : 0.0, p.e = 0;
    put(m, p, t_, site_[m], true);
}

RealStats Simulator::real_stats(double tolerance) const {
    RealStats r = real_;
    if (!carry_) return r;
    double sum = 0;
    long counted = 0;
    for (int m = 0; m < n_; m++) {
        if (stuck_[m]) continue;                                // it is not where the plan has it at all
        const double d = pose_[m].set ? std::hypot(pose_[m].x - lattice_x(site_[m]), pose_[m].y - lattice_y(site_[m])) : 0.0;
        sum += d, counted++;
        if (d > tolerance) r.off++;
        if (d > r.largest) r.largest = d, r.largest_mod = m;
    }
    r.mean = sum / std::max(1L, counted);
    return r;
}

std::string Simulator::end_check(bool want_target) const {
    for (int i = 0; i < n_; i++)
        if (transit_[i] || busy_[i]) return "module " + std::to_string(i) + " never becomes part of the structure again";
    if (want_target)
        for (int s = 0; s < G.size(); s++)
            if ((occ_[s] >= 0) != (target_[s] != 0)) return "the final shape differs from the target at " + where(s);
    if (loose) return "";   // (the plan of another planner may end with two modules holding each other)
    // bonds: every module reaches the root of its group by following the magnets, and there are as many groups as at the start
    int roots = 0;
    std::vector<char> state(n_, 0);   // 0 unknown, 1 on the current path, 2 reaches the root
    std::vector<int> path;
    for (int i = 0; i < n_; i++) {
        path.clear();
        int m = i;
        while (state[m] == 0) {
            state[m] = 1;
            path.push_back(m);
            if (mag_[m] < 0) {
                roots++;
                break;
            }
            if (occ_[mag_[m]] < 0 || G.dist(site_[m], mag_[m]) != 1) return "the magnet of module " + std::to_string(m) + " holds nothing at the end";
            m = occ_[mag_[m]];
        }
        if (state[m] == 1 && mag_[m] >= 0) return "the magnets around module " + std::to_string(m) + " hold each other in a loop, apart from the rest";
        for (int x : path) state[x] = 2;
    }
    if (roots != pieces_) return "the structure is in " + std::to_string(roots) + " pieces at the end (it started as " + std::to_string(pieces_) + ")";
    return "";
}

CheckResult replay_plan(const Plan& plan, const Params& pr, ForceModel* forces, double required, bool keep_support,
                        SlideModel* slides, double slide_below, int carry, bool loose) {
    CheckResult R;
    const Grid& G = plan.grid;
    const int n = (int)plan.start_site.size();
    auto fail = [&](double t, int m, const std::string& what) {
        std::ostringstream o;
        o << "t = " << t << " s, module " << m << ": " << what;
        R.problem = o.str();
        return R;
    };
    if (!plan.have_actions) {
        R.problem = "the plan has no list of steps to check";
        return R;
    }
    {   // the start itself
        std::vector<int32_t> occ(G.size(), -1);
        for (int i = 0; i < n; i++) {
            if (occ[plan.start_site[i]] != -1) return fail(0, i, "two modules start on one site");
            occ[plan.start_site[i]] = i;
        }
        for (int i = 0; i < n; i++) {
            int p = plan.start_parent[i];
            if (p >= 0 && (occ[p] < 0 || G.dist(plan.start_site[i], p) != 1)) return fail(0, i, "at the start its magnet holds no neighbour");
        }
    }
    Simulator sim(G, plan.start_site, plan.start_parent, plan.target, pr);
    sim.loose = loose;
    if (forces) sim.use_forces(forces, required, false);
    if (forces && keep_support) R.support.assign(plan.actions.size(), 0.0f);
    // rolls of one module that follow each other around the same pivot are one motion: how many are still to come at each
    std::vector<uint8_t> run;
    if (forces && slides) {
        sim.use_slides(slides, slide_below);
        if (carry) sim.use_carry(carry == 2, keep_support);
        run.assign(plan.actions.size(), 1);
        std::vector<uint32_t> order(plan.actions.size());
        for (size_t i = 0; i < order.size(); i++) order[i] = (uint32_t)i;
        std::stable_sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) {
            const Action &x = plan.actions[a], &y = plan.actions[b];
            return x.mod != y.mod ? x.mod < y.mod : x.t0 < y.t0;
        });
        for (size_t k = order.size(); k-- > 1;) {
            const Action &a = plan.actions[order[k - 1]], &b = plan.actions[order[k]];
            if (a.mod == b.mod && a.type == ROLL && b.type == ROLL && a.piv == b.piv && std::fabs(b.t0 - a.t1) < 1e-9 && run[order[k]] < 3)
                run[order[k - 1]] = (uint8_t)(run[order[k]] + 1);
        }
    }

    struct Ev {
        double t;
        int kind, idx;   // 1 = a module settles, 2 = a step starts
    };
    std::vector<Ev> ev;
    ev.reserve(plan.actions.size() + plan.moves.size());
    std::vector<int32_t> move_of(n, -1);     // the move a module is in (loose: its next one, as they come in time order)
    std::vector<std::vector<int32_t>> later(n);
    std::vector<char> started(n, 0);
    for (size_t k = 0; k < plan.moves.size(); k++) {
        const int m = plan.moves[k].mod;
        if (move_of[m] >= 0 && !loose) return fail(plan.moves[k].depart, m, "it moves twice");
        if (move_of[m] < 0) move_of[m] = (int)k;
        else later[m].push_back((int)k);
        ev.push_back(Ev{plan.moves[k].arrive, 1, (int)k});
    }
    for (auto& l : later) std::reverse(l.begin(), l.end());
    for (size_t i = 0; i < plan.actions.size(); i++) ev.push_back(Ev{plan.actions[i].t0, 2, (int)i});
    std::sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) {
        if (a.t != b.t) return a.t < b.t;
        if (a.kind != b.kind) return a.kind < b.kind;
        return a.idx < b.idx;
    });

    for (const Ev& e : ev) {
        sim.advance(e.t);
        if (e.kind == 1) {
            const Move& mv = plan.moves[e.idx];
            if (sim.site_of(mv.mod) != mv.dst) return fail(e.t, mv.mod, "it is not on its target site when it should arrive");
            if (sim.holds(mv.mod) != mv.parent) return fail(e.t, mv.mod, "at arrival its magnet does not hold the module the plan says");
            std::string why = sim.settle(mv.mod);
            if (!why.empty()) return fail(e.t, mv.mod, "cannot become part of the structure: " + why);
            if (!later[mv.mod].empty()) move_of[mv.mod] = later[mv.mod].back(), later[mv.mod].pop_back(), started[mv.mod] = 0;
            continue;
        }
        const Action& a = plan.actions[e.idx];
        if (move_of[a.mod] < 0) return fail(e.t, a.mod, "it has steps but no move record");
        if (!started[a.mod]) {
            started[a.mod] = 1;
            if (std::fabs(plan.moves[move_of[a.mod]].depart - a.t0) > 1e-6) return fail(e.t, a.mod, "its departure time does not match its first step");
        }
        if (sim.site_of(a.mod) != a.from) return fail(e.t, a.mod, "it is not on the site where its step starts");
        double need = a.type == ROLL ? pr.t_roll : pr.t_switch();
        if (std::fabs((a.t1 - a.t0) - need) > 1e-6) return fail(e.t, a.mod, "a step does not last as long as the model says");
        std::string why;
        if (a.type == ROLL) {
            if (sim.holds(a.mod) != a.piv) return fail(e.t, a.mod, "it rolls around a module its magnet does not hold");
            if (!run.empty()) sim.next_units = run[e.idx];
            why = sim.roll(a.mod, a.to);
            if (why.empty() && !R.support.empty()) R.support[e.idx] = (float)std::min(sim.last_support, 1e6);
            if (why.empty() && keep_support && sim.last_slide >= 0 && (sim.carries() || !slides->slides[sim.last_slide].held))
                R.slide_step.push_back((uint32_t)e.idx), R.slide_id.push_back(sim.last_slide);
        } else {
            if (a.to != a.from) return fail(e.t, a.mod, "a magnet switch must not move the module");
            why = sim.switch_to(a.mod, a.piv);
        }
        if (!why.empty()) return fail(e.t, a.mod, std::string(a.type == ROLL ? "roll" : "magnet switch") + " not allowed: " + why);
    }
    sim.advance(std::numeric_limits<double>::infinity());
    R.forces = sim.forces;
    R.slides = sim.slides;
    if (sim.carries()) {
        R.real = sim.real_stats(slides->options().tolerance);
        R.real_events = std::move(sim.real_events);
        std::stable_sort(R.real_events.begin(), R.real_events.end(), [](const RealEvent& a, const RealEvent& b) { return a.t < b.t; });
        R.max_off = sim.max_off;
        for (int m = 0; m < n; m++) {
            double x, y;
            sim.world(m, x, y);
            R.real_x.push_back(x), R.real_y.push_back(y), R.real_stuck.push_back(sim.is_stuck(m) ? 1 : 0);
        }
    }
    R.max_in_transit = sim.max_in_transit;
    R.rolls = sim.rolls;
    R.switches = sim.switches;
    R.makespan = sim.last_settle;
    R.problem = sim.end_check(plan.complete);
    R.ok = R.problem.empty();
    return R;
}

}  // namespace lat
