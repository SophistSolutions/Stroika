# TODO

**Note:** This file is for **short-term** TODOs only — a scratch list to hand context between work
sessions/machines and to brief agents (human or AI) picking up a task. It is not a roadmap, issue
tracker, or design doc. Prune entries as they're fixed; don't let this grow into a graveyard.

Generally will track stuff here between releases

## Open

- v3.0d26x - at the start
   - **Issues scheduled for this release: milestone 3.0d26** - https://github.com/SophistSolutions/Stroika/milestone/3.
     What follows here has no issue.
   - **Near the release: build a downstream app - IPAM or WTF - on the CMake build** (LGP 2026-11-22), as a trial of what
     Skel-made apps meet; IPAM's CI then drops its `--env SHLVL=1` (#1258's workaround, its build-N-test.yml:151-157).
   - **Release regression runs take 1.2-1.9x as long as 3.0d25's** (LGP 2026-12-18: fix if it comes before the release; not
     worth delaying it): Ubuntu 22.04 277 -> 461 min, 24.04 638 -> 920, 26.04 647 -> 979, Windows MSYS VS2k26 287 -> 543 (the
     12/17-20 runs, most of them overlapping others on medusa). The CMake build and Conan were to make them faster; from the
     logs (2026-12-20/21):
       - the tests: a configuration runs 1073 tests in 61 programs, where 3.0d25 ran about 610 in 57; CI's jobs run them in
         1.5-1.9x the time;
       - third-party components: every run built every component until the cache worked. It does now (2026-12-21): Ubuntu
         26.04's run at e06d5df456, with nothing under ThirdPartyComponents/ changed since its previous run, took its whole
         third-party stage in 19 minutes for 29 configurations - every component "Already installed!" from Conan's cache;
       - Linux builds with Unix Makefiles, not ninja - which measured no faster (2026-12-21: one g++ Release configuration,
         its four passes at -j4, two rounds each - make 2403 and 2387 s, ninja 2255 and 2397 s).
       - several runs at once oversubscribe medusa (2026-12-21: four runs plus agents, load 49-62 on 32 cores).
     Next: time one platform alone, with the cache warm, to see what remains.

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

- **WATCH: Windows CI's HTMLUI failures, on Node 26**: "Error 127" at Samples/HTMLUI/QuasarBasedHTMLApp/Makefile:60
  after "Build succeeded" - Node aborting on exit (https://github.com/nodejs/node/issues/56645), last seen on Node 24. If
  it recurs on 26, retry `npm run build` once at that Makefile line. Drop this entry if CI stays clean to the 3.0d26
  release. Once 26 is LTS, Windows-Cygwin's Dockerfile goes back to its commented-out nodejs-lts line.

- **WATCH: can Windows-VS2k22's WebView2 step go? - at each release** (LGP 2026-11-03): check the two Microsoft reports
  named in that step's comment in Build/Docker/Windows-VS2k22/Dockerfile; once either is fixed, try the image build
  without the step.
