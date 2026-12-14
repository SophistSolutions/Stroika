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
   - **String: a UTF-8 (char8_t) rep** (LGP 2026-11-07; may postpone, once discussed) - so a constant u8 string that is
     not ASCII is shared, not decoded and copied. String.inl's FromStringConstant has the @todo and the design question
     (a UTF-8 rep cannot index directly).
   - **Near the release: build a downstream app - IPAM or WTF - on the CMake build** (LGP 2026-11-22), as a trial of what
     Skel-made apps meet; IPAM's CI then drops its `--env SHLVL=1` (#1258's workaround, its build-N-test.yml:151-157).
   - **Callers of the policy-free Iterable::Apply that need order, or share state** (LGP 2026-12-13): its doc leaves it
     free to choose any policy - parallel, or unsequenced (SIMD) - though it runs eSeq today (the @todo in Iterable.inl's
     Apply). Of the ~42 callers passing a lambda, one that needs order (JSON Patch applies its operations in turn; String's
     Join) passes eSeq; one that only shares state - a counter - takes an atomic, or eSeq where that is simpler; not a
     lock, which the unsequenced policies forbid. Find them with
     `grep -rn -E '(\.|->|\b)Apply \(\[' Library/Sources Tools Samples | grep -v SequencePolicy`, plus lambdas passed by name.
   - **Execution::SequencePolicy: consider ePreferParallel / eParallelCapable in place of ePar** (LGP 2026-12-13) - a caller
     saying its function may run in parallel, the implementation choosing whether to; and then perhaps eSeq as the default.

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

- **WATCH: the VS 2022 docker image's intermittent save failure - each Windows image run** (LGP 2026-11-03):
  Windows-VS2k22/Dockerfile installs the current Edge WebView2 before VS, so the VS installer's own background update -
  which can leave a layer docker cannot save - never runs. In each vs2k22 job's install step log, the updater lines
  should show no install. If the step still fails with hcsshim::ImportLayer (0x3): was the updater still downloading (a
  `DoDownloadPackage` with no `[Running installer]` after it)? Now and then, check the two Microsoft reports linked in
  that step's comment: once either is fixed, try the build without the step. Drop the logging and this entry if CI stays
  clean to the 3.0d26 release.
