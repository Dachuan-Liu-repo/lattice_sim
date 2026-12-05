#include "view.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace lat {

static const char* const VIEWER_HTML =
#include "viewer_html.hpp"
    ;

static const char* MARK = "/*RUN_DATA*/";

static void base64(std::ostream& f, const void* data, size_t bytes) {
    static const char* A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const unsigned char* p = (const unsigned char*)data;
    std::string out;
    out.reserve(1 << 16);
    size_t i = 0;
    for (; i + 2 < bytes; i += 3) {
        unsigned v = (p[i] << 16) | (p[i + 1] << 8) | p[i + 2];
        out += A[v >> 18], out += A[(v >> 12) & 63], out += A[(v >> 6) & 63], out += A[v & 63];
        if (out.size() >= 65532) f << out, out.clear();
    }
    if (i + 1 == bytes) {
        unsigned v = p[i] << 16;
        out += A[v >> 18], out += A[(v >> 12) & 63], out += "==";
    } else if (i + 2 == bytes) {
        unsigned v = (p[i] << 16) | (p[i + 1] << 8);
        out += A[v >> 18], out += A[(v >> 12) & 63], out += A[(v >> 6) & 63], out += '=';
    }
    f << out;
}

template <class T>
static void field(std::ostream& f, const char* name, const std::vector<T>& v) {
    f << "  " << name << ": \"";
    base64(f, v.data(), v.size() * sizeof(T));
    f << "\",\n";
}

// waits as 4-byte numbers once there are very many of them (the page would get too large otherwise)
static bool short_waits(const Plan& plan) { return plan.step_wait.size() > 2000000; }

double view_size(const Plan& plan, bool with_support) {
    double raw = plan.start_site.size() * 5.0 + plan.moves.size() * 33.0 + plan.step_code.size() * (with_support ? 2.0 : 1.0) +
                 plan.step_wait.size() * (short_waits(plan) ? 4.0 : 8.0);
    for (uint8_t t : plan.target) raw += t ? 4 : 0;
    return raw * 4 / 3 + 70000;
}

void write_view(const std::string& path, const Plan& plan, const Params& pr, const std::string& summary_json, const std::string& template_file,
                const std::vector<float>* support, double support_cap, double support_need, const ViewSlides* slides,
                const std::vector<GroupInfo>* groups) {
    if (plan.move_first.size() != plan.moves.size() + 1) throw std::runtime_error("the plan has no compact steps: the viewer cannot be written");
    std::string page;
    if (template_file.empty()) page = VIEWER_HTML;
    else {
        std::ifstream t(template_file);
        if (!t) throw std::runtime_error("cannot open " + template_file);
        std::stringstream ss;
        ss << t.rdbuf();
        page = ss.str();
    }
    size_t at = page.find(MARK);
    if (at == std::string::npos) throw std::runtime_error("the viewer page has no place for the data");

    const Grid& G = plan.grid;
    size_t n = plan.start_site.size();
    std::vector<int32_t> target, m_mod, m_src, m_dst;
    std::vector<int8_t> hold(n), m_hold;
    std::vector<double> m_dep, m_arr;
    for (size_t i = 0; i < n; i++) hold[i] = plan.start_parent[i] >= 0 ? (int8_t)G.dir(plan.start_site[i], plan.start_parent[i]) : (int8_t)-1;
    for (int s = 0; s < G.size(); s++)
        if (plan.target[s]) target.push_back(s);
    for (const Move& m : plan.moves) {
        m_mod.push_back(m.mod), m_src.push_back(m.src), m_dst.push_back(m.dst);
        m_dep.push_back(m.depart), m_arr.push_back(m.arrive);
        m_hold.push_back((int8_t)G.dir(m.dst, m.parent));
    }

    std::ofstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot write " + path);
    f.write(page.data(), (std::streamsize)at);
    f << std::setprecision(17) << "const RUN = {\n  info: " << summary_json << ",\n"
      << "  grid: {q0: " << G.q0 << ", r0: " << G.r0 << ", W: " << G.W << ", H: " << G.H << "},\n"
      << "  t: {roll: " << pr.t_roll << ", stroke: " << pr.t_stroke << ", repoint: " << pr.t_repoint << "},\n"
      << "  n: " << n << ", moves: " << plan.moves.size() << ", steps: " << plan.step_code.size() << ",\n";
    if (groups && !groups->empty()) {   // several groups on the floor: where each is, for its caption
        f << "  groups: [";
        for (size_t g = 0; g < groups->size(); g++) {
            const GroupInfo& gi = (*groups)[g];
            std::string name;
            for (char c : gi.name) name += (c == '"' || c == '\\') ? ' ' : c;
            size_t arrow = name.find("->");
            if (arrow != std::string::npos) name.replace(arrow, 2, "\u2192");
            f << (g ? ", " : "") << "{name: \"" << name << "\", first: " << gi.first << ", n: " << gi.n << ", x0: " << gi.x0 << ", x1: " << gi.x1
              << ", y0: " << gi.y0 << ", y1: " << gi.y1 << ", t: " << gi.makespan << "}";
        }
        f << "],\n";
    }
    field(f, "start", plan.start_site);
    field(f, "hold", hold);
    field(f, "target", target);
    field(f, "mMod", m_mod);
    field(f, "mSrc", m_src);
    field(f, "mDst", m_dst);
    field(f, "mDep", m_dep);
    field(f, "mArr", m_arr);
    field(f, "mHold", m_hold);
    field(f, "mFirst", plan.move_first);
    field(f, "sCode", plan.step_code);
    if (support && support->size() == plan.step_code.size() && support_cap > 0) {
        const double parts = 200.0 / support_cap;
        const int first_enough = (int)std::ceil(support_need * parts - 1e-9);    // the smallest byte that means "enough"
        std::vector<uint8_t> b(support->size());
        for (size_t i = 0; i < b.size(); i++) {
            double x = (*support)[i];
            int v = (int)std::lround(std::min(x, support_cap) * parts);
            if (x < support_need) v = std::min(v, first_enough - 1);
            else v = std::max(v, std::min(first_enough, 200));
            b[i] = (uint8_t)std::max(0, std::min(200, v));
        }
        field(f, "sSup", b);
        f << "  supCap: " << support_cap << ",\n";
    }
    if (slides && slides->carry) {
        field(f, "ruT", *slides->real_t);
        field(f, "ruM", *slides->real_m);
        field(f, "ruX", *slides->real_x);
        field(f, "ruY", *slides->real_y);
        field(f, "ruA", *slides->real_a);
        field(f, "ruF", *slides->real_f);
        f << "  maxOff: " << slides->max_off << ",\n";
        std::string why;
        for (char c : slides->stop_why) why += (c == '"' || c == '\\') ? ' ' : c;
        if (slides->adaptive) f << "  adaptive: 1,\n  goal: " << slides->goal << ",\n";
        f << std::setprecision(10) << "  carry: 1,\n  pitchMm: " << slides->pitch * 1000 << ",\n  slipMm: " << slides->tolerance * 1000 << ",\n  stopT: " << slides->stop_t
          << ",\n  stopWhy: \"" << why << "\",\n";
    }
    if (slides && slides->all && slides->step && !slides->step->empty()) {
        // only the motions that occur, numbered anew; every second frame is enough for the eye (15 a second)
        std::vector<int32_t> number(slides->all->size(), -1);
        std::vector<uint16_t> ids;
        std::vector<uint32_t> steps;
        std::vector<int> used;
        for (size_t k = 0; k < slides->step->size() && used.size() < 65000; k++) {
            int id = (*slides->id)[k];
            if (number[id] < 0) number[id] = (int32_t)used.size(), used.push_back(id);
            ids.push_back((uint16_t)number[id]), steps.push_back((*slides->step)[k]);
        }
        field(f, "slStep", steps);
        field(f, "slId", ids);
        std::ostringstream o;
        o << std::setprecision(5) << "  slipMm: " << slides->tolerance * 1000 << ",\n  slides: [\n";
        for (size_t u = 0; u < used.size(); u++) {
            const Slide& sl = (*slides->all)[used[u]];
            std::vector<int> pick;
            for (int k = 0; k < sl.frames; k += 2) pick.push_back(k);
            if (pick.back() != sl.frames - 1) pick.push_back(sl.frames - 1);
            o << "    {u: " << sl.units << ", s: " << sl.seconds << ", push: " << sl.most_push * 1000 << ", miss: " << sl.roller_miss * 1000
              << ", ok: " << (sl.arrived ? 1 : 0) << ", tr: [";
            for (size_t t = 0; t < sl.tracks.size(); t++) {
                const SlideTrack& tr = sl.tracks[t];
                o << (t ? ", " : "") << "{q: " << tr.dq << ", r: " << tr.dr << ", m: " << (tr.roller ? 1 : 0);
                // a standing module that hardly moves: where it starts and where it ends is enough
                std::vector<int> ends{pick.front(), pick.back()};
                const std::vector<int>& use = (!tr.roller && tr.peak < 0.0004) ? ends : pick;
                auto list = [&](const char* name, const std::vector<float>& v, double unit) {
                    o << ", " << name << ": [";
                    for (size_t i = 0; i < use.size(); i++) {
                        float x = v[use[i]];
                        if (i) o << ",";
                        if (x == x) o << std::lround(x / unit) * unit;
                        else o << "null";
                    }
                    o << "]";
                };
                list("x", tr.x, 1e-4), list("y", tr.y, 1e-4), list("a", tr.a, 1e-3);
                o << "}";
            }
            o << "]}" << (u + 1 < used.size() ? "," : "") << "\n";
        }
        o << "  ],\n";
        f << o.str();
    }
    if (short_waits(plan)) {
        std::vector<float> w(plan.step_wait.begin(), plan.step_wait.end());
        field(f, "sWait", w);
        f << "  waitBytes: 4\n};\n";
    } else {
        field(f, "sWait", plan.step_wait);
        f << "  waitBytes: 8\n};\n";
    }
    f.write(page.data() + at + std::string(MARK).size(), (std::streamsize)(page.size() - at - std::string(MARK).size()));
    if (!f) throw std::runtime_error("cannot write " + path);
}

void open_in_browser(const std::string& path) {
    std::string quoted = "\"" + path + "\"";
#if defined(_WIN32)
    std::string cmd = "start \"\" " + quoted;
#elif defined(__APPLE__)
    std::string cmd = "open " + quoted;
#else
    std::string cmd = "xdg-open " + quoted + " >/dev/null 2>&1 &";
#endif
    if (std::system(cmd.c_str()) != 0) { /* no browser to open it with: the file is still there */ }
}

}  // namespace lat
