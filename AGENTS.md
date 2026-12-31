# AGENTS.md

This file provides guidance to agents when working with code in this repository.

## What this is

Stroika is a modern, portable C++20+ application framework (a layer over the standard library):
a **Foundation** (containers, strings, streams, networking, crypto, data-interchange, etc.) plus a
series of domain-specific **Frameworks** (web server/services, auth, system performance monitoring,
UPnP, Modbus, a rich-text editing framework "Led", etc). This is the `v3-Dev` branch (unstable,
requires C++20+); `v2.1` (C++17+) and `v2.0` (C++14+) are older stable branches maintained separately.

Each major release targets one C++ standard: v3 C++20, the next (v.NEXT) C++23, the one after C++26 - loose plans, and what
v3 deferred, are in the v3 roadmap (https://github.com/SophistSolutions/Stroika/discussions/120). **A newer standard's feature
is used only feature-tested, with a path that works on the oldest supported toolchains too** (g++ 11, clang 15 with libc++ 15,
VS2022) - as `Common::StdCompat` provides `expected` - so C++26 reflection, say, can be one implementation, never the only
one, until Stroika targets C++26.

Full narrative docs live in `Documentation/` (see especially `Design-Overview.md`, `Patterns.md`,
`Thread-Safety.md`, `Building-Stroika.md`). This file only covers what's needed for day-to-day work.

## Working ON Stroika, or WITH it?

Most of this file is for developing Stroika itself - a session whose workspace is this Stroika checkout. An agent in a
project built on Stroika (its copy usually at `ThirdPartyComponents/Stroika/StroikaRoot`, as Skel sets up a project) gets
this file too, whenever it reads Stroika's sources. There:
- Use "What this is", "Build system" (to build it), and "Architecture" with its "Design conventions" - how Stroika's
  APIs work.
- Do not edit Stroika's files: a fix belongs in Stroika, and a local edit is lost or conflicts at the next Stroika upgrade.
- A Stroika bug: file an issue on SophistSolutions/Stroika with the analysis (a patch welcome; in the next release's
  milestone, where you can set one), and work around it in the project meanwhile, citing the issue.
- The rest - "Shared dev boxes", "Commits", "Issues", "Downstream projects", "Changing things", "Working with LGP", and
  TODO.md (Stroika's own work list) - is for working ON Stroika.

## Build system

Stroika builds with CMake (since v3.0d26: #1157) - each configuration described by Stroika's own `configure` script, and
the build run by `make`'s targets (the top `Makefile`). It is **slow** — a full build of one configuration takes 10-20
minutes, so always pass `-j`.

### One-time setup
```bash
Build/Scripts/MakeBuildRoot     # the build root, IntermediateFiles/ (--help: elsewhere); make (but make help) and configure stop without one
make check-prerequisite-tools   # verify required tools are installed
make default-configurations     # create default named configurations under IntermediateFiles/ConfigurationFiles/*.xml
```
Configurations are named, XML-described build variants (compiler, flags, feature flags for optional
components like boost/openssl/sqlite/mongocxx/etc). List them with `make list-configurations` /
`make list-configuration-tags`. **Never hand-edit a `ConfigurationFiles/*.xml` file** (in the build root, IntermediateFiles/) — amend the
`configure` command line stored as the first element of the file and re-run it: `make CONFIGURATION=X reconfigure`
(`make reconfigure` re-runs every configuration's).

### Building
```bash
make all -j8                            # build everything, all configurations
make CONFIGURATION=Debug all -j8        # build just one configuration
make CONFIGURATION=Debug libraries -j8  # just the Stroika libraries
make CONFIGURATION=Debug samples -j8    # sample apps
make TAGS=Unix all -j8                  # build all configs tagged "Unix"
```
Intermediate objects go to `IntermediateFiles/{CONFIGURATION}/`; final libs/executables to
`Builds/{CONFIGURATION}/`; configurations to `IntermediateFiles/ConfigurationFiles/` - the build root, IntermediateFiles/,
says where (an out-of-source build: `Documentation/Building-Stroika.md`, "Relocating build output"). In makefiles
use `$(StroikaBuildsRoot)`, `$(StroikaIntermediateFilesRoot)`, `$(StroikaConfigurationFilesDir)` - never
`$(StroikaSourceRoot)Builds/` and the like.

Each configuration builds in `IntermediateFiles/{CONFIGURATION}/CMake`, with its CMake preset (`CMakeUserPresets.json`,
written as the configuration is applied - by any make target for it, or `make apply-configurations`): `cmake --preset
Debug` then `cmake --build --preset Debug -j8` builds as `make CONFIGURATION=Debug all -j8` does. It is one CMake
project - its configure step builds the third-party components first - so an IDE reading the presets (Visual Studio's
File > Open > Folder, VS Code's CMake Tools) sees every source file, test and sample. Without make, a build stops while
its configuration has changed since it was applied, saying how to apply it again (CMakeLists.txt). Its generator is
configure's `--cmake-generator` - `ninja`, `msbuild` or `make`; by default ninja with Visual Studio, else make - and a
change starts that configuration's build afresh; `make` prints it as the build starts. CMake tracks header dependencies:
a header edit recompiles what includes it.

### Testing
```bash
make CONFIGURATION=Debug run-tests -j8                 # build + run all regression tests for one config
make run-tests                                         # all configurations
VALGRIND=memcheck make CONFIGURATION=Release run-tests # under valgrind - a Release build; Debug takes hours (Documentation/Debugging.md)
```
Regression tests live under `Tests/<NN>/` (numbered directories, each a single `Test.cpp`, built by
`Tests/CMakeLists.txt`). Each test file's purpose is documented
in a `//  TEST    <Namespace::Path>` comment near the top (e.g. `Tests/01/Test.cpp` is
`Foundation::Caching`). To build/run **one test in isolation** (once the configuration has built):
```bash
cmake --build --preset Debug --target Test07 -j8     # a sample or tool by its name too: Containers, HTMLViewCompiler
./Builds/Debug/Tests/Test07                          # or, as run-tests runs it: ctest --preset Debug -R '^Test07$'
```
(substitute the test number). `TEST_FAILURES_CAUSE_FAILED_MAKE=0` lets `run-tests` continue past
failures like `make -k`.

Tests are numbered in their areas' order (`Tests/Tests-Description.txt`). A new test may take the next free number, out of
order, for a small diff - then a follow-up commit, before the release, renumbers them back into order
(`Tests/Scripts/RenumberRegressionTests`, which touches the files it moves: a move keeps their timestamps, and the build keeps
objects by test number, so it would run the old tests under their new numbers - `touch` a test moved by hand too).

**Point at a test by name, never by number** - numbers change when tests are renumbered: a whole test by its area, as
`Tests/Tests-Description.txt` names it (`Foundation::Execution::Threads`, "the Threads test"), one test by its gtest name
(`Foundation_Execution_Threads.SynchronizedSequence_CopyReadElsewhereWhileWritten_`, which `--gtest_filter` takes). A number only
where a command or a path needs one.

**Bug fixes: test-first is good practice, not a rule**: write the regression test and watch it FAIL on the unchanged
code, then fix - a test written after the fix only proves the fixed code does what it does. Skip it for good reason, and
say so. Choose assertions that observe what was actually broken (a defect that shows only walking backward needs a test
that walks backward).

Reading results:
- Build `Debug` when the only question is "does it compile"; Release only when timing matters (the performance
  test, `Foundation::PERFORMANCE`).
- Report warnings as well as errors for every verification build, even a one-test rebuild: the builds are otherwise
  warning-clean, so any warning is new.
- `run-tests`' exit code proves nothing (`TEST_FAILURES_CAUSE_FAILED_MAKE=0`), and gtest's `[  FAILED  ]` misses harness
  deaths (`FAILED: SIGNAL= SIGSEGV`, `FAILED: std::terminate () called`), tests that never ran (a loader error, a failed
  copy) and crashes before the test framework starts (no output at all). Count each executable's `[  PASSED  ]` line
  against the tests run; zero PASSED is never a pass.
- `./configure --no-third-party-components` also drops googletest, and a test built without it is a STUB: it prints
  `[  PASSED  ]` and exits 0, having run nothing. For a quicker scratch configuration drop the slow components instead
  (`--mongo-cxx-driver no`, perhaps `--OpenSSL no`), or add `--googletest use` back.
- To chase a failure in one named configuration, first run that build tree's existing `Builds/<CONFIG>/Tests/TestNN`
  binaries, then compile a one-file probe with its exact flags (building `--target TestNN --verbose`, as above, after
  touching its `Test.cpp`, shows the commands; pkg-config under `Builds/<CONFIG>/lib/pkgconfig` gives the flags) - rather
  than rebuilding Stroika.

### Continuous integration
`.github/workflows/build-N-test.yml` builds and runs the regression suite on push, across Linux
(several gcc versions), Windows (VS2022/VS2026 × cygwin/msys), and macOS/XCode — so it covers
compilers no single dev box has. **The repo is public, so results are readable with no token and no
`gh` install**, just curl:
```bash
curl -s "https://api.github.com/repos/SophistSolutions/Stroika/actions/runs?branch=v3-Dev&per_page=1"
curl -s "https://api.github.com/repos/SophistSolutions/Stroika/actions/runs/<id>/jobs"
```
Two things to check before concluding a change is covered:
- `build-N-test-Matrix.json` gates most entries with `"run_on_branch": "v3-Release"`, so a push to
  `v3-Dev` runs only the subset marked `"always"`. Read the job list, don't assume the matrix.
- Compare the run's `head_sha` against local `HEAD` — unpushed commits have obviously not been tested,
  and that is the common case mid-session.

That public access covers run/job *status* only. **Logs and artifacts need `actions:read`** and return
401/403 unauthenticated; the credential is usually already on the dev box in Git Credential Manager, so
there is no token file to find and nothing to paste:
```bash
CFG=$(mktemp)   # --config so the token never reaches a command line or the process list
printf 'header = "Authorization: Bearer %s"\n' \
  "$(printf 'protocol=https\nhost=github.com\n\n' | git credential fill | sed -n 's/^password=//p')" > "$CFG"
curl -sL --config "$CFG" ".../actions/jobs/<job_id>/logs" -o out.log
curl -sL --config "$CFG" ".../actions/runs/<run_id>/artifacts"     # then archive_download_url
rm -f "$CFG"
```
For a CRASH the job log is nearly useless — it prints only `FAILED: SIGNAL= SIGSEGV`. The
`Log Data (<job>)` artifact is what you want: CI configures `--trace2file enable`, so it holds a
per-test `tmp/TraceLog_TestNN_PID#….txt` whose tail names the last function entered.

**Read every job before calling a failure toolchain-specific.** The matrices run with
`fail-fast: false` (since ee57c38953), so one failing job no longer cancels its siblings - their
results are there to compare, and a job that WAS cancelled (e.g. by a newer push) is still not a
passing job. The OS matters as much as the compiler version: an Aug 2026 miscompile hit ubuntu-24.04's
g++-14 while ubuntu-26.04's g++-14 was clean.

**`make lint`** runs the checks a build does not, each where it applies to the configuration's compiler:
`Build/Scripts/CheckSelfContainedHeaders` for each, `RunClangTidy` (the checks `.clang-tidy` names) for g++ and clang++,
`CheckMSVCClassLayouts` for MSVC. CI runs it on each platform - jobs `lint (Linux)`, `lint (macOS)`, `lint (Windows ...)`,
on v3-Release and in a run by hand with run_all, not on each push - as do the release regression runs; a finding fails it.
Run it on a configuration built in full (some sources include files the build generates): `make lint CONFIGURATION=Debug`
(`CLANG_TIDY=` names the clang-tidy, `LINT_FILES=` a regex of paths to check), or one check alone:
`Build/Scripts/RunClangTidy --configuration Debug`, with a regex to check only some sources.

This is NOT the only place regression tests are run, just the most frequent and the easiest to reach;
a green run here is good evidence, not proof of full coverage.

#### Which platforms and compilers get tested

The current matrix lives in `Documentation/SupportedPlatformsAndCompilers.md`, whose tables are
GENERATED by `Build/Scripts/ReportSupportedPlatforms` from the two files below (`--check` fails if
they are stale). Read it rather than reconstructing coverage by hand, and regenerate after changing
either source.

Standing policy, applied to both `build-N-test-Matrix.json` and
`Build/Scripts/MakeRegressionTestConfigurations`:

- **Support every LTS Ubuntu we reasonably can** (22.04, 24.04, 26.04 as of late 2026). These carry
  the bulk of the coverage, and each keeps several g++ and clang versions.
- **Support the latest non-LTS release, whatever it currently is** - its value is the newer compiler
  versions that are awkward to get elsewhere, plus a basic check that the newest Ubuntu still works.
  An interim release earns its slot only while it is the newest; when the next one ships the coverage
  moves to it, and the outgoing interim keeps just a config or two to confirm it still functions.
  This comes due periodically - normal maintenance, not a per-release task.
- **A compiler with only ONE home is the thing to watch for.** CI and the medusa regression runs
  cover different sets, so it is easy for a compiler to be claimed under "Compilers Tested/Supported"
  in Release-Notes while living in exactly one commented-out line. Cross-check both lists against
  that claim, not against each other.
- **Keep both Windows shells, MSYS2 and Cygwin, in CI or in the Windows docker regression runs** (LGP, 2026-12-30). A native
  Windows build takes the third-party components from Conan's cache, whichever shell built them, so the shell that builds
  second does not test building them. CI's jobs and the docker images each have a cache of their own, so they do. Never drop
  a shell from both, nor let the two shells share a cache in both.

Matrix mechanics worth knowing before editing it:

- `"run_on_branch"` takes `"always"`, a branch name (usually `"v3-Release"`), or `"never"`.
  **`"never"` really does mean never** - the jq in `build-N-test.yml` reads
  `A or B or (run_all and not-never)`, so even a manually forced `run_all` build skips it. Its use is
  to PARK an entry: kept as a template for the next platform, costing nothing.
- `"always"` entries run on every push, so keep that set small - about one canary per platform,
  favouring the newest compiler on the newest LTS, since that is where new-standard and
  new-diagnostic breakage surfaces first.

### Formatting
```bash
make format-code
```
Runs clang-format (`.clang-format` at repo root) over the codebase — always run before committing
C++ changes. It needs clang-format on `PATH`; on Windows that means the VS LLVM directory
(`export PATH="$PATH:/cygdrive/c/Program Files/Microsoft Visual Studio/<VER>/Community/VC/Tools/Llvm/x64/bin"`),
and the target prints the exact line to add if it can't find it.

**Use the clang-format from the NEWEST installed Visual Studio, and check which one you got.** The
tree is currently formatted with the VS2026 one — which installs as
`Microsoft Visual Studio/18/`, note the bare version number, not the year — and reports
`clang-format version 22.1.3`. Running an older one (VS2022 ships 19.1.5) silently reformats the tree
*backwards*: it "fixed" ~65 files nobody had touched, which is easy to miss in a big diff and
miserable to unpick afterwards. `clang-format --version` before a whole-tree sweep is worth the two
seconds.

**`Build/Scripts/FormatCode` takes a directory then filenames**, so you can format only what you
changed rather than sitting through the ~20 minute whole-tree run:
```bash
Build/Scripts/FormatCode Tests/53 Test.cpp
Build/Scripts/FormatCode Library/Sources/Stroika/Foundation/Containers/Concrete Collection_Array.inl Collection_LinkedList.inl
```
One directory per invocation — a second dir/file pair in the same call is silently treated as more
filenames in the first directory.

**Stray `SomeFile.cpp.tmp` files next to real sources are format-code debris, not yours and not a
mistake — just delete them.** `Build/Scripts/FormatCode` formats through a sibling temp file: for
each source it writes `FILE.tmp`, then either `rm`s it (output identical, nothing to do) or `mv`s it
over `FILE` (file needed reformatting).

So while a run is in progress you will see `.tmp` files blink in and out, one per file being
processed — that is the script working, not an error. Do not try to interpret one you catch
mid-flight: it may be half-written, so comparing it against its source proves nothing. Only a `.tmp`
still present *after* the run has finished is an orphan, meaning the cleanup step never ran — the
`expand | clang-format` pipeline failed (the `&&` then skips cleanup), the script was interrupted,
or the `rm` lost a race with something holding the file open, which on Windows is routinely an
indexer or the IDE.

They are inert — nothing compiles them, since the build's only compile rule is
`$(ObjDir)%${OBJ_SUFFIX} : %.cpp` and `foo.cpp.tmp` does not match `%.cpp`. But they are NOT
gitignored, so they surface as untracked files and `git add -A` will happily commit one. Check
`git status` for `.tmp` before committing.

### Notes
- **A Windows build that stops dead is probably the MSYS2 bug, not your change.** `msys2-runtime`
  3.6.10 regressed console handling and parallel builds hang at any stage and never recover. Tell it
  apart by what is MISSING: no `cl.exe` running, nothing new under `IntermediateFiles/` for minutes,
  while `make.exe`/`sh.exe` persist. CPU proves nothing (0% or a ~2% spin, both seen) and Ctrl+C will
  not break it. Kill that build's process tree by PID (`taskkill /F /T /PID <its make.exe>`, then any
  `sh.exe` it left) - never by image name, which kills every other build and shell on the box too - and
  re-run; make resumes where it stopped, losing nothing. To avoid it, keep stdout/stderr off a console:
  `set -o pipefail; make ... 2>&1 | tee build.txt`. `make check-prerequisite-tools` warns on an
  affected runtime; 3.6.9-2 is the last good one. Do NOT spend time bisecting Stroika for this.
  @see https://github.com/SophistSolutions/Stroika/issues/1169
- `make apply-configurations` writes what each configuration implies (its toolchain file, CMake preset, VS Code's
  settings), making the default configurations if there are none: Visual Studio has no project files - it opens the
  folder (File > Open > Folder) and, without the presets, lists no configurations. Run `make reconfigure` if a
  configuration's absolute compiler paths go stale (a new compiler version). `make project-files` is its deprecated name.
- **VS Code over Remote-SSH to a Windows host: open the folder with its drive letter**
  (`/c:/Sandbox/Stroika/DevRoot`, not `/Sandbox/Stroika/DevRoot`). The Recent list can hold both and
  they look nearly identical. VS Code passes the workspace folder as each task’s `cwd`, so without
  the drive letter every task shell spawns into a nonexistent directory and exits instantly - no
  output, no error anywhere in the UI. Interactive terminals fall back on a bad cwd and work fine,
  so **"terminals work but tasks do nothing" means suspect the cwd.**
- **Debugging an optimized build: do not trust a debugger's variable values.** In `Release` (`-O2`,
  and LTO on the Linux configs) gdb will cheerfully print a stale register or the wrong stack slot for
  a local, with no indication it is guessing — it sent a real investigation down three dead ends in
  Aug 2026. Make the *program* report its own state instead: an `fprintf` inside the branch you are
  suspicious of cannot be hoisted across it, so what it prints is what actually happened. `.lto_priv`
  and `[clone .constprop.N]` in a backtrace are the tell that frames and inlining have been rearranged
  and the line attribution is approximate.
- Docker images (`sophistsolutionsinc/stroika-buildvm-*`) are the easiest way to get a complete,
  correctly-versioned build environment; see `Documentation/Building-Stroika.md`.
- Stroika ships as a static library only, by design (see Building-Stroika.md for rationale).
- Third-party components (boost, curl, openssl, lzma, sqlite, xerces, zlib, mongo-cxx-driver, ...)
  live under `ThirdPartyComponents/` and are fetched/built automatically, or can be pointed at
  system-installed versions via configure flags/feature flags.
- **One `make` per tree at a time.** Two configurations built at once in one tree race on what they share - applying a
  configuration rewrites the tree's `CMakeUserPresets.json`, and a third-party archive is downloaded into the shared
  `ThirdPartyComponents/Origs-Cache`. `-jN` within one build is fine; for configurations in parallel, use separate trees.
- **Windows shells.** Git Bash has no `make`; MSYS2 and Cygwin both do, and `~` is a different directory in each. A build
  run through `bash.exe -lc` from another shell starts with `PATHEXT` empty, so Stroika's `FindExecutableInPath` finds no
  `.exe` and the ProcessRunner test fails: `export PATHEXT=".COM;.EXE;.BAT;.CMD"` first. A fresh `./configure` also needs `COMSPEC` and
  `ProgramFiles(x86)` set, or vcvarsall silently runs nothing; the second is not a valid shell name, so pass it with
  `env "ProgramFiles(x86)=C:\Program Files (x86)" ./configure ...`. Python is `python3`: in MSYS2 and Cygwin their own
  `/usr/bin/python3`, which Stroika's Python scripts run (`Documentation/Installing-Required-Tools.md`).
- **A hung test inside a release regression container** cannot be attached from inside (no `CAP_SYS_PTRACE`). Attach
  from a sibling container in its PID namespace: `docker run --rm -i --pid=container:<regtest> --cap-add=SYS_PTRACE
  --security-opt seccomp=unconfined --user root -v /Sandbox:/Sandbox <same image> gdb -batch -ex "set sysroot
  /proc/<pid>/root" -ex "attach <pid>" -ex "thread apply all bt" <test binary>` - the `set sysroot` is what gives
  library frames. Copy the binary out first: the next run deletes the build directory.

### Shared dev boxes

The dev boxes run LGP's long builds and release regression runs (one platform takes ~10 hours), often unattended:
- **Never disturb a running build.** Do not build, configure, clobber or delete in a tree that may be mid-run unless asked
  for that very action; read its logs rather than walking `IntermediateFiles/` or `Builds/`. `.claude/` and your own
  scratch are fine to change. A request that seems to need disturbing a build is probably a misunderstanding - ask.
- **Never kill processes by image name** (`taskkill /IM make.exe`, `pkill bash`, `killall make`): LGP's shells and builds
  are the same images. Stop your own by the PID you started, or a `pkill -f` pattern unique to your command.
- **Keep scratch in one directory of your own** (eg `/Sandbox/claude/`), check `df -h` before building several
  configurations - the disk is shared, and has been filled - and delete scratch configurations (`Builds/<cfg>`,
  `IntermediateFiles/<cfg>`, `IntermediateFiles/ConfigurationFiles/<cfg>.xml`) as soon as you are done with them.

## Commits

**Write the commit message to `.claude/COMMIT_MSG.txt` and hand it over for review - do not run the
commit yourself** (unless explicitly asked to). LGP edits the message and commits. After writing the
file, open it in the editor if you can, and always give a clickable link to it rather than only
describing what it says. `.claude/` is gitignored, so the file never lands in a commit.

**Carry proto upgrade notes in the commit message.** Anything downstream code would have to change,
or would want to know about - applications built on Stroika, especially ones scaffolded with `Skel`,
which carry hand-copied forks of pieces of the build - goes in the commit message under an
`UPGRADE NOTE:` heading. At release time (v3-Dev merges back to v3-Release, roughly monthly) these
are gathered and combined into that release’s `#### Upgrade Notes (X to Y)` section in
`Release-Notes.md`. Writing them at commit time is the only thing that makes this work: a month
later nobody can reconstruct which of ~100 commits had downstream impact. A commit that changes what an earlier,
unreleased commit's note says (restores what it removed, moves it again) says so in its own note. Write a note to be clear,
not short (LGP, 2026-12-20): say what changed, then what to do about it, in full sentences - and whether code must change
or the note is for information. Building the release notes - and checking each note against the final tree - is in
`Documentation/Release-Process.md`.

**One commit at a time.** `.claude/COMMIT_MSG.txt` holds exactly ONE message, and the index holds
exactly the files that message describes - so the whole thing is just:

```bash
git commit -F .claude/COMMIT_MSG.txt
```

with no pathspec to get wrong and nothing to review twice. When a session's work naturally splits
into several commits, write the rest to `.claude/COMMIT_MSG-remaining.txt` (numbered, each with the
`git add` line it needs) and promote them into `COMMIT_MSG.txt` one at a time as each is committed.
Staging the files is the agent's job, not LGP's.

Two things that quietly break that on Windows:

- **`core.filemode` is false**, so a newly added script commits as 100644 and loses its executable
  bit - which breaks the build on UNIX while still appearing to work here (MSYS/Cygwin fake the
  mode). Stage new files under `Build/Scripts/` with
  `git update-index --add --chmod=+x <path>` rather than `git add`, and confirm with
  `git ls-files -s <path>` showing 100755.
- **`git reset` throws that away.** If a staged script gets unstaged for any reason, the `--chmod`
  has to be redone - `git add` alone will not bring it back.

**The headline says what the commit is FOR, and says it first** - the purpose, not the details of what changed, which
almost always matter less. Mark which kind it is in the headline, so nobody reads a bug fix looking for new API:
`FIXED:` (something that should always have worked now does - no new functionality), `ADDED:` (an ability that was
missing). A fix's headline names the symptom, not the mechanism: "Variant::XML::Reader FIXED: lost a whole array,
reading an element that had array items beside other members".

**A commit makes sense on its own** (LGP, 2026-10-18): its reviewer cannot know what commits come next. So a change
agreed while a commit is staged goes INTO it, not into a follow-up - re-prepare it as if nothing had been tested yet, and
rebuild. An hour of rebuilding is cheap beside reviewing a commit whose comments argue against the next one.

**Keep messages terse.** A cleanup is a title alone; a fix is a title plus 2-4 lines of what was wrong. Verification,
measurements and why-not-X go in the chat reply, which LGP reads - he cuts them from the log. The exception is a breaking
change: say what changed and who is affected, plus the `UPGRADE NOTE:`. A commit touching only TODO.md is just "todo".
Re-read this before each message in a long session - drafts drift long.

**To set one file's edits aside while a commit is staged, save a patch** (`git diff -- F > F.patch && git checkout -- F`,
later `git apply F.patch`) - not `git stash push -- F`, which still records the whole index, and on pop re-applies the
old staged versions of the commit's files.

## Issues

- **A bug or small improvement gets fixed, not ticketed** (LGP, 2026-10-09): a ticket is for work planned for a later release.
  Found while working on a project built on Stroika, it gets an issue instead ("Working ON Stroika, or WITH it?").
- **Priority is a field, never a label** - create no labels (applying existing ones is fine). There are TWO priority
  fields, the "Stroika Issues" project's (#1) and the organization's issue field; setting one does not set the other, so
  set both (`gh api graphql`, from a POSIX shell - PowerShell mangles the quoting).
- **A release's scheduled issues are its GitHub milestone**, named for the release (`3.0d26`; LGP, 2026-10-15) - not a
  label, and not TODO.md, which lists only work with no issue (a release's section there opens with a pointer to its
  milestone). Saying what is left for a release includes its milestone's open issues - and any still open in a past
  release's milestone. At release, each open one is finished or moved to the next milestone, and the milestone closed.
  An issue closed while a release is in development goes in its milestone even if never scheduled there - closed as not
  planned too - so the milestone shows everything that release closed out (LGP, 2026-11-06).
- **TODO.md outranks any ticket priority**: an entry there is a priority marker - so an entry that leaves for a milestone
  (once its issue holds everything the entry said) takes its priority into the issue's Priority fields. Never delete one
  otherwise unless LGP says so. In a triage, every recommendation is NOW (before the release), TICKET, or PROCESS (a
  mechanical trigger) - never "wait for X".
- **When a commit is about an issue, comment on the issue with the commit link** once it is pushed, saying exactly what it
  fixes. A real fix on v3-Dev is closed by hand ("Fixed in <next release>") - GitHub's `fixes #N` fires only on the
  default branch.
- In commit messages and issue comments write `#1165`, which GitHub links; full URLs only where nothing links them.

## Downstream projects

These applications are built on Stroika. Clone and search them freely - they are the best evidence
of what a change would break downstream, so check them before deleting or renaming a public macro
or API, and when deciding whether a commit needs an `UPGRADE NOTE:`.

- https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow ("WTF")
- https://github.com/SophistSolutions/IPAM-Root
- https://github.com/SophistSolutions/HearHE - **private**: clone it, like AskHealthFrame, with
  `gh repo clone <repo> -- --depth 1 --branch v1-Dev` (a plain `git clone` fails). Never quote its
  code in anything public.
- https://github.com/Records-For-Living-Inc/AskHealthFrame - **private**, so it may not be
  accessible (it is with LGP's GitHub credentials), and part of its C++ is in a private
  `HealthRecordModel` submodule. Never quote its code in anything public - GitHub issues, commit
  messages.

Each keeps its own Stroika in `ThirdPartyComponents/Stroika/StroikaRoot`, so exclude that when
searching, or you are only searching Stroika again. A shallow clone of `v1-Dev` (the newest branch
in all four) is enough: `git clone --depth 1 --branch v1-Dev <url>`. Clone fresh rather than
reusing a checkout found on a dev box - those go stale, and one was 8 months behind when this was
written.

A search answers "does anything use X"; only building against the changed Stroika answers "does it
still compile". Say which one you did.


## Architecture

- `Library/Sources/Stroika/Foundation/` — building blocks with no dependencies outside the
  Foundation itself (besides the standard library and optional third-party components). Key areas:
  `Characters/` (Unicode `String`), `Containers/` (`Set`, `Sequence`, `Mapping`, `Stack`, ... each
  with multiple swappable backend data-structure implementations), `Streams/`, `Execution/`
  (threads, thread pools, synchronization), `IO/Network/`, `Cryptography/`, `DataExchange/`
  (`VariantValue`, JSON/XML serialization, `ObjectVariantMapper`), `Database/`, `Debug/`
  (assertions, tracing), `Cache/`, `Math/`, `Memory/`, `Time/`, `Traversal/` (iterators/ranges).
- `Library/Sources/Stroika/Frameworks/` — domain-specific libraries that depend on the Foundation:
  `WebServer/`, `WebService/`, `Auth/`, `SystemPerformance/`, `NetworkMonitor/`, `UPnP/`, `Modbus/`,
  `Led/` (rich text editing), `Service/` (OS service/daemon wrapping), `Test/` (test harness used by
  `Tests/`). Frameworks may depend on the Foundation and on each other; Foundation code never
  depends on Frameworks.
- `Samples/` — one directory per example app (Containers, Serialization, WebService, ...), each
  with its own `ReadMe.md`; good entry points for seeing idiomatic usage.
- `Build/` — everything the build system itself needs, divided by *role* (how a file is consumed),
  not by topic:
  - `Build/Scripts/` — standalone programs invoked directly by the Makefiles and `configure`
    (e.g. `Skel`, used to scaffold a new Stroika-based application:
    `./Build/Scripts/Skel --appRoot ../myApp`). These are run as commands, not as `bash X`, so they
    must keep their executable bit — a lost `chmod +x` breaks the build on UNIX while still
    appearing to work on Windows (MSYS/Cygwin fake the mode).
  - `Build/Lib/` — libraries pulled *into* other build files and never executed: `CMake/` holds Stroika's CMake
    functions (`StroikaEmbedFiles`, `StroikaInstallers`, ...; an application gets them through Stroika's CMake package)
    and scripts run with `cmake -P`; `Make/` the `.mk` fragments (`SharedMakeVariables-Default.mk` for variables, then
    `SharedBuildRules-Default.mk` for rules, DEPRECATED since 3.0d26 — that include order is required);
    `Python/` the modules the Python scripts import.
  - `Build/Shared/` — data read at build time rather than code: `Skel-Templates/`, the app skeletons
    `Skel` copies and substitutes into.
  - `Build/Tools/Src/` — source for host utilities the build needs *before* Stroika exists, and which
    therefore cannot use it: `realpath.cpp` (a GNU-`realpath` stand-in, for macOS; the top-level
    `Makefile` compiles it ad hoc) and `vswhere/` (fetches Microsoft's Visual Studio locator; nothing
    runs it - `make -C Build/Tools/Src/vswhere` by hand). Neither is part of the normal build.
    **Not to be confused with top-level `Tools/`** — see below.
  - `Build/Docker/` — build-VM container definitions (see `Documentation/Building-Stroika.md`).
  A deprecated top-level `ScriptsLib/` still exists purely to shim the pre-3.0d24 layout: each entry
  warns and forwards to its new home. Don't add to it, and don't reference it from new code.
- `Tools/` — tools built *with* Stroika, by the normal build, into `Builds/{CONFIGURATION}/bin/`;
  they depend on the Foundation/Frameworks and mirror `Library/`'s layout
  (`Tools/Sources/Stroika/Frameworks/...`).
  Currently `HTMLViewCompiler`, which compiles a `.swsp` file to C++ (`Stroika::HTMLViewCompiler` in Stroika's CMake
  package).
  The dividing line versus `Build/Tools/Src/`: **can it use Stroika?** If yes it belongs here; if it
  has to run before Stroika can be built, it belongs under `Build/`.
- `Tests/Scripts/` — helpers specific to the regression-test harness (test naming, listing and renumbering).
- `Workspaces/` — IDE workspace/solution files (VSCode, Visual Studio.Net).

### Design conventions (see `Documentation/Design-Overview.md` and `Patterns.md` for full detail)

- **Copy-by-value semantics everywhere**, implemented internally via copy-on-write
  (`Memory::SharedByValue<T>`) for performance — e.g. `String`/`Sequence<T>` copy cheaply.
  Exceptions are explicitly named `...Ptr` (e.g. `Thread::Ptr`, `Socket::Ptr`,
  `InputStream::Ptr`) — these are reference/shared-pointer semantics to things that can't
  logically be duplicated.
- **A container type is an API plus a default factory, best thought of as its contract** (LGP, 2026-10-23): `Mapping`,
  `Set`, `Collection`, ... each promise what their header says (a `Mapping`: no ordering among its elements).
  `Mapping<K,V>` is also a concrete type, which gets whatever backend its factory picks (`Mapping_HashTable` today;
  `SortedMapping_stdmap`, ...), and those defaults will change. So reason, and write comments, from the contract; name a
  backend only when the point is about that backend.
- **Assertions are load-bearing documentation.** Nearly every API has `Require`/`Ensure`
  pre/post-condition assertions. They fully evaluate (and abort on failure) in Debug builds and
  compile to zero cost in Release builds — write and rely on them freely.
- **Thread safety** follows the STL convention (const methods safe for concurrent readers,
  non-const methods need exclusive access), enforced in Debug builds via
  `Debug::AssertExternallySynchronizedMutex<T>`. For `Ptr`/rep-style objects, the "envelope" vs.
  shared "rep" have independently-documented thread-safety rules — check the specific class's
  `New()` docs. Use `Execution::Synchronized<T>` to wrap shared mutable state.
- **Naming**: CamelCase (upper-case start) for Stroika-semantics methods; lowercase/STL-style
  (`empty()`, `size()`, `push_back()`, `c_str()`, ...) only when a method deliberately mirrors STL
  semantics — this is a meaningful visual cue, not inconsistency. Prefixes: `f` (field), `k`
  (constant), `e` (enumerator), `t` (thread_local), `s` (static var), `_` leading (protected),
  `_` trailing (private - a .cpp's file-local names too, as `using VVMap_ = ...`; but not an alias that only shortens a
  public name, keeping it, as `using Name = StructuredStreamEvents::Name;` in a class, where C++ allows no
  `using StructuredStreamEvents::Name;`), `I` (concept name), `q` (a macro naming a value - usable in `#if`, unlike a
  `k` constant; see Design-Overview.md "'q' versus 'k'", and "Macro names" for how a macro is named - `qStroika_`
  prefix, scope, the `qStroika_Platform_*` family, rc.exe's 31-character limit). Prefer prefix `++`/`--` over postfix. Prefer `using
  T = ...` over `typedef`. `New()` static methods return smart pointers, not raw allocations.
  A static `Parse()` is a named constructor from text: it throws if the text is not a T. Its `ParseQuietly()` twin returns
  the T or why not - `expected<T, E>`, E what `Parse` throws - so `Parse (s)` is `ThrowIfFailed (ParseQuietly (s))`, and a
  caller expecting bad text falls back with `ParseQuietly (s).value_or (...)` (Design-Overview.md, "static T::Parse ()").
  Generally a `Quietly` suffix variant does what the plain one does, but returns its failure instead of throwing.
- **Support namespaces** (LGP, 2026-12-01): a class `X`'s public names that applications seldom write - its traits, the
  option and policy types and concepts of its template parameters - go in a namespace `XSupport` beside `X`
  (`SynchronizedSupport::DefaultTraits`); a namespace `N`'s own in `N::Support`; implementation details in `Private_`, one per
  namespace. Inside `XSupport`: `DefaultTraits`, `ExplicitTraits`, `ITraits`, `<What>Traits` (Design-Overview.md, "Support and
  Private_ namespaces", has the why).
- `F()/N` in a comment names F's N-argument overload - Prolog's name/arity (`Run()/0`, `ToString()/1`) - not a call with N.
- **`Memory::MakeSharedPtr`, not `make_shared`**: the same, except that it block-allocates a type annotated for it (a
  `Memory::UseBlockAllocationIfAppropriate<T>` base) - so use it even where the type is not annotated. The annotation suits
  a small rep allocated often, making that indirection nearly free; elsewhere it hardly matters either way.
- **A local buffer filled before it is read gets `Stroika_ATTRIBUTE_INDETERMINATE`** (C++26 `[[indeterminate]]`,
  Common/StdCompat.h): C++26 has compilers fill an uninitialized local on each entry - for a buffer (an array of 64 bytes
  or more, or a template's ELEMENT_TYPE buffer) a cost on every call. Only where every read follows a write that covers
  it, on every path - a failed call included: reading it first is then undefined. Not for a scalar or a small struct -
  the optimizer drops their fill, and `{}` is safer. g++ 16.2 expands it (an early g++ 16 snapshot does not), and warns
  where it is misplaced.
- **Singletons: `kThe` for a constant, `sThe` for a mutable one** (LGP, 2026-11-30) - assigning to an `sThe` (its `operator=`)
  replaces it, where its type allows; make it `constinit` (a `constexpr` default constructor, its state made lazily) so it is
  safe before `main ()`, else `\pre Debug::AppearsDuringMainLifetime ()`. No new `Get ()`/`Set ()` (Led's are a legacy exception).
  Design-Overview.md, "Final Singleton objects", has the whole rule.
- **An Options struct's fields are plain, with their defaults written in** (`bool fPrettyPrint{true};`) - `optional<T>` only
  where unset means something no value can (a computed default). To lay a setting or two over a base, give it a `constexpr
  With (...)` returning a changed copy - not constructors that merge or convert, which cost the aggregate its designated
  initializers (LGP, 2026-11-06). A class an Options is nested in declares
  `= {}` in the `#else` of `qCompilerAndStdLib_default_member_initializer_needed_within_enclosing_class_Buggy`, two
  constructors in its `#if`. Design-Overview.md, "Options structs", has the why.
- **Defaults favor ease and soundness; a cost gets a knob** (LGP, 2026-10-18): Stroika's aim is quick development of a
  sound, robust application whose hot paths can be tuned to full C++ performance - not top performance out of the box.
  So a default checks (validating what is written, say), and a caller on a hot path can turn it off, or hold the costly
  part (a compiled schema) itself.
- **Orthogonal interfaces**: give a setter its getter (an Add its Remove, a Start its Stop) even where the use for one of
  them is weak - LGP prefers the complete, symmetric API.
- **Document every overload, with a trailing `///<`.** Doxygen and the VS Code C/C++ extension both
  attach a comment to the *immediately following* declaration only, so one block above a group of
  overloads documents the first and leaves the rest with nothing - and the common
  ```
        /**
         */
        Foo (error_code);
        Foo (error_code, const String&);
  ```
  gives both tools nothing, for all of them. Put the full explanation on the first declaration and a
  trailing one-liner on each sibling, which costs no extra lines and hovers correctly (measured
  2026-09-22 against the extension; clang-format aligns them):
  ```
    bool IsA (const error_code& ec, error_condition cond) noexcept;   // ... full /** */ block above
    bool IsA (const system_error& e, error_condition cond) noexcept;  ///< \brief Does this error MEAN the given condition?
  ```
  The trailing `///<` is for overloads only - declarations of one name. A function of another name, however close
  (`RemoveCallback` right after `AddCallback`), gets its own `/** */` block.
  Keep `\brief` explicit - `JAVADOC_AUTOBRIEF` is NO in `Documentation/Doxygen/Stroika-Library.cfg`.
  Do NOT use `@copydoc` for this: doxygen expands it, the extension does not, so hover shows the raw
  `@copydoc ...` text. `@see` is dropped by the extension entirely. Apply this opportunistically when
  touching a header; a whole-tree sweep would bury real changes.
- **A blank line after each section banner** (`/* *** Name *** */`) in a `.inl` or `.cpp`. The C/C++ extension shows the
  comment directly above a function's DEFINITION, where there is one, in place of the doc on its declaration - so a banner
  touching the first definition after it made that function's hover show the banner (BufferedInputStream::New, 2026-12-01).
- **`not` / `or` / `and`, not `!` / `||` / `&&`** - in expressions and in `#if` (`#if not defined(X)`), on lines you
  write or touch, even when the neighbouring line uses the symbol. Not a sweep.
- **Platform `#if` / `#elif` chains in alphabetical order** (Linux, MacOS, ..., Windows); insert a new platform in order.
- **C++ source stays ASCII outside comments - use `\u` escapes in literals.** The MSVC builds pass no `/utf-8`, so a raw
  non-ASCII character is read as cp1252 and the test fails only on Windows. Check new lines with
  `git diff | grep -P '^\+.*[^\x00-\x7F]'`.
- **A .cpp's using-declarations go near the top, in sections separated by blank lines: generic C++ (`using std::byte;`),
  then Foundation, then Frameworks.** Outside namespace `Stroika` (any .cpp, any test) plain `byte` needs that
  `using std::byte;`: Windows' `<windows.h>` declares a `::byte` too, so the name is otherwise ambiguous there (MSVC
  C2872), though it compiles everywhere else. Inside namespace `Stroika` nothing is needed - Common.h declares it.
  `using namespace Stroika::Foundation;` (or `Stroika`, or `Stroika::Frameworks`) brings std's names too, by design;
  importing a namespace nested deeper does not (Design-Overview.md, "Importing std").
- **#includes: standard headers first (they cannot depend on Stroika), then Foundation, then Frameworks** - as with
  using-declarations. Keep a low-level header's includes of other modules to a minimum - mutual includes are an
  include-order nightmare - so prefer a forward declaration (Debug/Trace.h declares FormatString rather than including
  Characters/Format.h, and FormatString checks its CHAR_T with a static_assert, not a constraint, so that declaration need
  not include Common/Concepts.h). Common/StdCompat.h includes nothing of Stroika's: a thin layer over std, usable wherever
  std is. Each header includes, or declares, what it uses, so it compiles as a source's first #include
  (Build/Scripts/CheckSelfContainedHeaders checks).
- **String literals**: narrow where one initializes a `String` (`"..."sv` in library code), and a format literal too:
  `"..."_f` and `L"..."_f` compile to the same thing (since Stroika v3.0d25, each widened at compile time), so `L"..."_f`
  only where the text is not ASCII, or a test exercises the wide form on purpose (`Foundation::Characters`). Leave `\u`/`\x` escapes, and
  genuinely wide targets (`wchar_t` APIs, `EnumName` tables), alone. Opportunistic, not a sweep.
- **Comments state the invariant, not today's callers** - a reason anchored to a call site rots when it changes - and
  describe cost qualitatively ("cheap"), not with measurements ("~1ns"), which date. Numbers go in commits or issues.
- **Comments say what IS, and why - not why it changed** (LGP, 2026-10-18): most readers meet the code for the first
  time. The case for a change ("refuses what works today") goes in the chat and the commit - an UPGRADE NOTE aside. A
  design question LGP keeps asking ("why validate reading, not writing?") is answered in the comment.
  So a comment on a fixed line makes sense to a reader who never saw the bug: it says what the line does, and why where
  that is not obvious - pointing at the API doc that requires it (LGP, 2026-11-12). `return nullopt; // nothing available
  without blocking (@see InputStream::IRep::Read)`, not `// the Ptr's ReadOrThrow is what throws` - which answers only
  the old code, that threw.
- **Where a note must look back, it names the version**: an API's `\note` for code written against the old one ("before
  Stroika v3.0d25 it was an Execution::Function", not "it used to be"), and an `UPGRADE NOTE:`. No other comment looks
  back (the bullet above). The version is the release the change first ships in: while `STROIKA_VERSION` says `3.0d25x`,
  the work is toward 3.0d25.
- **Keep writing code comments**: one LGP deletes still helped at review, so it is not criticism. The ones he keeps are
  constraints and measured negative results - what stops a future reader's wrong "simplification". Write them clear rather
  than dense (LGP, 2026-12-20): full sentences, no dropped words - a few more words beat a reader decoding a terse one.
- **A sample's comments teach the API** (LGP, 2026-11-07): one saying what a Stroika call already did for the program
  (SSDPClient: "ApplyOptions allowed only on or off") suits a sample, read to learn Stroika; library code does not restate it.
- **One concern per place** (LGP, 2026-11-13): where a function's idea meets its thread-safety reasoning, or a tool's
  workaround, give each its own place - usually a named helper with its own comment - so the function reads as its idea:
  `SharedByValue::AssureNOrFewerReferences` is three lines; `UseCountAcquire_` holds the memory ordering, and inside it an `#if`
  holds ThreadSanitizer's spelling of it.
- **Claims that a tool lacks something carry a version**: "MSVC has no X, as of 19.51". And before changing a convention
  for a `-std=c++26` quirk, check the paper's status: draft features get withdrawn (P4144 removed `span` from an
  `initializer_list`).
- Run `make format-code` (clang-format) before committing C++ changes; it's the only supported
  formatting workflow.

### Changing things

- **Deleting vs deprecating.** Dead code nothing downstream could use: delete it. A public name an app plausibly uses:
  mark it DEPRECATED, stop using it, and delete it at the end of the `d` stage. Anything already DEPRECATED or OBSOLETE -
  including everything in a deprecated directory such as `Foundation/Configuration/` - stays until the 3.0a1 cleanup,
  which also removes the warning suppressions guarding its uses. A renamed macro keeps its old name as a documented
  `#define OLD NEW` alias, plus an `UPGRADE NOTE:`. A deprecated declaration goes in its header's `.inl`, under a
  `DEPRECATED BELOW` marker, where that is easy (LGP, 2026-11-10): the `.h` then shows only the current API, as
  `Transfer/Cache.inl` does. It keeps no doc comment: its `[[deprecated]]` message names the replacement (LGP,
  2026-11-14). Deprecated means "still compiles and warns", not "still behaves the
  same": build no shims to keep old behaviour. In analysis, don't dwell on deprecated APIs, and never invest in one - no
  renames, fixes or forwarders.
- **A workaround carries its own re-test trigger.** A disabled configuration's line names the issue URL; a third-party
  workaround is version-gated (`Build/Scripts/VersionCompare`) so the next bump drops it, with the exact error text in
  its comment. Before removing one, test the OLDEST supported toolchain its history names - for clang both stdlibs, and
  the fmtlib path (no `<format>`) - and build the Samples too, not just the libraries; MSVC has two supported versions.
  One for a compiler or standard library bug goes behind a `qCompilerAndStdLib_*_Buggy` define (`Common/Private/CompilerAndStdLib_.h`:
  version-gated, the error text above it; reuse one for the same bug), with the natural code in its `#else` - even when
  the workaround compiles everywhere - so dropping the old toolchain leaves clean code. No comment at the use: the
  define says why. Except where the standard's own feature-test macro names the faulty feature exactly - as
  `__cpp_lib_span_initializer_list`, in `Memory::make_span_BWA`: test that macro directly. The periodic scan for
  feature-test comparisons no supported compiler still needs covers it.
- **Odd code forced by a non-conforming platform says why, and is limited to where it is needed** (LGP, 2026-11-10). Where
  the standard or the documentation makes one way clear, but a platform does not conform (an OS; libstdc++ vs libc++), the
  workaround ALWAYS carries a comment naming what does not conform, and the version last seen - or a later reader "fixes"
  it, untested. Lean towards applying it only there - `#if qStroika_Platform_MacOS`, as `InstallAlternateSignalStack` does
  for macOS's `sigaltstack` - so other platforms run the plain code, and the `#if` itself shows the scope. A judgment, not a
  rule: where telling the affected case apart costs more than it saves (one macOS release among many - a run-time check),
  apply it everywhere, still with the comment. A compiler or standard library bug that a version can gate takes the
  `qCompilerAndStdLib_*_Buggy` define (the bullet above).
- **Warnings**: removing a suppression that provably suppresses nothing is welcome - on BOTH supported MSVC versions.
  `-Wno-switch`, `-Wno-sign-compare` and `-Wno-unused-function` stay on purpose (2026-10-05); never silence sign-compare with
  a cast - `std::cmp_less` fixes it. A warning whose fix would make the code worse (MSVC's C4127 on a condition constant on
  some platforms) is suppressed, not bowed to (LGP, 2026-10-17).
- **Kept on purpose, though nothing calls them**: toolbox scripts such as `Build/Scripts/BuildGCC`, `BuildClang` and
  `BuildGLIBCLocally` ("unreferenced" means dead only for code paths). Led's `qStroika_Frameworks_Led_HeavyDebugging`
  stays off - it is turned on by hand for a build or two when debugging Led. A private downstream depends on Led's
  StyledTextIO (RTF, HTML, PlainText), WordProcessor, SimpleTextStore and HiddenText.
- **Build logic**: hairy Makefile recipes may move into `Build/Scripts/`, keeping the output byte-compatible - proved by
  an old-vs-new diff of real runs. New scripts are Python, not Perl.
- **No serializing build steps for tidy output** (LGP, 2026-11-25): output that now and then interleaves is fine - make's
  old build had it. Under Ninja, `USES_TERMINAL` (ExternalProject's `USES_TERMINAL_<step>`) runs a step in the console
  pool, one at a time: use it only where a step needs the terminal itself, or its output as it comes (Ninja holds back
  any other step's until it ends); send a long step's output to a log instead.
  Anything that runs one at a time where several could run is worth a look.
- **Test coverage is a case-by-case cost/benefit call** - there is no "no redundant coverage" rule; by default keep what
  exists.
- **No more tweaks to the hand-rolled third-party build** (LGP, 2026-09-25): those components are to come from a package
  manager (#1157), and their builds run inside CI runners and other products' docker builds, where extra parallelism or RAM
  has a wide, hard-to-debug blast radius - so no build caching, `jom`, or more `-MP`.
- **Standing decisions from the workaround audit** (#1177's closing comment): clang-15 and g++-11 stay supported; Release
  assertions stay `[[assume]]`; valgrind is memcheck only, on Release builds - and not in CI, too slow there (LGP,
  2026-10-20): it runs in the release regression runs.
- **String's ASCII check on `char` is a run-time throw**, except for constants built into the program -
  `FromStringConstant`, `_k`, a literal's `string_view` - where it is a Debug assertion. No more exceptions (LGP,
  2026-10-11); String.h's constructor notes say why. Separately, the `const char*` constructor does not share a literal
  either, though it could while still checking: that would be an optimization, and code that wants it writes `"..."sv`
  or `_k`.

## Working with LGP

- **Push back when you think LGP is wrong - forcefully, if need be** (LGP, 2026-10-09: "I have thick skin"). When you concede,
  say what convinced you - or that you defer, unconvinced. Agreeing to be accommodating hides the information he wants.
- **Discuss or act?** Imperatives ("do X", "fix", "next") mean act. Musings ("could", "should we consider", "one other
  place...") mean reply with a view, the trade-offs and a recommendation - then stop. If unsure, ask in one line.
- **One staged, tested commit per round**, then the remaining list - numbered, with ONE suggested next item - and wait for
  his pick. **"next", or "what's next", asks for that list and a recommendation - it does NOT start the work** (LGP,
  2026-10-12): he wants an item's details before jumping into it. Only an explicit instruction - "do X", "go ahead",
  "lets do N" - starts one. Never start the next item unasked. If what you find changes the plan he approved, report it
  and offer the choice before going on.
- **End every reply self-contained**: what is done, staged and pending, the key numbers, and the open question with its
  options - his UI buries earlier messages, so never "see above". Start each new task with a one-line header naming it.
- **Long runs**: `tee` to `.claude/<name>.log`, link the log in every status line, and give the expected finish as a clock
  time ("expected around 14:35"). Check on it - a hung step never sends a completion notice.
- **Links**: code as line-range links (`[F.cpp:12-30](path/F.cpp#L12-L30)`), and any file he might open.
- **Numbers**: performance as OLD -> NEW absolute values, naming both sides of any ratio.
- **"Stroika has no X" needs a functional search** - where that job is done today - not a grep for one name.
- **Concurrency bugs**: show the two-thread timeline with line numbers, prove it with a test that fails on the unchanged
  code, then name the general rule (Thread-Safety.md's "Writing internally synchronized code" lists them;
  https://github.com/SophistSolutions/Stroika/issues/1205 collects their stories).
- **Analyze from the real code** - class definitions, signatures, implementations - not READMEs or summaries. A bug report
  he picks up weeks later wants the raw evidence (symbolized backtraces, syscall arguments, the file:line race window).
- **Don't suggest release prep as filler**: a release takes 2-3 days and does nothing else; he starts one, roughly
  monthly, when he decides.
- **3.0dNN is development - stability is not promised.** Defer a rare, non-blocking bug without apology; argue for fixing it
  now only if it blocks other work, is a new regression from this cycle, or will get harder to diagnose. The deadline for
  correctness bugs is the alpha/beta boundary.
