# P01 — CI on macOS

Status: done (2026-11-29). Approved by the composer.

## Goal

Every pull request and every push to `main` is built and tested on a macOS arm64 runner, so the composer no
longer has to check by hand that the project builds and that the automated tests pass.

## Design

- `.github/workflows/ci.yml`, triggers `pull_request` and `push` to `main`, runner `macos-26` (arm64, as the
  development Mac).
- `cmake/fetch-dependencies.sh` is the one place that pins and fetches `.dependencies/`:
  - Tracktion Engine `8032dfed601176ac3fbf25b4f08ca298c54835ce` with its JUCE submodule
    `7ff644f65d7daa1428c34b9738ebb5c449dc9172`;
  - ARA SDK `releases/2.3.0` (`0005c532bb03eb210e7bb490329fc6d7ba1792c7`) with `ARA_API` and `ARA_Library` only;
  - melatonin_blur `fcc18578d9db3f9400c74ee1bb2eb1070ee959f9` (required by the style kit).
  It fails if a checked-out commit differs from its pin.
- `actions/cache` for `.dependencies/` (key: hash of the script) and for the compiler cache (`ccache`).
- Configure as in `Research/TracktionProbe/README.md` (Debug, `JUCE_SOURCE_DIR` from the Tracktion submodule,
  `TRACKTION_ENGINE_SOURCE_DIR`, `ARA_SDK_DIR`), build, then `ctest --output-on-failure -LE "needs-"`.
- On failure the ctest log is uploaded as an artifact.

## Constraints

- Never use `/Users/arcy/dev/JUCE`. No patch to JUCE or Tracktion.
- No test is deleted, weakened or made to pass without running. A test the runner cannot run gets an explicit
  ctest label in `CMakeLists.txt`; local `ctest` still runs it.
- No application source change.

## Tests excluded from CI

| Label | Tests | Reason |
| --- | --- | --- |
| `needs-melodyne` | `AraUI`, `AraPlayback`, `TracktionAra` | Melodyne (third party) is not installed |
| `needs-realtime` | `PlaylistTiming` | All playlist playback checks (D53): they need a message-thread timer close to wall time. The virtual runner failed "No block plays past its end" twice and "Adjacent entries play in order" twice (the second time stopped at beat 8.17); a CPU-throttled local run fails "Every entry plays in order". Not determined whether a loaded Mac can show the same in the app. Approved by the composer. |

Confirmed by the runs:

- No registered test opens audio hardware or a third-party VST3/AU instrument: playback tests use the hosted
  software device. The native modes (`--hosted`, `--recording`, `--punch`, `--loopback`, `--native-instruments`,
  `--ui-performance`) are not registered in ctest.
- `ProjectSession` (menu anchoring) and `D63Lanes` put windows on the desktop; the runner provides a window
  server, so no `needs-display` label was needed.
- The checks that can skip themselves inside a passing test reported no "SKIPPED" line in the final run.
- Any further exclusion is added here with the failing output that justifies it, and told to the composer.

## Found by the first runs

- The runner is slow and virtual: CI builds Debug with `-O1` (assertions on).
- Tests that assumed one short message pump (chord dialog, preset alerts) now wait for the window, bounded.
- The large rack window is clamped to the runner's screen: the grid is compared with the viewport's visible area.
- `ProjectSession` read two projects from the ignored `Examples/`. Cleaned copies (no third-party plugins,
  device names or author) are in `Tests/Fixtures/`; the composer approved publishing them.
- `BouncePlayback` did not deliver Tracktion's posted track-name tidy-up, which on a slow machine became an
  undo step of its own; the test now delivers it, as the running app does (not tried in the GUI).
- `GlueUI` waited too little for the posted glue render, and pending fixture work became an unnamed undo step
  above "Glue"; the test now waits and delivers it first.
- `BounceUI` showed the same unnamed undo step and assumed that a click is delivered within 50 ms; the test
  now waits for each click's effect and delivers pending work before the "Replace part" bounce.
- The `needs-melodyne` label drops all of `AraUI` from CI, including its checks that do not need Melodyne.

## Acceptance

1. A trial pull request shows a green run.
2. A deliberately broken test pushed to that pull request shows a red run; the break is then removed.
3. `ctest -N -L needs-` lists exactly the excluded tests.
4. `AGENTS.md` says a task is closed only with green CI, in addition to the manual checks already required.

## Evidence (2026-11-29, pull request 8)

- Green: runs on `92f1954`, `af07752` and `af1afb6` (58/58).
- Red: `edd2d92` broke `PlaybackStartup` on purpose; the run failed with its message. Removed in `af1afb6`.
  The same run also failed `BounceUI` (see above), fixed in the same commit.
- `ctest -N -L needs-`: `AraUI`, `PlaylistTiming`, `AraPlayback`, `TracktionAra`.

## Metrics

| | Before | After |
| --- | --- | --- |
| Automated build and test per PR | none (run by the agent on the Mac) | 11 min 19 s with caches (build 1 min 19 s, tests 8 min 42 s); about 23 to 29 min cold |
| Tests run automatically | 0 | 58 of 62 |
| Local build (incremental, `--parallel 8`) | 12 s | unchanged |
| Local `ctest`, serial | 61/61 passed, 296 s, Melodyne installed | 62/62 passed, 288 s, Melodyne installed |

## Remaining risks

- Several UI and playback tests depend on wall-clock waits; those found were fixed, others may still fail
  intermittently on the runner.
