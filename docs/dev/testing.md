# Testing

What the automated tests cover, how to run each group, and what to do when one fails. Commands are run from the
repository root; unit tests always through `ctest` (it sets the private config dirs, buses and environment each
test needs).

| Group | Command | Time | Where |
|---|---|---|---|
| Unit tests (incl. short physics and soak) | `./snowfall.sh test` | ~15 s | host build |
| Long physics runs | `./snowfall.sh test soak` | ~1 min | host build |
| Overlay performance, real GPU | `./snowfall.sh test perf` | ~1 min | nested KWin on the host |
| Overlay performance, no GPU | `./snowfall.sh test perf cpu` | ~2 min (+ build) | dev container (CI) |
| Overlay engine end-to-end | `./snowfall.sh test --overlay` | a few min | dev container (CI) |
| Nested KWin smoke, hot reload, effects (colour, glow, fireflies) | `./snowfall.sh test --nested` | ~2 min | nested KWin on the host |

## Physics invariants (`tests/physics/test_physics.cpp`)

`tests/physics/world.h` builds randomized but **seeded** desktops: 1–3 screens of different sizes and offsets
(floating panels, fullscreen-hidden screens), windows that open, close, jump, are dragged, shaken, resized (also in
sub-pixel steps), raised and moved to other desktops, plus *shake all*, *clear*, settings changes with extreme values
(every setting at its minimum, maximum, default or random), monitor changes, frame rates from 30 to 240 Hz and
stalls. After **every frame** it checks:

- **Snow is conserved.** `Simulation::budget()` (`SnowBudget`) books the only source (fresh flakes landing, volume
  × *Accumulation*) and every sink (melted, loose snow that fell past the bottom, cleared on purpose: *clear*,
  a maximized window, the ground turned off / cut / over its maximum). Snow lying in drifts plus snow carried by
  loose grains must equal the start + sources − sinks (0.2 % float tolerance). Moving snow between drifts —
  settling, spilling, shaking off, landing again — must not change the total, so snow appearing from nowhere
  (loose snow multiplied by *Accumulation*, 1.4.1) or vanishing without a reason fails here. Powder grains are
  whole, so `rounding` (spawned − spilled volume) is booked separately and must stay small next to what was
  spilled.
- **Drifts** never exceed *Max drift height* (ground: *Max ground height*), never hold NaN or negative heights,
  and are exactly as wide as their window (columns = ⌈width / 2 px⌉).
- **Particles**: no NaN/inf position, speed, size or volume; falling flakes = density × screen area; loose grains
  ≤ `Simulation::MaxLoose`.

Targeted scenarios in the same file:

- `coveredEdgesGetNoSnow` — on static random layouts, no snow lies further than 80 px (settling creep) under the
  window that covers an edge.
- `shieldedWindowGetsNothingThroughTheOneAbove` — a window under a wider one gets nothing through it, whether the
  upper drift is filling or full (the 1.4.1 funnel bug, and flakes engulfed by a growing drift).
- `driftComesDownWhole` — closing, *shake all* and narrowing turn the whole drift into flying powder at every flake
  size and drift height (within the statistical spread of whole grains).
- `fullLoosePoolKeepsTheBudget`, `subPixelResizeKeepsTheDriftWithinTheWindow`, `sameSeedSameWorld`.

`tests/test_drift.cpp` checks the same at the drift level: what leaves a drift by settling, shaking or narrowing is
exactly its spills.

**A failure** names the row (`randomScenarios(seed-17)`), the simulated time and the first broken invariant, e.g.
`t=4.190 s: window 3: drift 550.25 px wide on a 549.625 px window`. Runs are deterministic, so the same row fails
the same way every time: fix the cause, never the seed. To get more seeds locally:
`SNOWFALL_PHYSICS_SEEDS=2000 ctest --test-dir build -R test_physics --output-on-failure`.

## Soak (`tests/physics/test_soak.cpp`)

One realistic desktop (two monitors, windows coming and going, drags and shakes) for a long simulated time,
stepped as fast as the CPU allows (no real waiting). Every frame keeps the invariants above; over the run:

- the loose pool stays under its cap and the flake storage does not keep growing;
- only open windows (or windows waiting on another desktop) are tracked; closed ones are forgotten;
- resident memory grows by less than 16 MiB after the first minute;
- at the end a frame takes less than 2× the time of a **fresh** simulation with the same desktop (the two are stepped
  interleaved, so a busy machine slows both alike), and no simulated minute averages over 4 ms per frame.

`test_soak` (3 simulated minutes, ~1 s) runs with the unit tests. The long variants live in the `soak` CTest
configuration, so plain `ctest` (also in the distro package builds) skips them:

```bash
./snowfall.sh test soak                       # = cd build && ctest -C soak -L soak --output-on-failure
```

Expected: `100% tests passed, 0 tests failed out of 2` (`test_physics_many`: 400 desktops; `test_soak_long`:
30 simulated minutes, prints one line per minute and the slowdown against the fresh world, about 1.4×).

## Overlay performance gate (`tests/perf/`)

`tests/perf/overlay-gpu.sh` starts `snowfall daemon` (default snow settings, two ordinary windows), lets it settle
for 15 s, samples its CPU time for 20 s from `/proc/<pid>/stat` and reads the frame rate from `snowfall stats`.

| Mode | Where | Surfaces | Limits (defaults) | Measured 2026-12-25 |
|---|---|---|---|---|
| `gpu` | nested KWin window with its own Xwayland, host GPU | `x11`, `layershell` | CPU ≤ 8 % of a core, ≥ 50 fps, renderer `gpu` | x11: 2.7–3.8 % CPU at 60–95 fps (host under heavy parallel load; ~1 % when idle); layershell skipped (host build without LayerShellQt) |
| `cpu` | dev container, llvmpipe | `x11` (Xvfb + xfwm4), `layershell` (KWin `--virtual`) | CPU ≤ 60 %, ≥ 20 fps | x11: 13–16 % CPU, 55–57 fps; layershell: 25–29 % CPU, 56 fps |

Override with `SNOWFALL_PERF_MAX_CPU`, `SNOWFALL_PERF_MIN_FPS`, `SNOWFALL_PERF_WARMUP`, `SNOWFALL_PERF_SAMPLE`;
pick surfaces with arguments (`tests/perf/overlay-gpu.sh gpu x11`). Results: a `perf:` line per surface and
`perf-<surface>.json` / `stats-<surface>.json` / `daemon-<surface>.log` in `build/perf-gpu/` (gpu) or
`build-ct/perf-cpu/` (cpu). CI runs the `cpu` mode in the e2e job, with one retry.

**Safety of the gpu mode** (it runs next to the live Plasma session):

- everything runs inside `tests/nested/run-nested.sh`: private D-Bus, private runtime dir (a short `/tmp/sf-perf.*`
  linked from the work dir), private config and HOME; the KWin effect is off in the nested KWin;
- the daemon gets `WAYLAND_DISPLAY` = the nested socket (checked to be a plain name in the private runtime dir), and
  for `x11` a `DISPLAY` only if that X socket **did not exist before** the nested KWin started **and** its listening
  socket is held by the nested KWin's own Xwayland (`/proc/net/unix` inode ↔ the Xwayland child's fds; a read-only
  `xprop` probe starts Xwayland first). Otherwise the run refuses: `FAIL: … refusing to measure`;
- the daemon's control channel must be a private socket (a runtime path too long for it would fall back to a name
  shared by the whole user — refused), so `snowfall on/stats/quit` reach only this daemon;
- only processes the scripts started (by PID) are stopped; the nested KWin and its bus services are cleaned up by
  `run-nested.sh` (it stops only processes with this run's `XDG_CONFIG_HOME`).

**If it fails:** look at the `FAIL:` line. Over the CPU limit or under the fps limit: compare with the numbers above
on an idle machine (other builds and tests running in parallel raise the CPU share), then profile the daemon
(`perf top -p <pid>` in the nested session). `renderer is software` in gpu mode: the nested KWin could not use the
GPU (check `build/perf-gpu/kwin.log`).

## Release gate (`./snowfall.sh test release`)

Run before every tag; the release is published only when it ends with `all green`. Unlike CI it never retries:
every end-to-end suite runs `SNOWFALL_RELEASE_RUNS` times (default 5) and a single failure fails the gate — a
"flaky" test is a timing bug until proven otherwise (the X11 late-window-manager bug hid behind a CI retry).

| Step | What |
|---|---|
| `hygiene` | no secrets, keys, `builds/` or local dev files tracked; no forbidden words (other projects' names, personal paths) — the list is the local file `~/.runtime/snowfall/forbidden-words`, one per line, never committed; tree committed; `CHANGELOG.md` has the version without TODO |
| `translations` | every UI string has a Ukrainian translation |
| `unit`, `soak` | ctest, and the long physics runs (fireflies included: they must stay in the air of their screen) |
| `nested` | the KWin effect in a nested KWin: drifts, shaking, hot reload; a chosen colour reaches flakes and drifts, fireflies glow and never land (`tests/nested/effects.sh`) |
| `overlay` | x11, sway, kwin, multimon-x11/sway/kwin, hyprland — each N times; x11, sway and hyprland also check that fireflies glow and settle nowhere |
| `sources` | window-source suites against live compositors, N times |
| `updates` | updater end-to-end against a fake GitHub, every package kind |
| `perf-cpu`, `perf-gpu`, `perf-gpu-fireflies` | overlay CPU share and fps in a container (llvmpipe) and in a nested KWin on the GPU; the last one with the heaviest look (`SNOWFALL_PERF_LOOK=fireflies`: full glow, a halo pass over every flake) |
| `build`, `no-test-build` | every package; none of them contains the updater test build |
| `packages` | clean install, upgrade from the previous release, render smoke, per distribution |
| `windows` | build, unit tests, end-to-end and installer checks in the Windows VM |

`SNOWFALL_RELEASE_SKIP="windows perf-gpu"` leaves steps out; they are listed as skipped and the release notes must
say what was not checked. Takes about an hour and a half.
