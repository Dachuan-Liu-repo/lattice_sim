# lattice_sim

A simulator for rolling magnetic modular robots. Disc-shaped modules change the shape of a structure by rolling around one another, each holding on to one neighbour with a magnet.

## 968 modules: one connected net becomes one connected U

**[Open the interactive page](https://dachuan-liu-repo.github.io/lattice_sim/connected_968.html)** (play, pause, drag the time, change speed, zoom)

![968 modules](examples/connected_968.png)

All 968 modules start as one connected net of chains. The net splits into 38 groups. One group builds the middle of the U first; every other group gathers into a cluster, walks to the end of the wall that stands, bridges to it, and its modules roll along the wall to extend it. Every roll is executed with magnet and friction forces and real positions, and the plan is redone from where the modules really are. At the end all 968 target sites are filled and the structure is again one connected piece.

## 100,000 modules on the lattice

**[Open the interactive page](https://dachuan-liu-repo.github.io/lattice_sim/lattice_100000.html)** (47 MB, takes a few seconds to load)

![100,182 modules](examples/lattice_100000.png)

A block of 100,182 modules becomes a U: 15.8 million rolls and 11 million magnet switches, planned in under 2 seconds on one core. This run uses the lattice model only, without forces.

## This repository

It contains the lattice planner, the event-driven simulator that checks every roll and magnet switch against the rules, and the browser viewer. The force model, the motion model and execution with real positions are not included. The physical parameters in the code are example values.

```bash
g++ -std=c++17 -O2 src/*.cpp -o lattice_sim
./lattice_sim --n 1000 --view
```

## Author

Dachuan Liu, University of Michigan. Advisor: Prof. Steven Ceron.

## License

All rights reserved. Public for viewing and reference only; see [LICENSE](LICENSE).
