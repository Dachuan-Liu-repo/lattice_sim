# lattice_sim

A lattice simulator for rolling magnetic modular robots. Disc-shaped modules change the shape of a structure by rolling around one another, each holding on to one neighbour with a magnet.

![1,008 modules: a block becomes a U](examples/u1000_story.png)

It plans a reconfiguration on a hexagonal lattice, checks every roll and magnet switch against the rules in an event-driven simulator, and replays the run in the browser (`examples/u1000_view.html`). 100,000 modules are planned in under 2 seconds on one core.

This public version contains the planner, the rule-checking simulator and the viewer. The force model, the local motion model and execution with real positions are not included.

## Build and run

```bash
g++ -std=c++17 -O2 src/*.cpp -o lattice_sim
./lattice_sim --n 1000 --view        # about 1,000 modules: a block becomes a U
./lattice_sim --help
```

## Author

Dachuan Liu, University of Michigan. Advisor: Prof. Steven Ceron.

## License

All rights reserved. Public for viewing and reference only; see [LICENSE](LICENSE).
