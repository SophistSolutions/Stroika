# TODO

**Note:** This file is for **short-term** TODOs only — a scratch list to hand context between work
sessions/machines and to brief agents (human or AI) picking up a task. It is not a roadmap, issue
tracker, or design doc. Prune entries as they're fixed; don't let this grow into a graveyard.

Generally will track stuff here between releases

## Open

- document or reconsider the practice of #include Stroika-Frameowkrs-Precome
  Stroika-Foundation-Precompe.h on every cpp and .h file.
  

- **plato: finish its Remote-SSH client setup, as `lewis`** (2026-09-19; the `stroika-dev` account it was to log in as
  was deleted 2026-10-20). Its key and shared ssh files are prepared; what is left - test from plato - is in the shared
  notes' ssh-cleanup checklist. protagoras is already done.

- **Consider dropping ThirdPartyComponents/Origs-Cache, now that Conan caches the components** (LGP 2026-11-20) - once
  Conan's cache is vetted and has been used a while: probably no need for both. With every component through Conan, an
  archive is needed only when Conan builds a package, and Conan can keep that itself (a recipe's source (), done once per
  recipe revision; its download cache) - so the per-tree Origs-Cache, written into the source tree, may go.

- v3.0d26x - at the start
   - **Issues scheduled for this release: milestone 3.0d26** - https://github.com/SophistSolutions/Stroika/milestone/3.
     What follows here has no issue.
   - **String: a UTF-8 (char8_t) rep** (LGP 2026-11-07; may postpone, once discussed) - so a constant u8 string that is not ASCII
     is shared, not decoded and copied: enum names are UTF-8 now (EnumNameText), shared already when ASCII, as nearly all are.
     String.inl's FromStringConstant has the @todo and the design question (a UTF-8 rep cannot index directly).
   - **Near the release: build a downstream app - IPAM or WTF - on the CMake build** (LGP 2026-11-22), as a trial of what
     Skel-made apps meet; IPAM's CI then drops its `--env SHLVL=1` (#1258's workaround, its build-N-test.yml:151-157).
   - **Bring Stroika's singletons to the kThe / sThe rule** (LGP 2026-11-30; Design-Overview.md, "Final Singleton objects") - one
     at a time, to gain experience with it; the container factories last. A probe marking each `constinit` (2026-11-30) compiled
     only `Logger::sThe`; what blocks the rest is noted below:
     - the replaceable ones - `Linguistics::MessageUtilities::Manager::sThe` (its `Sequence` of reps),
       `IO::FileSystem::AppTmpFileManager::sThe` (its `filesystem::path`, and the directory its constructor creates),
       `DataExchange::InternetMediaTypeRegistry::sThe` (a `Synchronized`, held by reference under
       `qCompilerAndStdLib_reflection_static_member_type_instantiated_while_incomplete_Buggy`): `constinit`, their state in a rep
       held by `shared_ptr`, made on first use; and `Execution::IntervalTimer::Manager::sThe`, which needs only a `constexpr`
       constructor. Each `operator=` keeping its promises (internally synchronized; work under way finishes with the old value);
     - those configured in place (`operator=` deleted) - `Execution::Logger::sThe` (`constinit` as it is),
       `Execution::SignalHandlerRegistry::sThe` (its handler `Mapping`), `Execution::Thread::IndexRegistrar::sThe`: `constinit`,
       their state in a rep set once, on first use;
     - `IO::Network::DNS::kThe` -> `DNS::sThe` (`constinit`; assigning replaces the resolver), with #1277's `DNS::Ptr` rework;
     - the `kThe` objects that are not `constexpr`: the exceptions' (`EOFException::kThe`, ...) cannot be before C++26's
       `constexpr` `std::exception`, so are documented as not for use before `main ()`; `UTFConvert`'s and the rest: `constexpr`
       where they can be, else documented so too;
     - Led's `Get ()` singletons (GDI's `Globals` and `IME`, `IdleManager`, `EmbeddedObjectCreatorRegistry`, `Led_URLManager`,
       `CommandNumberMapping`) -> `sThe`;
     - last: each container factory's `Default ()` / `Register ()` -> a `constinit` `sThe`.

## Watching

Not work items: checks Claude runs (how often, in each) and raises with LGP only when one finds something - so they
never appear in a list of what to do next.

- **WATCH: the release regression results - check once or twice a day** (LGP 2026-10-20) for new failures, and raise
  each with its run's GIT COMMIT (it may be fixed already). Where they are, the one-command scan, and the known-benign
  warnings: the shared notes' regression-results-share note.

- **WATCH: does Node 26 stop Windows CI's HTMLUI failures?** Every build image moved to Node 26 on 2026-10-20 for
  them: "Error 127" at Samples/HTMLUI/QuasarBasedHTMLApp/Makefile:60, its Build.txt ending in "Build succeeded" then
  libuv's "Assertion failed: !(handle->flags & UV_HANDLE_CLOSING)" - Node aborting on exit
  (https://github.com/nodejs/node/issues/56645). Seen on Node 24 2026-10-05, 10-09 and 10-20, always
  windows-vs2k26-msys-x86_64-Release; 26 fixing it rests on one report that 26.5 did not reproduce it. If it recurs on
  26, retry `npm run build` once at that Makefile line. Drop this entry if CI stays clean to the 3.0d26 release. Once
  26 is LTS (expected late 2026-10), Windows-Cygwin's Dockerfile goes back to its commented-out nodejs-lts line.

- **WATCH: does installing WebView2 first stop the VS 2022 docker image's intermittent save failure? - each Windows
  image run** (LGP 2026-11-03) Windows-VS2k22/Dockerfile installs the current Edge WebView2 before VS, so the VS
  installer's own 131.0.2903.86 - and the background update whose download, if the install step ends during it, leaves
  a layer docker cannot save - never happens. In each vs2k22 job's install step log, the updater lines should show no
  install. If the step still fails with hcsshim::ImportLayer (0x3), read that log: was the updater still downloading (a
  `DoDownloadPackage` with no `[Running installer]` after it)? Now and then, check the two Microsoft reports linked in
  that WebView2 step's comment for replies: once either is fixed, try the build without the step. Drop the logging and
  this entry if CI stays clean to the 3.0d26 release.
