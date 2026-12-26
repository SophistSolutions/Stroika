# TODO

**Note:** This file is for **short-term** TODOs only — a scratch list to hand context between work
sessions/machines and to brief agents (human or AI) picking up a task. It is not a roadmap, issue
tracker, or design doc. Prune entries as they're fixed; don't let this grow into a graveyard.

Generally will track stuff here between releases

## Open

- v3.0d27x - at the start
   - **Issues scheduled for this release: milestone 3.0d27** - https://github.com/SophistSolutions/Stroika/milestone/5.
     What follows here has no issue.
   - **First: the downstream apps move to 3.0d26** (LGP 2026-12-26: before really starting on 3.0d27). What the upgrade notes
     miss, or have wrong, gets fixed in Release-Notes.md, as #1386 did for IPAM's trial.
   - **Release regression runs took 0.7-1.9x as long as 3.0d25's, median 1.2** (the final 3.0d26 runs): e.g. Ubuntu 24.04
     638 -> 613 min, 26.04 647 -> 798, native Windows MSYS VS2k26 319 -> 409, MSYS VS2k22 in docker 282 -> 540. Known causes:
       - the tests: a configuration runs 1073 tests in 61 programs, where 3.0d25 ran about 610 in 57 (#1359 reviews them);
       - third-party components, 1-31 minutes of a run where Conan's cache had them, and 107-161 where all were built again:
         WSL, native Windows, and docker with MSYS;
       - several runs at once oversubscribe medusa.
     Next: time one platform alone, with the cache warm, to see what remains.
   - Third-party components and Conan's cache:
       - On Linux and macOS, the cache does not notice a compiler upgraded in place: the digest that identifies a
         configuration (ThirdPartyComponents/CMakeLists.txt) holds the compiler's path, not its version, so components the old
         compiler built are used again (read in the code, not tested). Fix before packages are shared between machines.
       - MSYS and Cygwin builds share no packages, as that digest includes STROIKA_BASH: a native run after the other shell's
         builds every component again, ~110 minutes. Dropping it would share them, but a Cygwin run would then no longer test
         building the components under Cygwin - LGP's call.
       - A tree built with boost 1.92, then updated in place to 1.93, fails to link (undefined boost::charconv::to_chars):
         CMakeCache.txt keeps the old boost_json_DIR. Workaround: `cmake --preset <configuration> -U 'boost*'`. Fix idea: a
         component's install removes its old version's lib/cmake folders, and drops the cached *_DIR.
   - Build and regression logs (LGP 2026-12-23): fewer full paths (24.04's run still had 704 lines with one), and matching
     start and end marks, with times, for each part make builds - libraries, tools, tests, samples - as RegressionTests gives
     its stages. Also, 22.04's docker runs print UTC times labeled "America".
   - Windows-Cygwin's Dockerfile: back to its commented-out nodejs-lts line - Chocolatey's nodejs-lts is 26 now (26.15.1).
   - Performance test: "Read bytes one at a time" warns on every 64-bit VS2022 run (2.05-2.20 times istringstream's time, limit
     1.3; VS2026 0.50). First try StreamReader's own Read1FromCache_, which nothing has called since 7381473ce9, in ReadBlocking
     ()/0 - and delete it if it does not help; then set the limits, provisional now, from the MSVC numbers.
   - Tests:
       - `Frameworks_WebServer.HTTPS_ClosedSocketsStreamSendsNothingToANewConnection_` (#1382) checks nothing on macOS, and at
         times on Windows: it skips itself where a new connection does not get the descriptor just closed. Idea: accept a few.
       - `SystemFirewall_RuleWithoutPorts_` warns in each native Windows run, which is not elevated: skip quietly there.
       - No test checks a name c-ares really looks up. Idea: DNS::CAres and DNS::NativePlatform look up the same one; differences
         only WARN, as they depend on the network.
   - ThreadPool's AbortTask, AbortTasks and Abort_ destroy pending tasks under the pool's lock, as it did a finished one (#1381).
   - Debug::AppearsDuringMainLifetime () is false both before and after main, so code allowed only before it (a constinit sThe)
     cannot assert that. An "after main" test beside it would let each such sThe check - if LGP wants it.

## Watching

Not work items: checks Claude runs (how often, in each) and raises with LGP only when one finds something - so they
never appear in a list of what to do next.

- **WATCH: the release regression results - once or twice a day** (LGP 2026-10-20): raise each new failure with its
  run's GIT COMMIT (it may be fixed already). How: the shared notes' regression-results-share note.

- **WATCH: does CI's Docker start retry ever fire? - the Windows jobs, once or twice a week** (LGP 2026-12-02): their
  "Setup Docker to use ... as data-root" step tries starting Docker up to 5 times (77c8ffb0f9), for GitHub's runner bug
  https://github.com/actions/runner-images/issues/13729. A retry shows in that step's log as "Docker did not start (try
  N)", with Docker's own reason. If none has by 2027-01-02, drop the retry (back to one Start-Service); if one does, keep
  it and read the reason.

- **WATCH: can Windows-VS2k22's WebView2 step go? - at each release** (LGP 2026-11-03): check the two Microsoft reports
  named in that step's comment in Build/Docker/Windows-VS2k22/Dockerfile; once either is fixed, try the image build
  without the step. Last checked 2026-12-26, for 3.0d26: neither is.
