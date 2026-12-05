// lattice_sim: reconfigure a structure of rolling magnetic modules into a target shape (no forces).
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>

#include "algorithm.hpp"
#include "io.hpp"
#include "adaptive.hpp"
#include "groups.hpp"
#include "shapes.hpp"
#include "forces.hpp"
#include "slide.hpp"
#include "simulator.hpp"
#include "view.hpp"

using namespace lat;

static const char* USAGE = R"(lattice_sim - rolling magnetic modules on a lattice: start shape -> target shape

Public version: the force model, the local motion model and runs with real positions are not included;
the options for them stop the run with a message.
              (no motion is integrated; every roll is judged by a balance of magnet and friction forces)

  lattice_sim --n 1000                        block of about 1000 modules -> U shape
  lattice_sim --n 1000 --view                 the same, and watch it: the viewer opens in the browser
  lattice_sim --rows 4 --cols 5 --shape line  20 modules: a block becomes a line
  lattice_sim --n 1000000 --out big           a million modules
  lattice_sim --check lattice                 check the files of an earlier run again
  python tools/view.py lattice                pictures of a run
  python tools/movie.py --n 1000              a movie with a close-up (runs lattice_sim itself)

start shape   --n N | --rows R --cols C       block (default --n 1000, proportions 4 : 5)
              --blob                          a roundish cluster of --n modules with a ragged edge instead (--seed S for
                                              another one, --ragged 0.9: how ragged, in module diameters)
              --start-file F                  sites from a file, one "q r" per line
              --start-art F                   a drawing: every # is a module, the last line is the bottom row
random groups --random-groups K              K small random groups that all become one U: chains (straight and bent) and
                                              lumps of about 10 modules, joined into one loose net around the place of
                                              the U (each group hangs on to another with one module: a module can only
                                              roll on other modules). The modules walk along the chains into the U. The
                                              run goes on from where the modules really are (--carry yes), so the chains
                                              bend under the modules that walk over them
              --group-size 10 --chain-share 0.6 --seed 1     modules per group, share of chains among the groups, and
                                              the number the random choices start from (the same number, the same net)
several groups --groups K                    K separate groups on the floor with about --n modules together: blocks of
                                              different sizes, each turning into a shape of its own (U, rectangle, a line
                                              for the smallest). A module only rolls on other modules, so the groups do
                                              not exchange modules; they work at the same time
              --groups u:300,rect:200,line:24 the groups as listed: shape:modules, or shape:modules:ROWSxCOLS for the block
target shape  --shape u|u-side|line|rect      (default u)
              --shape u-side                  the U on its side (open to the right): its arms run along the rows of the
                                              lattice, so their sides are smooth, and with the default block the opening
                                              is carved out from its open end
              --fit                           slide the target over the start shape so that as many of its places as
                                              possible are occupied already (use it with --blob or a start of your own)
two stages    --gather                        (with --carry adapt) first the modules only gather into ONE LUMP, which need
                                              not be a neat one: around the module at the densest place of the start
                                              shape a round region is filled, anywhere the modules can get to (a place
                                              that cannot be filled stays empty). The region starts two steps wide and is
                                              let out a ring at a time whenever nothing more can be done, so the lump
                                              grows solid from its middle. Then the lump becomes the target shape, which
                                              is slid onto the lump as it stands by then. For starts that are not
                                              compact: --random-groups 10 --gather (works up to about 100 modules; with
                                              300 the lump forms but the shape made out of it is not completed)
              --gather-room 1.3               the region ends with this many times as many places as there are modules
              --gather-step 1                 rings the region is let out by each time (0: the whole region at once)
              --gather-pull 4                 how strongly places near the middle are filled first (0: the places
                                              nearest to the modules still outside first)
              --gather-only                   stop when the lump is made
              --travel                        (with --gather and --target-file) the lump, once made, WALKS to where the
                                              target shape is given, and makes it there (without: the shape is slid onto
                                              the lump where it lies). The region of the lump is shifted a little towards
                                              the middle of the shape, the modules it leaves behind roll round the lump
                                              to the front, and so on. For many small lumps that each go to their own
                                              piece of a shape: tools/lumps.py (README, "Many groups at once")
              --travel-step 2                 lattice steps the region is shifted at a time
              --travel-legs                   the region is only shifted along the rows of the lattice (two straight legs
                                              in place of the direct line): fewer modules are left behind at each step
              --via q,r                       it goes to this site first, and from there to its place
              --regather 8                    a lump that comes apart on the way is gathered again where its modules
                                              are, at most this many times (--regather-at tail: around the modules
                                              that were left behind instead of around them all; no better)
              --travel-in 0.67                the region goes on when this share of the modules stands in it
              --resync yes|no|contact         (with --carry adapt, default yes) before every plan each standing module
                                              is put on the lattice site nearest to where it really stands. contact:
                                              on the site next to the module it lies against, in the direction it
                                              really lies from that one (for two stiff parts that stand on different
                                              lattices, such as a lump that has come to lie against a wall)
              --tighten K                     (with --gather, default 0) when the lump is made, K times every module, ring
                                              by ring from the middle outwards, turns its magnet to the neighbour nearer
                                              the middle that it stands furthest from: the pull closes the gap
              --roll-end touch                (with --carry adapt; the default is contact) everything goes by real
                                              contact: a roll ends against the first module the rolling one comes to
                                              lie against, at whatever angle; when the module the lattice has it
                                              rolling around is out of reach it rolls around the one it really lies
                                              against; and a module whose roll ended somewhere else than planned walks
                                              on that way, step by step, towards where it was going (--walk no: it does
                                              not; --walk-steps 60, --walk-patience 6: at most so many steps, and it
                                              stops after so many that brought it no nearer)
              --rank a,b,c                    which free place is filled next, as learnt (tools/tune.py learn): a place
                                              scores a per neighbour while gathering, b per neighbour and c per step
                                              from the middle while the shape is made. 0,0,0: the order set by hand
              --leave-out | --cover-out | --patch-out | --thaw K | --still "q,r;q,r"
                                              experiments with the modules that did not get into the lump:
                                              they take no part in the second stage; the shape is slid
                                              over them; they and the sites around them become part of the target;
                                              modules that failed too often get K clean sheets; the modules on the
                                              given sites never move
              --fresh-bonds | --skip-layers | --snap-lump     experiments with the second stage:
                                              who holds whom is chosen anew for it; a layer of the target that cannot be
                                              filled does not keep the next waiting; the finished lump is put exactly on
                                              the lattice (no robot can do that: it only shows what looseness costs)
              --u-width W --u-thick T         outer width and wall thickness of the U
              --u-corners open|plain          open (the default with --surface-force): both arms meet the base in a corner
                                              of 120 degrees, where a module lies against three others; plain: on one
                                              side it is 60 degrees and a module lies against four (it cannot get out
                                              of there with magnets in the shells, so nothing goes up that arm)
                                              (default: as wide as the block, walls a quarter of it)
              --rect-width W                  width of the rectangle for --shape rect
              --target-file F | --target-art F   must have as many sites as there are modules
algorithm     --algorithm NAME                (default surface; --list shows all)
              --max-movers K                  at most K modules in transit at once
                                              (default 0 = automatic: sqrt(N) / 2, at least 3; -1 = no cap)
timing        --t-roll 1  --t-stroke 20  --t-repoint 1         seconds (example values)
forces        --forces plan|check|no|auto     the two forces of the model, judged roll by roll without integrating motion:
                                              magnets between neighbours and friction on the floor (see README).
                                              plan: only rolls whose pivot is held well enough are planned, and the
                                              finished plan is judged; check: the plan is only judged; auto (default):
                                              plan up to 50000 modules, otherwise no
              --min-support X                 support factor a roll must have (default 1.5; 1 = the pivot just holds)
              --mass KG --mu-floor M --mu-shell M --magnet-force N --hold-torque NM --module-radius M
                                              the robot (defaults: example values, 0.5 kg, 0.35, 0.45, 65 N, 1.25 N m, 0.04 m)
              --surface-force N               (experiment, default 0 = off) weak magnets in every shell: any two modules
                                              that touch pull at each other with N newtons, whichever way they are
                                              turned. With it the modules that stand have their own magnet drawn in
                                              (--standing-magnets out: each still holds one neighbour) and only the
                                              module that rolls puts its magnet out. When N is large no module that
                                              lies against two others can roll away (README, "Weak magnets in the shells")
              --leave-most K                  a module only rolls if that takes it away from at most K of the modules it
                                              lies against beside its pivot. With --surface-force it is worked out from
                                              the forces (when it comes out as 1, no module gets out of an inside corner)
              --standing-shells hold          an assumption, not physics: the shell of a module that stands never turns
              --starts auto                   (with --surface-force) only rolls that can start are planned: the eight ways
                                              in which modules can lie against the rolling one are each simulated once
                                              with the forces of this run (any: every start is planned)
              --start-margin 1.1              ... with the pull between shells this much stronger, as a reserve
              --keep-free no                  (with --surface-force) a place may be filled even if that leaves a module
                                              that still has to go with no roll it can start with
              --park no                       (with --surface-force) nobody is sent into a corner to wait. By default: when
                                              nobody can go on because the way leads through a corner of 60 degrees (a
                                              module lies against four others there and does not get out), one module
                                              rolls into that corner and stays; the next ones pass over it. It goes on
                                              when the modules that made the corner have gone
              --fit-open 100                  (with --surface-force and --gather) the second shape is put where its
                                              openings lie outside the lump: a module in an opening counts this much
                                              against a placement (0: wherever most places are occupied already)
              --no-contacts                   neighbours that only touch do not push on each other
              --roller-friction K             the module that rolls stands K times stickier on the floor than the others
                                              (default 1; the support factor is the K at which something gives way)
motion        --slides yes|no|auto            what really happens around a weak pivot: the rolling module and the modules
                                              near it are put on the floor as rigid bodies and the roll is integrated in
                                              small time steps (as a physics engine does for everything, here only for these few
                                              and only for that second). auto (default): whenever the forces are judged
              --slide-below X                 simulate the rolls with a support factor below X (default 2.5)
              --slip-mm D                     a module that ends more than D mm from its place counts as pushed away (default 2)
              --carry yes|stop|no|adapt|auto  yes: the run goes on from where the modules really are. A module that was
                                              pushed away stays there, the module that rolls on it ends where that leads,
                                              and every later motion near it starts from there. A module whose roll ends
                                              more than 15 degrees short of its site, or that has no pivot to hold on to,
                                              gives up and stays where it is; the others go on, and what needed that module
                                              in its place fails in its turn. stop: the whole run stops at the first such
                                              module. no: every motion starts from the lattice
                                              and the modules are back on it afterwards. auto (default): yes up to 300
                                              modules in one group, otherwise no (a thousand modules take minutes)
              --carry adapt                   the run is allowed to go wrong, and goes on. Nothing is tied to the lattice
                                              sites: a roll ends where the module comes to lie against the modules that
                                              really stand there. When a roll does not get its module to the next site,
                                              the others stop where they are, that module takes hold again where it really
                                              stands, and the rest of the run is planned again from there. What counts at
                                              the end is how many modules stand in the target and how far the shape is off
              --tries 4                       with --carry adapt: a module that fails this often stays where it has got to
              --lock yes|no                   with --carry adapt: the standing modules choose which neighbour their one
                                              magnet holds by the traffic that is coming (default yes). A module that
                                              rolls around another drags it back along its own way; a corner module that
                                              holds the neighbour the roller comes FROM is dragged out by millimetres a
                                              passage, one that holds the neighbour the roller goes TO hardly at all
              --peel to-the-rest|outside-in|root   with --carry adapt: the order in which the modules that have to leave
                                              are taken. to-the-rest (default): from the far side towards the part that
                                              stays, so that what is left lies against that part to the end and never
                                              hangs there as a loose chain; outside-in: from the open surface inwards;
                                              root: towards one module (the rule of the plain plans)
              --keep-bans                     with --carry adapt: a roll that failed once is never tried again. Default:
                                              when nobody can go on any more, such rolls are allowed again (as long as
                                              modules have arrived since the last time)
              --pockets allow|avoid|last      a module wedged between its pivot and the module opposite often cannot
                                              start to roll. allow (default): such starts are planned and tried; avoid:
                                              never; last (--carry adapt): only when nothing else can go, one module at
                                              a time
              --halt-on-failure               with --carry adapt: when a roll fails everybody on the way stops where he
                                              is (default: the modules on their way finish their moves first)
              --roll-end contact|site         where a rolling motion ends: against the modules that really stand there
                                              (default with --carry adapt) or in the direction of the lattice site (default
                                              otherwise; this is what was compared with a rigid-body physics engine)
              --balance 0                     the planner prefers routes that push a standing module the other way to routes
                                              that push it the same way again; the number is what one more push the same
                                              way costs, in rolls (0 = off; in the runs tried it changed little)
              --real-out FILE                 with --carry: where every module is at the end, as a table (mm)
              --touch-new                     (with --roll-end touch) a roll does not end against a module the rolling one
                                              lay against already when it set out, only against the next one it comes to
              --foreign-shuts F               (with --foreign-file, default 0.7) a free site is shut when a module of
                                              another group stands nearer to it than F diameters; with less, a module
                                              can be sent to a site such a module partly stands on: it rolls until that
                                              module stops it
              --time-limit T                  with --carry adapt: no new plan is made later than this (e.g. 8h) on the
                                              robots; the run ends as it stands (not while a lump gathers or walks)
              --real-trace FILE               with --carry adapt: where every module really stands before every plan
                                              (t_s,module,x_mm,y_mm,q,r), to see when something was pushed away
              --foreign-file FILE             with --carry adapt: modules of another group that are in place already, one
                                              per line "q r x_mm y_mm" (the site it counts as standing on, and where it
                                              really stands; without x y: on the site). They are added to the start. The
                                              run does not move them, roll around them, hold on to them or count them:
                                              they are in the way, and their shells pull (tools/lumps.py: the pieces
                                              next to the one this group makes)
              --start-real FILE               with --carry adapt: where modules of the start shape really stand when that
                                              is not exactly on their sites (a run before this one left them there). One
                                              per line: q r x_mm y_mm. They are modules like every other; this is how a
                                              run goes on from the --real-out of another one
              --end-out FILE                  with --carry adapt: the lattice site of every module at the end, and the
                                              sites of the shape as it was placed (to see where a run stopped)
              --windup keep|release           with --carry: a module that was pushed stays with its servo turned a little
                                              against the load. release (default): that load is gone by the next motion,
                                              as it is in a full physics run; keep: it stays, and the next pushes are half
watch         --view                          write PREFIX_view.html, a page with the whole run in it, and open it:
                                              drag to move, wheel to zoom, play, pause, any speed, click a module
              --no-open                       write the page but do not open the browser
output        --out PREFIX                    (default lattice)
              --frames F                      picture frames to record for the pictures (default 160; 0 = none)
              --frames-from T --frames-to T   record the frames only for this part of the run, e.g. 2h .. 3h
                                              (a number with s, min, h or d; default: the whole run)
              --steps yes|no|auto             write every roll and magnet switch (auto: up to 5000 modules)
              --verify yes|no|auto            replay the plan in the simulator and test every rule
                                              (auto: up to 50000 modules)
              --quiet
other         --list                          the available algorithms
              --check PREFIX                  read PREFIX_start.csv, _target.txt, _moves.csv, _steps.csv
                                              (from this program or any other) and test every rule;
                                              the forces are judged as well (--forces no: not)
)";

static std::string human(double s) {
    std::ostringstream o;
    o << std::fixed << std::setprecision(1);
    if (s < 120) o << s << " s";
    else if (s < 7200) o << s / 60 << " min";
    else if (s < 172800) o << s / 3600 << " h";
    else if (s < 2 * 365 * 86400.0) o << s / 86400 << " days";
    else o << s / 86400 / 365 << " years";
    return o.str();
}

// "90", "90s", "15min", "2.5h", "3d" -> seconds
static double parse_time(const std::string& v) {
    size_t used = 0;
    double x = std::stod(v, &used);
    std::string unit = v.substr(used);
    if (unit.empty() || unit == "s") return x;
    if (unit == "min" || unit == "m") return x * 60;
    if (unit == "h") return x * 3600;
    if (unit == "d") return x * 86400;
    throw std::runtime_error("cannot read the time " + v + " (use s, min, h or d)");
}

static std::string base_name(const std::string& path) {
    size_t p = path.find_last_of("/\\");
    return p == std::string::npos ? path : path.substr(p + 1);
}

static double seconds_since(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

// What the force model found for the rolls of one run.
static void report_forces(const ForceModel& fm, const Physics& ph, const ForceStats& fs, const Grid& G, double min_support) {
    std::cout << std::fixed << "forces (magnets between neighbours, friction on the floor; no motion is integrated):\n"
              << "  a bond passes on a turning moment of at most " << std::setprecision(2) << fm.hinge_torque() << " N m (the servo holds "
              << ph.hold_torque << ", the magnet keeps its frame pointed with " << fm.align_torque() << ")\n"
              << "  rolling one module needs " << fm.servo_need() << " N m of that; " << std::setprecision(1);
    if (fm.grip() >= 1.0) std::cout << "its magnet grips " << fm.grip() << " times harder than needed\n";
    else std::cout << "its magnet gives only " << fm.grip() << " of the grip needed\n";
    if (fm.grip() < 1.0)
        std::cout << "  WARNING: the magnet is too weak for any roll: the shell of the rolling module would slip on its pivot\n";
    if (fm.servo_need() > fm.hinge_torque())
        std::cout << "  WARNING: no roll is possible: dragging a module over the floor needs more turning moment than its own bond passes on\n";
    std::cout << "  can the structure hold the pivot? support factor of the " << fs.rolls << " rolls: lowest " << std::setprecision(2) << fs.lowest
              << " (module " << fs.lowest_mod << " around (" << G.q(fs.lowest_pivot) << "," << G.r(fs.lowest_pivot) << ") at " << human(fs.lowest_t)
              << "; there " << limit_text(fs.lowest_limits) << " first)\n";
    if (fs.weak == 0) std::cout << "  every roll has at least the required " << min_support << "\n";
    else
        std::cout << "  " << fs.weak << " rolls are below the required " << min_support
                  << (fs.failing ? ", " + std::to_string(fs.failing) + " of them below 1: there something gives way (how far, the motion below says)" : "") << "\n";
    std::cout << "  (" << fm.solved << " different surroundings computed, " << fm.looked_up << " looked up)\n";
}

// What the motion model found: where the modules around a pivot really get pushed.
static void report_slides(const SlideModel& sm, const SlideStats& ss, const Grid& G, double below) {
    const double tol = sm.options().tolerance * 1000;
    std::cout << std::fixed << "motion (the modules around a weak pivot on the floor, integrated for the second or so of the roll):\n"
              << "  " << ss.motions << " rolling motions with a support factor below " << std::setprecision(1) << below << " were simulated ("
              << sm.solved << " different surroundings)\n";
    if (ss.motions == 0) return;
    if (ss.not_held == 0) {
        std::cout << "  in all of them the standing modules end within " << tol << " mm of their place and the rolling module on its site"
                  << " (largest: " << std::setprecision(2) << ss.largest * 1000 << " mm)\n";
        return;
    }
    std::cout << "  in " << ss.pushed << " of them a standing module ends more than " << tol << " mm from its place (largest: " << ss.largest * 1000
              << " mm, module " << ss.largest_mod << " around (" << G.q(ss.largest_pivot) << "," << G.r(ss.largest_pivot) << ") at "
              << human(ss.largest_t) << ")\n";
    if (ss.failed) std::cout << "  in " << ss.failed << " the rolling module does not get to its site\n";
    std::cout << "  first: module " << ss.first_mod << " around (" << G.q(ss.first_pivot) << "," << G.r(ss.first_pivot) << ") at " << human(ss.first_t)
              << ": a standing module is pushed " << ss.first_push * 1000 << " mm, the rolling module ends " << ss.first_miss * 1000
              << " mm from its site\n"
              << "  the run goes on from the lattice all the same: what a push does to the steps after it is not followed (--carry yes does)\n";
}

// The same when the run went on from where the modules really are.
static void report_real(const SlideModel& sm, const SlideStats& ss, const RealStats& rs, const Grid& G, int modules) {
    const double tol = sm.options().tolerance * 1000;
    std::cout << std::fixed << "motion (the run goes on from where the modules really are; a module that was pushed stays where it is):\n"
              << "  " << ss.motions << " rolling motions were simulated with the modules around them, and " << ss.rests
              << " times a magnet that had just taken hold pulled its modules together\n";
    if (ss.motions) {
        std::cout << "  in " << ss.pushed << " of them a standing module was pushed more than " << std::setprecision(1) << tol << " mm further (largest: "
                  << std::setprecision(2) << ss.largest * 1000 << " mm";
        if (ss.largest_mod >= 0)
            std::cout << ", module " << ss.largest_mod << " around (" << G.q(ss.largest_pivot) << "," << G.r(ss.largest_pivot) << ") at " << human(ss.largest_t);
        std::cout << ")\n";
    }
    auto first = [&]() {
        std::cout << "module " << rs.halt_mod << " around (" << G.q(rs.halt_pivot) << "," << G.r(rs.halt_pivot) << ") at " << human(rs.halt_t) << " "
                  << (rs.halt_off_pivot ? "has no pivot to hold on to" : "does not get to its site") << ", " << std::setprecision(0)
                  << std::fabs(rs.halt_short) * 180 / 3.14159265358979 << " degrees short"
                  << (rs.halt_pocket ? " (it starts in a pocket, wedged between its pivot and the module straight opposite)" : "");
    };
    if (rs.halted) {
        std::cout << "  THE RUN STOPS: ";
        first();
        std::cout << ".\n    A real run ends here; the steps after it are only checked against the rules of the\n"
                  << "    lattice. --carry yes lets that module give up and the others go on; --carry no keeps every motion on the lattice\n";
    } else if (rs.stuck) {
        std::cout << "  " << rs.stuck << " of " << modules << " modules GAVE UP on the way and stay where they are (a roll ended more than 15 degrees short, or without a pivot):\n"
                  << "    " << rs.stuck_pocket << " wedged in a pocket at their start, " << rs.stuck_no_pivot << " because the module they were to roll around was not there, "
                  << rs.stuck - rs.stuck_pocket - rs.stuck_no_pivot << " otherwise; the first: ";
        first();
        std::cout << "\n    (a real run stops at the first of them: --carry stop)\n";
    }
    const int rest = modules - (int)rs.stuck - (rs.halted ? 1 : 0);
    std::cout << "  " << (rs.halted ? "at that moment " : "at the end ") << rs.off << " of the " << (rs.stuck || rs.halted ? "other " : "") << rest << " modules are more than "
              << std::setprecision(1) << tol << " mm from their lattice site: on average " << std::setprecision(2) << rs.mean * 1000 << " mm, at most "
              << rs.largest * 1000 << " mm";
    if (rs.largest_mod >= 0) std::cout << " (module " << rs.largest_mod << ")";
    std::cout << "\n";
}

static void write_real(const std::string& file, const Plan& plan, const CheckResult& chk, double pitch) {
    std::ofstream f(file);
    if (!f) throw std::runtime_error("cannot write " + file);
    f << "module,x_mm,y_mm,lattice_x_mm,lattice_y_mm,off_mm,gave_up\n" << std::fixed << std::setprecision(3);
    std::vector<int32_t> site = plan.start_site;
    for (const Move& mv : plan.moves) site[mv.mod] = mv.dst;
    const Grid& G = plan.grid;
    for (size_t m = 0; m < chk.real_x.size(); m++) {
        const double lx = pitch * (G.q(site[m]) + 0.5 * G.r(site[m])), ly = pitch * std::sqrt(3.0) / 2 * G.r(site[m]);
        f << m << "," << chk.real_x[m] * 1000 << "," << chk.real_y[m] * 1000 << "," << lx * 1000 << "," << ly * 1000 << ","
          << std::hypot(chk.real_x[m] - lx, chk.real_y[m] - ly) * 1000 << "," << (chk.real_stuck[m] ? 1 : 0) << "\n";
    }
}

// what a run that was allowed to go wrong came to (see adaptive.hpp)
static void loose_line(const AdaptiveStats& a, const char* indent) {
    if (a.loose_pairs > 0)
        std::cout << indent << "the lump stood loose: of " << a.loose_pairs << " pairs of neighbours " << a.loose_before << " stood more than 2 mm apart (" << a.loose_before6
                  << " more than 6 mm); " << a.tightened << " times a module turned its magnet towards the middle to pull it tight: then " << a.loose_after
                  << " pairs stood more than 2 mm apart (" << a.loose_after6 << " more than 6 mm)\n";
}

static void report_adaptive(const AdaptiveStats& a, const CheckResult& chk, const SlideModel& sm, int tries, int n, double seconds, double planned_time, bool lump_only) {
    std::cout << "carried out from where the modules really are, planning again whenever a roll fails (" << std::fixed << std::setprecision(1) << seconds << " s):\n";
    std::cout << "  " << chk.slides.motions << " rolling motions were simulated; " << a.failed << " of them did not get the module to its next site"
              << (a.first_fail_t >= 0 ? " (the first after " + human(a.first_fail_t) + ")" : "") << "\n";
    std::cout << "  after each of those the rest was planned again: " << a.plans << " plans in all (" << std::setprecision(2) << a.planning_s << " s of planning)\n";
    std::cout << "  " << a.reseated << " times the module took hold again where it stood and went on"
              << (a.moved_site ? " (" + std::to_string(a.moved_site) + " times on another site than the plan had it on)" : "") << "; " << a.stopped
              << " modules failed " << tries << " times and stay where they got to, " << a.lost << " could not take hold of anything and stand loose\n";
    if (a.resyncs) std::cout << "  " << a.resyncs << " times the lattice was read again from where the modules really stood: " << a.resynced << " changes of site\n";
    if (a.amnesties) std::cout << "  " << a.amnesties << " times nobody could go on while rolls were barred because they had failed once: they were allowed again\n";
    if (a.squeezed) std::cout << "  " << a.squeezed << " times one module was let out of a wedged place because nothing else could go (" << a.squeezed_ok << " got out)\n";
    if (a.locks) std::cout << "  " << a.locks << " times a standing module turned its magnet to the neighbour that locks it (so that it cannot swing around the one it holds); "
                           << a.double_locks << " of those to hold a corner module that one magnet cannot lock\n";
    if (a.rebonds) std::cout << "  " << a.rebonds << " magnets of standing modules were turned to another neighbour for a new plan (" << human(a.pauses) << " of pauses)\n";
    if (a.gathered) {
        std::cout << "  FIRST THE LUMP: after " << human(a.gather_t) << " " << a.gather_in << " of " << n << " modules stand in the region (" << a.gather_move
                  << " stood outside it at the start, " << a.gather_out << " still do); " << a.gather_failed << " rolls failed on the way, " << a.gather_plans << " plans\n";
        std::cout << "    it ended there because: " << a.gather_ended << "\n";
        loose_line(a, "    ");
        std::cout << "    the modules were then on average " << std::setprecision(1) << a.gather_mean * 1000 << " mm from where the lattice has them, at most " << a.gather_largest * 1000 << " mm\n";
        std::cout << "  THEN THE SHAPE, slid onto the lump by (" << a.fit_dq << ", " << a.fit_dr << "): " << a.fit_both << " of its " << a.target << " places were occupied already\n";
    }
    std::cout << "  it ended after " << human(chk.makespan) << " (the plan on the lattice: " << human(planned_time) << "): " << a.ended << "\n";
    if (!a.detail.empty()) std::cout << a.detail;
    if (lump_only) {
        std::cout << "  THE LUMP: " << a.in_target << " of " << n << " modules stand in the region; " << a.standing_outside << " are part of the structure outside it, " << a.lost << " stand loose\n";
        loose_line(a, "  ");
    }
    else
        std::cout << "  THE SHAPE: " << a.in_target << " of " << a.target << " places of the target are filled; " << a.standing_outside
                  << " modules are part of the structure elsewhere, " << a.lost << " stand loose\n";
    std::cout << "  the " << n - a.lost << " modules of the structure are on average " << std::setprecision(1) << chk.real.mean * 1000 << " mm from where the lattice has them, at most "
              << chk.real.largest * 1000 << " mm (" << std::setprecision(2) << chk.real.largest / (2 * sm.physics().radius) << " module diameters)\n";
}

static int carry_mode(const std::string& carry, bool slides, size_t modules, size_t groups = 1) {
    if (carry != "yes" && carry != "stop" && carry != "no" && carry != "auto" && carry != "adapt")
        throw std::runtime_error("--carry must be adapt, yes, stop, no or auto");
    if ((carry == "yes" || carry == "stop" || carry == "adapt") && !slides) throw std::runtime_error("--carry needs the motion model (the forces, and --slides not no)");
    if (carry == "adapt" && groups > 1) throw std::runtime_error("--carry adapt works on one structure, not with --groups");
    if (!slides || carry == "no") return 0;
    if (carry == "auto") return modules <= 300 && groups <= 1 ? 1 : 0;
    return carry == "adapt" ? 3 : carry == "stop" ? 2 : 1;
}

int main(int argc, char** argv) {
    int n = 1000, rows = 0, cols = 0, uw = 0, ut = 0, rw = 0, frames = 160;
    double frames_from = 0.0, frames_to = -1.0, time_limit = 0.0, foreign_shuts = 0.7;
    bool view = false, no_open = false, roll_end_given = false;
    int adapt_tries = 4;
    bool adapt_lock = true;             // adaptive: standing modules turn their magnets so that they cannot swing (AdaptiveOptions::lock)
    std::string pockets;                // as given (empty: not given)
    bool blob = false, fit = false;     // the start is a roundish cluster; the target is slid onto the start
    std::string fit_note;
    bool gather = false, gather_only = false;   // two stages: first one lump (not a neat one), then the target shape
    double gather_room = 1.3, gather_pull = 4.0;
    std::vector<QR> then_shape;                 // the target shape of the second stage, not placed yet
    int centre_q = 0, centre_r = 0, gather_radius = 1, gather_step = 1;     // the region of the lump: this many steps around a module
    int tighten = 0;                            // times the finished lump is pulled tight
    std::vector<QR> still;                      // (an experiment) the modules on these sites never move
    std::vector<QR> foreign;                    // --foreign-file: modules of other groups, and where they really stand (m)
    std::vector<double> foreign_x, foreign_y;
    std::vector<QR> real_at;                    // --start-real: modules of the start shape that stand off their sites (m)
    std::vector<double> real_x, real_y;
    int walk = -1, walk_steps = 60, walk_patience = 6;      // walking on by real contact (-1: yes with --roll-end touch)
    bool fit_ot = false;                        // the second shape goes where the transport to it is cheapest
    bool crawl = false;                         // several small lumps that move in
    int crawl_span = 7, crawl_step = 2;
    int leave_most = -2;        // (-2: not given)
    std::string starts = "auto";    // with shell magnets: only the starts of a roll that the physics says are possible | any
    double start_margin = 1.1;
    int keep_free = -1;             // -1: with shell magnets; 0 never; 1 always
    double fit_open = -1;           // -1: with shell magnets 100, else 0
    bool travel = false, via = false, travel_legs = false;
    double travel_in = 2.0 / 3;
    int regather = 8;
    bool regather_at_tail = false;
    int travel_step = 2, via_q = 0, via_r = 0;
    double rank_w[3] = {0, 0, 0};               // the learnt order of the free places (RunOptions::rank)
    bool patch_out = false;                     // stragglers and the sites around them become part of the target
    int thaw = 0;                               // clean sheets for the modules that failed too often
    bool cover_out = false;                     // the second shape is slid over the stragglers
    bool leave_out = false;                     // stragglers outside the lump take no part in the second stage
    bool snap_lump = false;                     // (an experiment) the finished lump is put exactly on the lattice
    bool fresh_bonds = false;                   // the second stage chooses who holds whom anew
    bool skip_levels = false;                   // planning again, a layer that cannot be filled further does not keep the next waiting
    bool no_amnesty = false, adapt_resync = true, resync_contact = false;
    std::string peel = "to-the-rest";
    double ragged = 0.9;
    bool adapt_halt = false;            // adaptive: when a roll fails everybody on the way stops where he is (the first version)
    double balance = 0.0;               // what one more push the same way costs when a route is chosen (0: off)
    std::string view_template;
    std::string groups;
    int random_groups = 0, group_size = 10;
    double chain_share = 0.6;
    long seed = 1;
    std::string shape = "u", start_file, target_file, start_art, target_art, out = "lattice", algo = "surface", steps = "auto", verify = "auto", check;
    bool quiet = false, timing_given = false, loose_check = false;
    Params pr;
    Physics ph;
    std::string force_eval, slide_eval, slide_dump, forces = "auto", slides = "auto", carry = "auto", real_out, real_trace, end_out, foreign_file, start_real;
    int park = -1;                              // --park no: nobody is sent into a corner to wait
    int u_corners = -1;                         // 1: both inner corners of the U are 120 degrees (make_u); -1: with shell magnets
    double slide_below = 2.5;
    bool slide_below_given = false, lock_given = false;
    SlideOptions so;
    double min_support = 1.5;
    try {
        for (int i = 1; i < argc; i++) {
            std::string a = argv[i];
            auto val = [&]() -> std::string {
                if (i + 1 >= argc) throw std::runtime_error("missing value after " + a);
                return argv[++i];
            };
            if (a == "-h" || a == "--help") { std::cout << USAGE; return 0; }
            else if (a == "--list") {
                for (const AlgorithmInfo& ai : algorithms()) std::cout << ai.name << "\n    " << ai.text << "\n";
                return 0;
            }
            else if (a == "--n") n = std::stoi(val());
            else if (a == "--rows") rows = std::stoi(val());
            else if (a == "--cols") cols = std::stoi(val());
            else if (a == "--shape") shape = val();
            else if (a == "--groups") groups = val();
            else if (a == "--random-groups") random_groups = std::stoi(val());
            else if (a == "--group-size") group_size = std::stoi(val());
            else if (a == "--chain-share") chain_share = std::stod(val());
            else if (a == "--seed") seed = std::stol(val());
            else if (a == "--u-width") uw = std::stoi(val());
            else if (a == "--u-thick") ut = std::stoi(val());
            else if (a == "--rect-width") rw = std::stoi(val());
            else if (a == "--start-file") start_file = val();
            else if (a == "--target-file") target_file = val();
            else if (a == "--start-art") start_art = val();
            else if (a == "--blob") blob = true;
            else if (a == "--ragged") ragged = std::stod(val());
            else if (a == "--fit") fit = true;
            else if (a == "--gather") gather = true;
            else if (a == "--gather-only") gather = gather_only = true;
            else if (a == "--gather-room") gather_room = std::stod(val());
            else if (a == "--gather-step") gather_step = std::max(0, std::stoi(val()));
            else if (a == "--gather-pull") gather_pull = std::stod(val());
            else if (a == "--tighten") tighten = std::max(0, std::stoi(val()));
            else if (a == "--snap-lump") snap_lump = true;
            else if (a == "--leave-out") leave_out = true;
            else if (a == "--cover-out") cover_out = true;
            else if (a == "--patch-out") patch_out = true;
            else if (a == "--crawl") crawl = true;
            else if (a == "--fit-ot") fit_ot = true;
            else if (a == "--crawl-span") crawl_span = std::max(2, std::stoi(val()));
            else if (a == "--crawl-step") crawl_step = std::max(1, std::stoi(val()));
            else if (a == "--travel") travel = true;
            else if (a == "--travel-step") travel_step = std::max(1, std::stoi(val()));
            else if (a == "--travel-legs") travel_legs = true;
            else if (a == "--regather") regather = std::max(0, std::stoi(val()));
            else if (a == "--regather-at") { const std::string w = val(); regather_at_tail = w == "tail"; }    // all | tail
            else if (a == "--travel-in") travel_in = std::min(1.0, std::max(0.0, std::stod(val())));
            else if (a == "--via") {
                const std::string w = val();
                const size_t c = w.find(',');
                if (c == std::string::npos) throw std::runtime_error("--via q,r");
                via = true, via_q = std::stoi(w.substr(0, c)), via_r = std::stoi(w.substr(c + 1));
            }
            else if (a == "--rank") {                   // "a,b,c": the learnt order of the free places
                std::string v = val();
                for (char& c : v) if (c == ',') c = ' ';
                std::istringstream is(v);
                is >> rank_w[0] >> rank_w[1] >> rank_w[2];
            }
            else if (a == "--walk") { const std::string w = val(); walk = w == "yes" ? 1 : 0; }
            else if (a == "--walk-steps") walk_steps = std::max(1, std::stoi(val()));
            else if (a == "--walk-patience") walk_patience = std::max(1, std::stoi(val()));
            else if (a == "--thaw") thaw = std::max(0, std::stoi(val()));
            else if (a == "--still") {                  // "q,r;q,r;..." : the modules on these sites never move
                std::string v = val();
                for (char& c : v) if (c == ',' || c == ';') c = ' ';
                std::istringstream is(v);
                int q, r;
                while (is >> q >> r) still.push_back(QR{q, r});
            }
            else if (a == "--fresh-bonds") fresh_bonds = true;
            else if (a == "--touch-new") so.touch_new = true;
            else if (a == "--skip-layers") skip_levels = true;
            else if (a == "--strict-layers") skip_levels = false;
            else if (a == "--keep-bans") no_amnesty = true;
            else if (a == "--resync") {
                const std::string w = val();
                if (w != "yes" && w != "no" && w != "contact") throw std::runtime_error("--resync must be yes, no or contact");
                adapt_resync = w != "no", resync_contact = w == "contact";
            }
            else if (a == "--peel") {
                peel = val();
                if (peel != "outside-in" && peel != "root" && peel != "to-the-rest") throw std::runtime_error("--peel must be to-the-rest, outside-in or root");
            }
            else if (a == "--target-art") target_art = val();
            else if (a == "--algorithm" || a == "--planner") algo = val();
            else if (a == "--max-movers") pr.max_movers = std::stoi(val());
            else if (a == "--pockets") {
                std::string w = val();
                if (w != "allow" && w != "avoid" && w != "last") throw std::runtime_error("--pockets must be allow, avoid or last");
                pr.open_rolls = w == "avoid", pockets = w;
            }
            else if (a == "--t-roll") pr.t_roll = std::stod(val()), timing_given = true;
            else if (a == "--t-stroke") pr.t_stroke = std::stod(val()), timing_given = true;
            else if (a == "--t-repoint") pr.t_repoint = std::stod(val()), timing_given = true;
            else if (a == "--out") out = val();
            else if (a == "--frames") frames = std::stoi(val());
            else if (a == "--frames-from") frames_from = parse_time(val());
            else if (a == "--frames-to") frames_to = parse_time(val());
            else if (a == "--steps") steps = val();
            else if (a == "--verify") verify = val();
            else if (a == "--check") check = val();
            else if (a == "--quiet") quiet = true;
            else if (a == "--view") view = true;
            else if (a == "--no-open") no_open = true;
            else if (a == "--view-template") view_template = val(), view = true;
            else if (a == "--mass") ph.mass = std::stod(val());
            else if (a == "--mu-floor") ph.mu_floor = std::stod(val());
            else if (a == "--mu-shell") ph.mu_shell = std::stod(val());
            else if (a == "--magnet-force") ph.magnet_force = std::stod(val());
            else if (a == "--hold-torque") ph.hold_torque = std::stod(val());
            else if (a == "--module-radius") ph.radius = std::stod(val());
            else if (a == "--no-contacts") ph.contacts = false;
            else if (a == "--roller-friction") ph.roller_friction = std::stod(val());
            else if (a == "--slide-eval") slide_eval = val();
            else if (a == "--slip-mm") so.tolerance = std::stod(val()) / 1000.0;
            else if (a == "--slides") slides = val();
            else if (a == "--slide-below") slide_below = std::stod(val()), slide_below_given = true;
            else if (a == "--surface-force") so.surface = std::max(0.0, std::stod(val()));
            else if (a == "--leave-most") leave_most = std::max(-1, std::stoi(val()));
            else if (a == "--starts") starts = val();
            else if (a == "--start-margin") start_margin = std::max(0.1, std::stod(val()));
            else if (a == "--keep-free") { const std::string w = val(); keep_free = w == "no" ? 0 : 1; }
            else if (a == "--fit-open") fit_open = std::max(0.0, std::stod(val()));
            else if (a == "--standing-shells") { const std::string w = val(); so.shells_hold = w == "hold"; }   // free | hold
            else if (a == "--standing-magnets") { const std::string w = val(); so.drawn_in = w != "out"; }     // in | out
            else if (a == "--slide-dump") slide_dump = val();
            else if (a == "--carry") carry = val();
            else if (a == "--slide-radius") so.radius = std::stoi(val());
            else if (a == "--slide-dt") so.dt = std::stod(val());
            else if (a == "--roll-end") {
                const std::string w = val();
                if (w != "contact" && w != "site" && w != "touch") throw std::runtime_error("--roll-end must be touch, contact or site");
                so.by_contact = w == "contact" || w == "touch", so.touch = w == "touch", roll_end_given = true;
            } else if (a == "--tries") adapt_tries = std::max(1, std::stoi(val()));
            else if (a == "--halt-on-failure") adapt_halt = true;

            else if (a == "--lock") {
                lock_given = true;
                const std::string w = val();
                if (w != "yes" && w != "no") throw std::runtime_error("--lock must be yes or no");
                adapt_lock = w == "yes";
            }
            else if (a == "--balance") balance = std::stod(val());
            else if (a == "--windup") {
                std::string w = val();
                if (w != "keep" && w != "release") throw std::runtime_error("--windup must be keep or release");
                so.keep_windup = w == "keep";
            }
            else if (a == "--loose-check") loose_check = true;   // the plan of another planner
            else if (a == "--real-out") real_out = val();
            else if (a == "--real-trace") real_trace = val();
            else if (a == "--time-limit") time_limit = parse_time(val());
            else if (a == "--foreign-shuts") foreign_shuts = std::stod(val());
            else if (a == "--u-corners") {
                const std::string w = val();
                if (w != "open" && w != "plain") throw std::runtime_error("--u-corners: open or plain");
                u_corners = w == "open";
            }
            else if (a == "--end-out") end_out = val();
            else if (a == "--foreign-file") foreign_file = val();
            else if (a == "--start-real") start_real = val();
            else if (a == "--park") {
                const std::string w = val();
                if (w != "yes" && w != "no") throw std::runtime_error("--park: yes or no");
                park = w == "yes";
            }
            else if (a == "--roll-ramp") so.ramp = std::stod(val());
            else if (a == "--force-eval") force_eval = val();
            else if (a == "--forces") forces = val();
            else if (a == "--min-support") min_support = std::stod(val());
            else throw std::runtime_error("unknown option " + a + " (try --help)");
        }

        // ---------------------------------------------------------------- check the files of a run
        if (!check.empty()) {
            Plan plan = read_run(check);
            std::string sj = check + "_summary.json";
            if (!timing_given) {   // the timing the run was made with
                pr.t_roll = json_number(sj, "t_roll_s", pr.t_roll);
                pr.t_stroke = json_number(sj, "t_stroke_s", pr.t_stroke);
                pr.t_repoint = json_number(sj, "t_repoint_s", pr.t_repoint);
            }
            if (pr.max_movers == 0) pr.max_movers = (int)json_number(sj, "max_movers", 0);
            if (pr.max_movers < 0) pr.max_movers = 0;
            if (forces != "plan" && forces != "check" && forces != "no" && forces != "auto")
                throw std::runtime_error("--forces must be plan, check, no or auto");
            const bool with_forces = forces == "plan" || forces == "check";   // (public version: auto is no)
            if (slides != "yes" && slides != "no" && slides != "auto") throw std::runtime_error("--slides must be yes, no or auto");
            const bool with_slides = with_forces && slides != "no";
            ForceModel fm(ph);
            SlideModel sm(ph, pr.t_roll, so);
            auto c0 = std::chrono::steady_clock::now();
            const int carrying = carry_mode(carry, with_slides, plan.start_site.size());
            CheckResult chk = replay_plan(plan, pr, with_forces ? &fm : nullptr, min_support, false, with_slides ? &sm : nullptr, slide_below, carrying, loose_check);
            std::cout << plan.start_site.size() << " modules, " << plan.moves.size() << " moves, " << plan.actions.size() << " steps (" << check << "_*)\n";
            if (chk.ok)
                std::cout << "check (" << std::fixed << std::setprecision(2) << seconds_since(c0) << " s): OK - every step obeys the rules; "
                          << (plan.complete ? "the target shape is reached" : "the target shape is NOT complete") << "; at most " << chk.max_in_transit
                          << " in transit; robot time " << human(chk.makespan) << "\n";
            else std::cout << "check: NOT VALID\n    " << chk.problem << "\n";
            if (chk.ok && with_forces && chk.forces.rolls > 0) report_forces(fm, ph, chk.forces, plan.grid, min_support);
            if (chk.ok && with_slides && carrying) report_real(sm, chk.slides, chk.real, plan.grid, (int)plan.start_site.size());
            else if (chk.ok && with_slides) report_slides(sm, chk.slides, plan.grid, slide_below);
            if (chk.ok && carrying && !real_out.empty()) write_real(real_out, plan, chk, 2 * ph.radius);
            return chk.ok ? 0 : 2;
        }

        // ---------------------------------------------------------------- the problem
        Problem pb;
        std::string start_name, target_name;
        std::vector<GroupPart> parts;       // --groups: every group in its own coordinates, and where it goes on the floor
        std::vector<GroupInfo> ginfo;
        bool net = false;                   // --random-groups: one loose net of small groups, and a U for all of them
        const bool open_u = u_corners == 1 || (u_corners < 0 && so.surface > 0);
        std::string net_note;
        if (gather && carry == "auto") carry = "adapt";
        if (gather && forces == "auto") forces = "check";
        if (random_groups > 0) {
            if (!groups.empty() || !start_file.empty() || !start_art.empty() || !target_file.empty() || !target_art.empty())
                throw std::runtime_error("--random-groups makes its own shapes: leave out --groups, --start and --target");
            RandomSpec rs;
            rs.groups = random_groups, rs.size = group_size, rs.chains = chain_share, rs.seed = (uint64_t)seed;
            RandomScene sc = make_random_groups(rs);
            pb = sc.pb;
            net = true;
            start_name = std::to_string(random_groups) + " random groups";
            net_note = std::to_string(sc.straight) + " straight chains, " + std::to_string(sc.bent) + " bent chains, " + std::to_string(sc.lumps) +
                       " lumps and the group the U grows from, joined into one loose net (seed " + std::to_string(seed) + ")";
            target_name = "U, width " + std::to_string(sc.width) + ", walls " + std::to_string(sc.thick);
            if (open_u && sc.width - 2 * sc.thick >= 2) pb.target = make_u((int)pb.start.size(), sc.width, sc.thick, true);     // (the same place, lower left corner at 0, 0)
            if (forces == "auto") forces = "check";     // (a net of chains is held weakly nearly everywhere: plan it, then see what it does)
            if (carry == "auto") carry = "yes";
        } else if (!groups.empty()) {
            if (!start_file.empty() || !start_art.empty() || !target_file.empty() || !target_art.empty())
                throw std::runtime_error("--groups makes its own shapes: leave out --start and --target");
            std::vector<GroupSpec> specs = parse_groups(groups, n);
            for (const GroupSpec& g : specs) parts.push_back(make_group(g));
            if (groups.find(':') == std::string::npos) {    // a number of groups: blocks are full, so trim the largest towards --n
                int total = 0;
                for (const GroupPart& p : parts) total += (int)p.pb.start.size();
                specs[0].n = std::max(6, specs[0].n - (total - n));
                parts[0] = make_group(specs[0]);
            }
            ginfo = lay_out(parts, 6);      // six sites apart: no module of one group is ever near a module of another
            pb = merge_problems(parts, ginfo);
            start_name = std::to_string(parts.size()) + " separate blocks";
            target_name = "a shape for each";
            frames = 0;                     // (the picture frames of tools/movie.py are for one group; the viewer page shows all)
        } else if (!start_file.empty() || !start_art.empty()) {
            pb.start = start_file.empty() ? read_art(start_art) : read_sites(start_file);
            start_name = base_name(start_file.empty() ? start_art : start_file);
            int minc = 1 << 30, maxc = -(1 << 30);
            for (const QR& s : pb.start) {
                int c = s.q + (s.r >= 0 ? s.r / 2 : -((-s.r + 1) / 2));
                minc = std::min(minc, c), maxc = std::max(maxc, c);
            }
            if (cols == 0) cols = pb.start.empty() ? 1 : maxc - minc + 1;
        } else if (blob) {
            pb.start = make_blob(n, seed, ragged);
            start_name = "cluster of " + std::to_string(n);
        } else {
            if (shape == "u-side" && rows == 0 && cols == 0) {      // a block the sideways U fits on: as many rows as the U is wide
                if (ut == 0) ut = std::max(2, (int)std::lround(std::sqrt(n / 13.0)));
                if (uw == 0) uw = 4 * ut;
                rows = uw, cols = std::max(ut + 1, (int)std::lround((double)n / rows));
            }
            if (rows == 0 || cols == 0) block_layout(n, rows, cols);
            pb.start = make_block(rows, cols);
            start_name = "block " + std::to_string(rows) + " x " + std::to_string(cols);
        }
        n = (int)pb.start.size();
        if (!parts.empty() || net) {
        } else if (!target_file.empty() || !target_art.empty()) {
            pb.target = target_file.empty() ? read_art(target_art) : read_sites(target_file);
            target_name = base_name(target_file.empty() ? target_art : target_file);
        } else if (shape == "line") {
            pb.target = make_line(n, cols);
            target_name = "line";
        } else if (shape == "rect") {
            if (rw == 0) rw = std::max(1, cols / 2);
            pb.target = make_rect(n, rw);
            target_name = "rectangle, width " + std::to_string(rw);
        } else if (shape == "u") {
            if (uw == 0) uw = cols;
            if (ut == 0) ut = std::max(1, (int)std::lround(uw / 4.0));
            pb.target = make_u(n, uw, ut, open_u && uw - 2 * ut >= 2);
            target_name = "U, width " + std::to_string(uw) + ", walls " + std::to_string(ut);
            if (uw - 2 * ut < 2)
                std::cerr << "WARNING: the opening of this U is one module wide; a module cannot roll out of such a gap, "
                             "so the run cannot finish (use --u-thick " << (uw - 2) / 2 << " or less)\n";
        } else if (shape == "u-side") {
            if (ut == 0) ut = std::max(2, (int)std::lround(std::sqrt(n / 13.0)));
            if (uw == 0) uw = rows > 2 * ut ? rows : 4 * ut;
            pb.target = make_u_side(n, uw, ut);
            target_name = "U on its side, " + std::to_string(uw) + " across, walls " + std::to_string(ut);
            if (uw - 2 * ut < 2)
                std::cerr << "WARNING: the opening of this U is one module wide; a module cannot roll out of such a gap\n";
        } else throw std::runtime_error("unknown shape " + shape);
        if (fit && parts.empty() && !net) {
            int dq = 0, dr = 0;
            const int both = fit_target(pb.start, pb.target, dq, dr);
            fit_note = "the target was slid by (" + std::to_string(dq) + ", " + std::to_string(dr) + "): " + std::to_string(both) + " of its " +
                       std::to_string(pb.target.size()) + " places are occupied at the start";
        }
        if (gather) {
            if (!parts.empty()) throw std::runtime_error("--gather works on one structure, not with --groups");
            if (carry != "adapt") throw std::runtime_error("--gather needs --carry adapt (the lump is made from where the modules really are)");
            if (gather_room < 1.05 || gather_room > 4) throw std::runtime_error("--gather-room: between 1.05 and 4");
            if (!gather_only) then_shape = pb.target;
            // the region: everything within some steps of a module, at the place where the modules stand densest
            while (3L * gather_radius * (gather_radius + 1) + 1 < gather_room * n) gather_radius++;
            auto around = [&](int cq, int cr) {
                std::vector<QR> v;
                for (int dr = -gather_radius; dr <= gather_radius; dr++)
                    for (int dq = std::max(-gather_radius, -dr - gather_radius); dq <= std::min(gather_radius, -dr + gather_radius); dq++) v.push_back(QR{cq + dq, cr + dr});
                return v;
            };
            pb.target = around(0, 0);
            fit_target(pb.start, pb.target, centre_q, centre_r);
            long best = -1;
            QR mid{centre_q, centre_r};
            for (const QR& s : pb.start) {
                const long d = hexdist(s.q, s.r, centre_q, centre_r);
                if (best < 0 || d < best) best = d, mid = s;
            }
            centre_q = mid.q, centre_r = mid.r;
            pb.target = around(centre_q, centre_r);
            int both = 0;
            for (const QR& s : pb.start) both += hexdist(s.q, s.r, centre_q, centre_r) <= gather_radius;
            fit_note = "the lump: everything within " + std::to_string(gather_radius) + " steps of the module at (" + std::to_string(centre_q) + ", " + std::to_string(centre_r) +
                       "), where the modules stand densest: " + std::to_string(pb.target.size()) + " places, " + std::to_string(both) + " modules stand there already";
            target_name = gather_only ? "one lump" : "one lump -> " + target_name;
        }
        if (!foreign_file.empty()) {    // the modules of other groups that stand already: added to the start (after the lump's
                                        // place and size have been worked out from this group's own modules)
            if (carry != "adapt") throw std::runtime_error("--foreign-file needs --carry adapt");
            std::ifstream f(foreign_file);
            if (!f) throw std::runtime_error("cannot open " + foreign_file);
            const double pitch = 2 * ph.radius;
            std::string line;
            while (std::getline(f, line)) {
                if (line.empty() || line[0] == '#') continue;
                std::istringstream is(line);
                QR s;
                double x, y;
                if (!(is >> s.q >> s.r)) continue;
                if (!(is >> x >> y)) x = 1000.0 * pitch * (s.q + 0.5 * s.r), y = 1000.0 * pitch * std::sqrt(3.0) / 2 * s.r;
                for (const QR& o : pb.start)
                    if (o.q == s.q && o.r == s.r) throw std::runtime_error("--foreign-file: site (" + std::to_string(s.q) + "," + std::to_string(s.r) + ") is taken already");
                pb.start.push_back(s), foreign.push_back(s), foreign_x.push_back(x / 1000.0), foreign_y.push_back(y / 1000.0);
            }
            n = (int)pb.start.size();
        }

        if (!start_real.empty()) {      // where the modules of the start shape really stand (a run before this one put them there)
            if (carry != "adapt") throw std::runtime_error("--start-real needs --carry adapt");
            std::ifstream f(start_real);
            if (!f) throw std::runtime_error("cannot open " + start_real);
            std::string line;
            while (std::getline(f, line)) {
                if (line.empty() || line[0] == '#') continue;
                std::istringstream is(line);
                QR s;
                double x, y;
                if (is >> s.q >> s.r >> x >> y) real_at.push_back(s), real_x.push_back(x / 1000.0), real_y.push_back(y / 1000.0);
            }
        }

        if (!force_eval.empty()) {   // for tests: one hand-made arrangement per line -> its support factor
            // n, then n times (q r index-of-the-module-it-holds), then from_q from_r to_q to_r pivot radius
            std::ifstream f(force_eval);
            if (!f) throw std::runtime_error("cannot open " + force_eval);
            Grid g;
            g.init(-8, 8, -8, 8, 2);
            ForceModel fm(ph);
            int count;
            std::cout << std::setprecision(10);
            while (f >> count) {
                std::vector<QR> sites(count);
                std::vector<int> holds(count);
                for (int k = 0; k < count; k++) f >> sites[k].q >> sites[k].r >> holds[k];
                QR from, to;
                int pivot, radius;
                f >> from.q >> from.r >> to.q >> to.r >> pivot >> radius;
                Support sp = fm.roll_in(sites, holds, from, to, pivot, radius);
                std::cout << sp.factor << " " << sp.group << " " << (int)sp.limits << "\n";
            }
            return 0;
        }
        if (!slide_eval.empty()) {   // for tests and pictures: one hand-made arrangement per line -> the motion of the roll, as JSON
            // n, then n times (q r index-of-the-module-it-holds), then from_q from_r to_q to_r pivot units
            // (to: the first step of 60 degrees; units: how many such steps in a row, 1 to 3)
            std::ifstream f(slide_eval);
            if (!f) throw std::runtime_error("cannot open " + slide_eval);
            ForceModel fm(ph);
            SlideModel sm(ph, pr.t_roll, so);
            int count;
            while (f >> count) {
                std::vector<QR> sites(count);
                std::vector<int> holds(count);
                for (int k = 0; k < count; k++) f >> sites[k].q >> sites[k].r >> holds[k];
                QR from, to;
                int pivot, units;
                f >> from.q >> from.r >> to.q >> to.r >> pivot >> units;
                units = std::max(1, std::min(3, units));
                Support sp = fm.roll_in(sites, holds, from, to, pivot, 4);
                {   // the weakest of the steps of the motion
                    const QR p = sites[pivot];
                    int kf = 0, kt = 0;
                    for (int k = 0; k < 6; k++) {
                        if (from.q - p.q == DQ[k] && from.r - p.r == DR[k]) kf = k;
                        if (to.q - p.q == DQ[k] && to.r - p.r == DR[k]) kt = k;
                    }
                    const int sense = ((kt - kf + 6) % 6 == 1) ? 1 : -1;
                    for (int u = 1; u < units; u++) {
                        const int a = ((kf + sense * u) % 6 + 6) % 6, b = ((kf + sense * (u + 1)) % 6 + 6) % 6;
                        Support more = fm.roll_in(sites, holds, QR{p.q + DQ[a], p.r + DR[a]}, QR{p.q + DQ[b], p.r + DR[b]}, pivot, 4);
                        if (more.factor < sp.factor) sp = more;
                    }
                }
                Slide sl = sm.roll_in(sites, holds, from, to, pivot, units);
                std::ostringstream o;
                o << std::setprecision(6) << "{\"factor\": " << sp.factor << ", \"held\": " << (sl.held ? "true" : "false")
                  << ", \"pivot_mm\": " << sl.pivot_push * 1000 << ", \"most_mm\": " << sl.most_push * 1000
                  << ", \"peak_mm\": " << sl.peak_push * 1000 << ", \"roller_mm\": " << sl.roller_miss * 1000
                  << ", \"hold_torque\": " << sl.hold_torque << ", \"roll_torque\": " << sl.roll_torque << ", \"moved\": " << sl.moved
                  << ", \"arrived\": " << (sl.arrived ? "true" : "false") << ", \"short_deg\": " << sl.short_of * 57.29577951
                  << ", \"turn_deg\": " << sl.most_turn * 57.29577951
                  << ", \"bodies\": " << sl.bodies << ", \"seconds\": " << sl.seconds << ", \"pivot\": [" << sites[pivot].q << ", "
                  << sites[pivot].r << "], \"tracks\": [";
                for (size_t k = 0; k < sl.tracks.size(); k++) {
                    const SlideTrack& tr = sl.tracks[k];
                    o << (k ? ", " : "") << "{\"dq\": " << tr.dq << ", \"dr\": " << tr.dr << ", \"roller\": " << (tr.roller ? "true" : "false");
                    auto list = [&](const char* name, const std::vector<float>& v) {
                        o << ", \"" << name << "\": [";
                        for (size_t i = 0; i < v.size(); i++) {
                            if (i) o << ",";
                            if (v[i] == v[i]) o << v[i];
                            else o << "null";
                        }
                        o << "]";
                    };
                    list("x", tr.x), list("y", tr.y), list("a", tr.a), list("s", tr.s);
                    o << "}";
                }
                o << "]}";
                std::cout << o.str() << "\n";
            }
            return 0;
        }
        const AlgorithmInfo* info = nullptr;
        for (const AlgorithmInfo& ai : algorithms())
            if (algo == ai.name) info = &ai;
        if (!info) throw std::runtime_error("unknown algorithm " + algo + " (--list shows all)");

        int cap_given = pr.max_movers;
        // (the modules of other groups that only stand there do not count: they are no reason for more of this group to be under way at once)
        if (pr.max_movers == 0) pr.max_movers = std::max(3, (int)std::lround(std::sqrt((double)(n - (int)foreign.size())) / 2.0));
        if (pr.max_movers < 0) pr.max_movers = 0;

        bool do_verify = verify == "yes" || (verify == "auto" && n <= 50000);
        bool save_steps = steps == "yes" || (steps == "auto" && n <= 5000);
        RunOptions ro;
        for (int i = 0; i < 3; i++) ro.rank[i] = rank_w[i];
        ro.keep_actions = do_verify || save_steps;
        ro.balance = std::max(0.0, balance);
        ro.compact_steps = view;
        if (!foreign.empty()) ro.partial = true;        // (they are in the start, and in no target)
        if (gather) {
            ro.loose = ro.partial = true, ro.centre_q = centre_q, ro.centre_r = centre_r, ro.loose_pull = gather_pull;
            for (size_t i = 0; i < pb.start.size(); i++)
                if (pb.start[i].q == centre_q && pb.start[i].r == centre_r) ro.root = (int)i;
        }
        // forces: "plan" also keeps the planner from rolls with too little support; "check" only judges the finished plan
        if (forces != "plan" && forces != "check" && forces != "no" && forces != "auto")
            throw std::runtime_error("--forces must be plan, check, no or auto");
        if (forces == "auto") forces = "no";     // (public version: no force model)
        if (forces == "check" && !do_verify) throw std::runtime_error("--forces check needs the check in the simulator (--verify yes)");
        ForceModel fm(ph);                                   // shared by the planner and the check: equal surroundings are computed once
        ro.forces = forces == "plan" ? &fm : nullptr;
        ro.min_support = min_support;

        if (!quiet) {
            std::cout << n << " modules: " << start_name << " -> " << target_name << "   (algorithm: " << algo << ")\n";
            std::cout << "timing: roll 60 deg " << pr.t_roll << " s, magnet switch " << pr.t_switch() << " s (" << pr.t_stroke
                      << " s per stroke); " << (parts.empty() ? "" : "in every group ") << "at most "
                      << (!parts.empty() && cap_given == 0 ? std::string("half the square root of its number of") : pr.max_movers ? std::to_string(pr.max_movers)
                          : std::string("any number of"))
                      << " modules in transit" << (cap_given == 0 ? " (automatic)" : "") << "\n";
        }

        // ---------------------------------------------------------------- the algorithm
        std::unique_ptr<Algorithm> pl;
        double plan_s = 0, first_s = -1;
        if (!parts.empty()) {   // every group is planned on its own, then they are put side by side into one plan
            struct Together : Algorithm {
                bool run() override { return plan.complete; }
            };
            auto t0 = std::chrono::steady_clock::now();
            std::vector<std::unique_ptr<Algorithm>> runs;
            std::vector<const Plan*> plans;
            std::unique_ptr<Algorithm> all(new Together());
            int cap_sum = 0;
            bool capped = true;
            for (size_t g = 0; g < parts.size(); g++) {
                Params pg = pr;
                const int ng = (int)parts[g].pb.start.size();
                pg.max_movers = cap_given > 0 ? cap_given : cap_given < 0 ? 0 : std::max(3, (int)std::lround(std::sqrt((double)ng) / 2.0));
                cap_sum += pg.max_movers, capped = capped && pg.max_movers > 0;
                runs.push_back(info->make(parts[g].pb, pg, ro));
                Algorithm& a = *runs.back();
                a.run();
                plans.push_back(&a.plan);
                ginfo[g].to_move = a.n_surplus, ginfo[g].moves = (long)a.plan.moves.size(), ginfo[g].makespan = a.makespan, ginfo[g].complete = a.plan.complete;
                all->n_rolls += a.n_rolls, all->n_switches += a.n_switches, all->sum_transit += a.sum_transit, all->n_surplus += a.n_surplus;
                all->search_visits += a.search_visits;
                all->makespan = std::max(all->makespan, a.makespan), all->n_levels = std::max(all->n_levels, a.n_levels);
                const std::string who = "group " + std::to_string(g + 1) + " (" + parts[g].name + "): ";
                if (!parts[g].warning.empty()) all->warning += (all->warning.empty() ? "" : "\n         ") + who + parts[g].warning;
                if (!a.warning.empty()) all->warning += (all->warning.empty() ? "" : "\n         ") + who + a.warning;
                if (!a.plan.complete) all->stuck_reason += (all->stuck_reason.empty() ? "" : "\n              ") + who + a.stuck_reason;
            }
            all->plan = merge_plans(plans, ginfo);
            transit_figures(all->plan, all->makespan, all->max_in_transit, all->mean_in_transit);
            pr.max_movers = capped ? cap_sum : 0;   // the rule for the whole floor: every group within its own number
            pl = std::move(all);
            plan_s = seconds_since(t0);
        } else if (frames > 1) {   // a first run tells how long the whole thing takes, which sets the times of the frames
            RunOptions first;
            first.forces = ro.forces, first.min_support = ro.min_support;
            first.loose = ro.loose, first.partial = ro.partial, first.root = ro.root, first.centre_q = ro.centre_q, first.centre_r = ro.centre_r, first.loose_pull = ro.loose_pull;
            auto c0 = std::chrono::steady_clock::now();
            pl = info->make(pb, pr, first);
            pl->run();
            first_s = seconds_since(c0);
            double t0 = std::max(0.0, frames_from), t1 = frames_to < 0 ? pl->makespan : std::min(frames_to, pl->makespan);
            if (t1 > t0) {
                ro.frame_t0 = t0;
                ro.frame_dt = (t1 - t0) / (frames - 1);
                ro.frame_count = frames;
            } else if (pl->makespan > 0)
                std::cerr << "note: --frames-from .. --frames-to is not inside the run (it takes " << human(pl->makespan) << "): no frames recorded\n";
        }
        if (parts.empty()) {
            auto t0 = std::chrono::steady_clock::now();
            pl = info->make(pb, pr, ro);
            pl->run();
            plan_s = seconds_since(t0);
            // with the force model the first run works out the surroundings and the second one only looks them up:
            // the time reported is that of planning from scratch
            if (ro.forces && first_s > plan_s) plan_s = first_s;
        }
        const Plan& plan = pl->plan;
        bool done = plan.complete;

        CheckResult chk;
        double check_s = 0;
        const bool do_forces = do_verify && forces != "no";     // every roll of the finished plan is judged while it is replayed
        if (slides != "yes" && slides != "no" && slides != "auto") throw std::runtime_error("--slides must be yes, no or auto");
        if (slides == "yes" && !do_forces) throw std::runtime_error("--slides yes needs the forces (--forces plan or check, with --verify yes)");
        const bool do_slides = do_forces && slides != "no";     // and the weak ones are simulated with the modules around them
        const int carrying = carry_mode(carry, do_slides, plan.start_site.size(), std::max<size_t>(1, parts.size()));
        const bool adapt = carrying == 3;
        if (adapt && !roll_end_given) so.by_contact = true;     // nothing in such a run is tied to the lattice sites
        SlideModel sm(ph, pr.t_roll, so);
        const long moved = (long)plan.moves.size();
        const bool planned_done = done;         // the plan on the lattice got everybody to the target
        AdaptiveStats ast;
        if (do_verify && adapt) {       // the plan above is what was meant; what is carried out is planned again as it goes
            auto c0 = std::chrono::steady_clock::now();
            AdaptiveOptions ao;
            if (so.surface > 0 && leave_most == -2 && starts == "auto") {
                // Which starts of a roll are possible with these forces? The physics is asked: one roll is simulated
                // for each of the eight ways in which modules can lie against the rolling one beside its pivot (behind
                // it next to the pivot, one further round, straight opposite), with the pull between shells a little
                // stronger than it is (start_margin), so that a start that only just works is not planned.
                SlideOptions so2;
                so2.surface = so.surface * start_margin, so2.shells_hold = true;
                SlideModel probe(ph, pr.t_roll, so2);
                unsigned mask = 0;
                for (int code = 0; code < 8; code++) {
                    std::vector<QR> sites;
                    for (int r = -3; r <= -2; r++)
                        for (int q = -4; q <= 6; q++) sites.push_back(QR{q, r});
                    for (int q : {-2, -1, 2, 3}) sites.push_back(QR{q, -1});
                    sites.push_back(QR{1, 0}), sites.push_back(QR{2, 0});
                    const int pi = (int)sites.size() - 2;
                    if (code & 1) sites.push_back(QR{1, -1});
                    if (code & 2) sites.push_back(QR{0, -1});
                    if (code & 4) sites.push_back(QR{-1, 0});
                    const std::vector<int> holds(sites.size(), -1);
                    if (probe.roll_in(sites, holds, QR{0, 0}, QR{0, 1}, pi, 1).arrived) mask |= 1u << code;
                }
                pr.start_mask = mask | 1u;      // (a module that lies against its pivot only can always go)
            }
            if (leave_most >= 0) pr.leave_most = leave_most;
            if (so.surface > 0 && keep_free != 0) pr.keep_free = true;
            if (keep_free == 1) pr.keep_free = true;
            if (so.surface > 0 && so.drawn_in && !lock_given) adapt_lock = false;      // nobody that stands turns a magnet
            if (so.surface > 0 && !slide_below_given) slide_below = 1e9;       // and every roll is simulated: the force check knows nothing of the shells
            ao.keep = view, ao.tries = adapt_tries, ao.finish = !adapt_halt, ao.lock = adapt_lock;
            ao.open_first = pockets == "last";
            ao.gather = gather, ao.centre_q = centre_q, ao.centre_r = centre_r, ao.gather_radius = gather_radius, ao.gather_step = gather_step, ao.gather_pull = gather_pull, ao.tighten = tighten, ao.snap = snap_lump, ao.leave_out = leave_out, ao.cover_out = cover_out, ao.patch_out = patch_out, ao.crawl = crawl, ao.fit_ot = fit_ot, ao.crawl_span = crawl_span, ao.crawl_step = crawl_step, ao.gather_room = gather_room, ao.walk = walk < 0 ? so.touch : walk == 1, ao.walk_steps = walk_steps, ao.walk_patience = walk_patience, ao.thaw = thaw, ao.still = still, ao.foreign = foreign, ao.foreign_x = foreign_x, ao.foreign_y = foreign_y, ao.real_at = real_at, ao.real_x = real_x, ao.real_y = real_y, ao.fresh_bonds = fresh_bonds, ao.skip_levels = skip_levels, ao.then_shape = then_shape;
            ao.fit_open = fit_open >= 0 ? fit_open : so.surface > 0 ? 100.0 : 0.0;
            ao.park = park != 0 && pr.start_mask != 0xff;
            if (travel && gather && !then_shape.empty()) {     // the middle of the shape where it was given: the lump walks there
                double mq = 0, mr = 0;
                for (const QR& t : then_shape) mq += t.q + 0.5 * t.r, mr += t.r;
                mq /= then_shape.size(), mr /= then_shape.size();
                double best = 1e300;
                for (const QR& t : then_shape) {
                    const double dx = t.q + 0.5 * t.r - mq, dy = 0.8660254037844386 * (t.r - mr), d = dx * dx + dy * dy;
                    if (d < best) best = d, ao.to_q = t.q, ao.to_r = t.r;
                }
                ao.travel = true, ao.travel_step = travel_step;
                ao.via = via, ao.via_q = via_q, ao.via_r = via_r, ao.travel_legs = travel_legs, ao.travel_in = travel_in, ao.regather = regather, ao.regather_at_tail = regather_at_tail;
            }
            ao.resync = adapt_resync, ao.resync_contact = resync_contact;
            ao.trace = real_trace, ao.time_limit = time_limit, ao.foreign_shuts = foreign_shuts;
            if (!real_trace.empty()) { std::ofstream f(real_trace); f << "t_s,module,x_mm,y_mm,q,r\n"; }
            ao.amnesty = !no_amnesty, ao.peel = peel == "root" ? 0 : peel == "outside-in" ? 1 : 2;
            AdaptiveRun ar = run_adaptive(pb, pr, ro, &fm, min_support, &sm, slide_below, ao);
            check_s = seconds_since(c0);
            chk = std::move(ar.chk);
            ast = ar.st;
            pl->plan = std::move(ar.plan);
            done = plan.complete;
            if (!end_out.empty()) {     // where everybody stands at the end, and where the shape was put
                std::ofstream f(end_out);
                const Grid& g = pl->plan.grid;
                f << "kind,module,q,r,on_shape\n";
                for (size_t m = 0; m < ar.end_site.size(); m++)
                    if (ar.end_site[m] >= 0)
                        f << "module," << m << "," << g.q(ar.end_site[m]) << "," << g.r(ar.end_site[m]) << "," << (pl->plan.target[ar.end_site[m]] ? 1 : 0) << "\n";
                for (size_t x = 0; x < pl->plan.target.size(); x++)
                    if (pl->plan.target[x]) f << "shape,-1," << g.q((int32_t)x) << "," << g.r((int32_t)x) << ",1\n";
            }
            {   // the rolls that failed, as a table
                std::ofstream f(out + "_failures.csv");
                f << "t_s,module,from_q,from_r,to_q,to_r,pivot_q,pivot_r,steps,what,short_deg\n";
                const Grid& g = plan.grid;
                for (const FailedRoll& r : ar.failed_rolls)
                    f << std::fixed << std::setprecision(1) << r.t << "," << r.mod << "," << g.q(r.from) << "," << g.r(r.from) << "," << g.q(r.to) << "," << g.r(r.to) << ","
                      << g.q(r.pivot) << "," << g.r(r.pivot) << "," << r.units << ","
                      << (!r.ran ? "pivot out of reach" : r.off_pivot ? "came off its pivot" : r.wedged ? "wedged at the start" : "stopped short") << "," << r.short_of * 57.29577951308232 << "\n";
            }
        } else if (do_verify) {
            auto c0 = std::chrono::steady_clock::now();
            chk = replay_plan(plan, pr, do_forces ? &fm : nullptr, min_support, view, do_slides ? &sm : nullptr, slide_below, carrying);
            check_s = seconds_since(c0);
        }

        double one_by_one = pl->n_rolls * pr.t_roll + pl->n_switches * pr.t_switch();   // every step after the other
        if (!quiet) {
            if (!pl->warning.empty()) std::cout << "WARNING: " << pl->warning << "\n";
            if (net) std::cout << "  the groups: " << net_note << "\n";
            if (!fit_note.empty()) std::cout << "  " << fit_note << "\n";
            if (!ginfo.empty()) {
                std::cout << "\n";
                for (size_t g = 0; g < ginfo.size(); g++)
                    std::cout << "  group " << g + 1 << ": " << ginfo[g].n << " modules, " << ginfo[g].name << ": " << ginfo[g].to_move << " have to move, "
                              << (ginfo[g].complete ? "done after " + human(ginfo[g].makespan) : std::string("NOT FINISHED")) << "\n";
            }
            std::cout << "\nmodules that have to move: " << pl->n_surplus << " of " << n << "  (target grows in " << pl->n_levels << " layers)\n";
            std::cout << "planned: " << moved << " moves, " << pl->n_rolls << " rolls of 60 deg, " << pl->n_switches << " magnet switches\n";
            if (!planned_done) std::cout << "NOT FINISHED: " << pl->stuck_reason << "\n" << pl->diagnose();
            std::cout << "time on the real robot (several modules at once): " << human(pl->makespan) << "\n";
            std::cout << "  one module at a time it would be:               " << human(one_by_one) << "\n";
            std::cout << "  in transit at the same time: at most " << pl->max_in_transit << ", on average " << std::fixed << std::setprecision(1)
                      << pl->mean_in_transit << "\n";
            std::cout << "computation: planning " << std::setprecision(3) << plan_s << " s";
            if (moved) std::cout << " (" << std::setprecision(1) << plan_s / moved * 1e6 << " us per move)";
            std::cout << "\n";
            if (adapt) report_adaptive(ast, chk, sm, adapt_tries, n, check_s, pl->makespan, gather_only);
            else if (do_verify) {
                std::cout << "check in the simulator (" << std::setprecision(2) << check_s << " s): ";
                if (chk.ok) std::cout << "OK - all " << chk.rolls + chk.switches << " steps obey the rules, at most " << chk.max_in_transit << " in transit\n";
                else std::cout << "NOT VALID\n    " << chk.problem << "\n";
            } else std::cout << "check in the simulator: not run (use --verify yes)\n";
            if (do_forces && chk.forces.rolls > 0) report_forces(fm, ph, chk.forces, plan.grid, min_support);
            if (adapt) {
            } else if (do_slides && carrying) report_real(sm, chk.slides, chk.real, plan.grid, n);
            else if (do_slides) report_slides(sm, chk.slides, plan.grid, slide_below);
        }
        if (carrying && !real_out.empty()) write_real(real_out, plan, chk, 2 * ph.radius);

        if (!slide_dump.empty()) {   // every different motion of this run: a line that --slide-eval reads, then what came of it
            std::ofstream f(slide_dump);
            for (size_t k = 0; k < sm.slides.size(); k++) {
                const Slide& sl = sm.slides[k];
                const size_t cnt = sl.around.size() / 3;
                f << cnt;
                for (size_t i = 0; i < cnt; i++) f << " " << sl.around[3 * i] << " " << sl.around[3 * i + 1] << " " << sl.around[3 * i + 2];
                f << " " << DQ[sl.from_dir] << " " << DR[sl.from_dir] << " " << DQ[sl.to_dir] << " " << DR[sl.to_dir] << " 0 " << sl.units
                  << "   # used " << sm.used[k] << " held " << sl.held << " arrived " << sl.arrived << " push_mm " << sl.most_push * 1000
                  << " roller_mm " << sl.roller_miss * 1000 << " short_deg " << sl.short_of * 57.29577951 << " turn_deg " << sl.most_turn * 57.29577951
                  << "\n";
            }
        }

        // ---------------------------------------------------------------- files
        write_run(out, pb, plan, save_steps);
        std::string summary;
        {
            std::ostringstream f;
            std::string way;                    // (a lump that walked: where the middle of its region was, from when on)
            for (size_t k = 0; k < ast.way_t.size(); k++)
                way += (k ? ", [" : "[") + std::to_string(ast.way_t[k]) + ", " + std::to_string(ast.way_q[k]) + ", " + std::to_string(ast.way_r[k]) + "]";
            std::string park_events = "[";      // (modules that waited in a corner: from when, where, until when; -1: to the end)
            for (size_t k = 0; k < ast.park_t.size(); k++)
                park_events += (k ? ", [" : "[") + std::to_string(ast.park_t[k]) + ", " + std::to_string(ast.park_q[k]) + ", " + std::to_string(ast.park_r[k]) + ", " + std::to_string(ast.park_left_t[k]) + "]";
            park_events += "]";
            f << std::setprecision(17) << "{\n"
              << "  \"modules\": " << n << ",\n  \"start\": \"" << start_name << "\",\n  \"target\": \"" << target_name << "\",\n"
              << "  \"groups\": " << ginfo.size() << ",\n"
              << "  \"algorithm\": \"" << algo << "\",\n  \"max_movers\": " << pr.max_movers << ",\n"
              << "  \"t_roll_s\": " << pr.t_roll << ",\n  \"t_stroke_s\": " << pr.t_stroke << ",\n  \"t_repoint_s\": " << pr.t_repoint
              << ",\n  \"t_switch_s\": " << pr.t_switch() << ",\n"
              << "  \"finished\": " << (done ? "true" : "false") << ",\n"
              << "  \"to_move\": " << pl->n_surplus << ",\n  \"moves\": " << moved << ",\n  \"rolls\": " << pl->n_rolls
              << ",\n  \"switches\": " << pl->n_switches << ",\n  \"layers\": " << pl->n_levels << ",\n"
              << "  \"robot_time_s\": " << pl->makespan << ",\n  \"robot_time_one_at_a_time_s\": " << one_by_one << ",\n"
              << "  \"max_in_transit\": " << pl->max_in_transit << ",\n  \"mean_in_transit\": " << pl->mean_in_transit << ",\n"
              << "  \"planning_s\": " << plan_s << ",\n  \"search_visits\": " << pl->search_visits << ",\n"
              << "  \"forces\": " << (do_forces ? "true" : "false") << ",\n  \"min_support\": " << min_support
              << ",\n  \"support_lowest\": " << (do_forces && chk.forces.rolls ? chk.forces.lowest : 0.0)
              << ",\n  \"rolls_below_required\": " << chk.forces.weak << ",\n  \"rolls_below_1\": " << chk.forces.failing
              << ",\n  \"mass_kg\": " << ph.mass << ",\n  \"mu_floor\": " << ph.mu_floor << ",\n  \"mu_shell\": " << ph.mu_shell
              << ",\n  \"surface_force_N\": " << so.surface << ",\n  \"leave_most\": " << pr.leave_most << ",\n  \"start_mask\": " << pr.start_mask
              << ",\n  \"fit_inside\": " << ast.fit_inside
              << ",\n  \"magnet_force_N\": " << ph.magnet_force << ",\n  \"hold_torque_Nm\": " << ph.hold_torque
              << ",\n  \"roll_servo_torque_Nm\": " << fm.servo_need() << ",\n  \"roll_grip\": " << fm.grip()
              << ",\n  \"bond_torque_Nm\": " << fm.hinge_torque() << ",\n  \"magnet_align_torque_Nm\": " << fm.align_torque()
              << ",\n  \"roller_friction\": " << ph.roller_friction
              << ",\n  \"slides\": " << (do_slides ? "true" : "false") << ",\n  \"slide_below\": " << slide_below
              << ",\n  \"slip_mm\": " << so.tolerance * 1000 << ",\n  \"motions_simulated\": " << chk.slides.motions
              << ",\n  \"motions_not_held\": " << chk.slides.not_held << ",\n  \"motions_pushed\": " << chk.slides.pushed
              << ",\n  \"motions_not_arrived\": " << chk.slides.failed
              << ",\n  \"push_largest_mm\": " << chk.slides.largest * 1000 << ",\n  \"push_first_s\": " << chk.slides.first_t
              << ",\n  \"carry\": " << (carrying ? "true" : "false") << ",\n  \"off_lattice_modules\": " << chk.real.off
              << ",\n  \"off_lattice_mean_mm\": " << chk.real.mean * 1000 << ",\n  \"off_lattice_largest_mm\": " << chk.real.largest * 1000
              << ",\n  \"run_stops_s\": " << (chk.real.halted ? chk.real.halt_t : -1.0) << ",\n  \"modules_gave_up\": " << chk.real.stuck
              << ",\n  \"first_gave_up_s\": " << (chk.real.stuck ? chk.real.halt_t : -1.0) << ",\n"
              << "  \"adaptive\": " << (adapt ? "true" : "false") << ",\n  \"plans\": " << ast.plans << ",\n  \"rolls_failed\": " << ast.failed
              << ",\n  \"first_failed_s\": " << ast.first_fail_t << ",\n  \"reseated\": " << ast.reseated << ",\n  \"modules_stopped\": " << ast.stopped << ",\n  \"modules_lost\": " << ast.lost
              << ",\n  \"in_target\": " << ast.in_target << ",\n  \"target_sites\": " << ast.target << ",\n  \"real_time_s\": " << (adapt ? chk.makespan : 0.0)
              << ",\n  \"bonds_turned\": " << ast.rebonds << ",\n  \"bans_lifted\": " << ast.amnesties
              << ",\n  \"gathered\": " << (ast.gathered ? "true" : "false") << ",\n  \"gather_in\": " << ast.gather_in << ",\n  \"gather_out\": " << ast.gather_out
              << ",\n  \"gather_s\": " << ast.gather_t << ",\n  \"gather_rolls_failed\": " << ast.gather_failed
              << ",\n  \"regathers\": " << ast.regathers << ",\n  \"travel_steps\": " << ast.travel_steps << ",\n  \"travel_left\": " << ast.travel_left << ",\n  \"travel_from_s\": " << ast.travel_t0 << ",\n  \"travel_to_s\": " << ast.travel_t1
              << ",\n  \"way\": [" << way << "]"
              << ",\n  \"foreign\": " << foreign.size() << ",\n  \"parks\": " << ast.parks << ",\n  \"unparked\": " << ast.unparked << ",\n  \"park_events\": " << park_events<< ",\n  \"left_in\": " << ast.left_in << ",\n  \"patch\": " << ast.patch << ",\n  \"lumps\": " << ast.lumps << ",\n  \"lumps_joined\": " << ast.lumps_joined << ",\n  \"walks\": " << ast.walks << ",\n  \"walked\": " << ast.walked << ",\n  \"touch_ended\": " << ast.touch_ended << ",\n  \"thaws\": " << ast.thaws << ",\n  \"left_behind\": " << ast.left_behind << ",\n  \"tightened\": " << ast.tightened << ",\n  \"loose_pairs\": " << ast.loose_pairs << ",\n  \"loose_before\": " << ast.loose_before
              << ",\n  \"loose_before6\": " << ast.loose_before6 << ",\n  \"loose_after\": " << ast.loose_after << ",\n  \"loose_after6\": " << ast.loose_after6
              << ",\n  \"gather_mean_mm\": " << ast.gather_mean * 1000 << ",\n  \"gather_largest_mm\": " << ast.gather_largest * 1000 << ",\n"
              << "  \"checked\": " << (do_verify ? "true" : "false") << ",\n  \"check_ok\": " << (do_verify && chk.ok ? "true" : "false")
              << ",\n  \"check_s\": " << check_s << ",\n"
              << "  \"frames\": " << (plan.frame_dt > 0 ? frames : 0) << ",\n  \"frame_t0_s\": " << plan.frame_t0
              << ",\n  \"frame_dt_s\": " << plan.frame_dt << ",\n"
              << "  \"steps_file\": " << (save_steps ? "true" : "false") << "\n}\n";
            summary = f.str();
            std::ofstream(out + "_summary.json") << summary;
        }
        if (!quiet)
            std::cout << "wrote " << out << "_summary.json, _start.csv, _target.txt, _moves.csv" << (plan.frame_dt > 0 ? ", _frames.csv" : "")
                      << (save_steps ? ", _steps.csv" : "") << "\n";
        if (view) {
            std::string page = out + "_view.html";
            double mb = view_size(plan, do_forces) / 1e6;
            if (mb > 300) {
                std::cout << "viewer: not written - with " << plan.step_code.size() << " steps the page would be about " << std::fixed
                          << std::setprecision(0) << mb << " MB, more than a browser loads. Up to about 200000 modules work; "
                          << "for more use tools/movie.py or tools/view.py\n";
            } else {
                if (mb > 20 && !quiet)
                    std::cout << "note: the viewer page is about " << std::fixed << std::setprecision(0) << mb << " MB ("
                              << plan.step_code.size() << " steps); the browser needs a few seconds to load it\n";
                ViewSlides vs;
                vs.all = &sm.slides, vs.step = &chk.slide_step, vs.id = &chk.slide_id, vs.tolerance = so.tolerance;
                std::vector<double> rt;
                std::vector<uint32_t> rm;
                std::vector<float> rx, ry, ra;
                std::vector<uint8_t> rf;
                if (carrying) {
                    for (const RealEvent& e : chk.real_events)
                        rt.push_back(e.t), rm.push_back((uint32_t)e.m), rx.push_back(e.x), ry.push_back(e.y), ra.push_back(e.a), rf.push_back(e.flag);
                    vs.carry = true, vs.real_t = &rt, vs.real_m = &rm, vs.real_x = &rx, vs.real_y = &ry, vs.real_a = &ra, vs.real_f = &rf, vs.pitch = 2 * ph.radius;
                    vs.max_off = chk.max_off;
                    vs.adaptive = adapt, vs.goal = ast.have_to_move;
                    if (chk.real.halted) {
                        vs.stop_t = chk.real.halt_t;
                        vs.stop_why = "module " + std::to_string(chk.real.halt_mod) + (chk.real.halt_off_pivot ? " comes off its pivot" : chk.real.halt_pocket ?
                                      " is wedged between its pivot and the module opposite and does not get out" : " does not get to its site") + ": a real run stops here";
                    }
                }
                write_view(page, plan, pr, summary, view_template, do_forces ? &chk.support : nullptr, std::max(min_support, REPORT_UP_TO), min_support,
                           do_slides ? &vs : nullptr, ginfo.empty() ? nullptr : &ginfo);
                if (!quiet) std::cout << "viewer: " << page << (no_open ? "" : "  (opening it in the browser)") << "\n";
                if (!no_open) open_in_browser(page);
            }
        }
        return (done && (!do_verify || chk.ok)) ? 0 : 2;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << "\n";
        return 1;
    }
}
