---
paths:
  - "src/sim/**"
---

# Simulation (`src/sim/`): pure and deterministic

- Interface: `sim_step(SimState*, const CommandList*)`. Same state and same commands always give the same result, on every OS and compiler.
- **Not allowed here:** I/O, logging, wall-clock time, SDL headers, rendering, `malloc` or `free`, `float`, or `double`.
- Math is **fixed-point** only, using `core_fx`. Trig comes from lookup tables, and square roots from the exact integer `core_isqrt64`.
- Random numbers come **only** from the seeded PRNG stored in `SimState`.
- Time is counted in ticks (20 Hz). Convert human-readable units from the data tables at load time.
- Memory comes from pools and arenas allocated at match load. Entities are handles (index + generation).
- Data is structure-of-arrays. Systems are plain functions looping over arrays, with hot and cold data kept apart.
- Iterate in a fixed, defined order. Never depend on pointer values, hash-map iteration order, or uninitialized memory.
- The bot and the UI change the sim **only** through commands in the `CommandList`. Nothing writes into `SimState` from outside `sim_step`.
- Every new system comes with unit tests, a scenario test, and a check that the determinism hash still matches.
