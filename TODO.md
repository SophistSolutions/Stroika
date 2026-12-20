# TODO

**Note:** This file is for **short-term** TODOs only — a scratch list to hand context between work
sessions/machines and to brief agents (human or AI) picking up a task. It is not a roadmap, issue
tracker, or design doc. Prune entries as they're fixed; don't let this grow into a graveyard.

Generally will track stuff here between releases

## Open

- Document, or reconsider, the practice of #including Stroika/Foundation/StroikaPreComp.h (or
  Frameworks/StroikaPreComp.h) in every .cpp and .h file.

- **plato: finish its Remote-SSH client setup, as `lewis`** (2026-09-19): what is left - test from plato - is in the
  shared notes' ssh-cleanup checklist.

- **Consider dropping ThirdPartyComponents/Origs-Cache, once Conan's cache is vetted** (LGP 2026-11-20): with every
  component through Conan, Conan keeps the archives it builds from, so the per-tree Origs-Cache, written into the source
  tree, may go.

- v3.0d26x - at the start
   - **Issues scheduled for this release: milestone 3.0d26** - https://github.com/SophistSolutions/Stroika/milestone/3.
     What follows here has no issue.
   - **Near the release: build a downstream app - IPAM or WTF - on the CMake build** (LGP 2026-11-22), as a trial of what
     Skel-made apps meet; IPAM's CI then drops its `--env SHLVL=1` (#1258's workaround, its build-N-test.yml:151-157).
   - **Release regression runs take 1.2-1.9x as long as 3.0d25's** (LGP 2026-12-18: fix if it comes before the release; not
     worth delaying it): Ubuntu 22.04 277 -> 461 min, 24.04 638 -> 920, 26.04 647 -> 979, Windows MSYS VS2k26 287 -> 543 (the
     12/17-20 runs, most of them overlapping others on medusa). The CMake build and Conan were to make them faster; from the
     logs (2026-12-20):
       - the tests: a configuration runs 1073 tests in 61 programs, where 3.0d25 ran about 610 in 57; CI's jobs run them in
         1.5-1.9x the time;
       - third-party components: only the macOS run took any from Conan's cache (4 of 12) - every other run built every
         component of every configuration. Linux's containers started with an empty cache until 1ec02982c3 (12/19; a
         volume per test since), and the files in every component's recipe revision changed three times (e5aefc0d99 12/11,
         e6052e0b38 12/19, b6d472349e 12/20), each change rebuilding every component - the Windows images' previous runs
         (12/02-12/08) came before the first. Reuse can only be per configuration (the configuration is a package option),
         and a fresh Conan build of them takes about 1.3x make's (CI, Linux 9 -> 12 min);
       - Build/Scripts/RegressionTests builds all configurations in four passes (libraries, tools, tests, samples), so
         they never overlap - one `make all` per configuration would let them;
       - Linux builds with Unix Makefiles, not ninja.
     Next: run a platform twice with no change under ThirdPartyComponents/ between (none since b6d472349e) - the second
     should take every component from the cache - and time one platform alone.
   - **Keep a release's CI sample apps and logs past GitHub's 90 days** (#1236; LGP 2026-12-18: decide, for 3.0d26 or
     3.0d27): a v3-Release push's artifacts expire 90 days after it (16018179ae). Options: a CI job copying them into a
     draft GitHub Release named from STROIKA_VERSION (written, not committed: drafts would pile up, 4-14 GB each; the job
     needs contents: write; nothing tests it before a release push); a copy to local storage, as a Release-Process.md
     step; or the 90 days. Deadline: 90 days after the 3.0d26 release push.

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
