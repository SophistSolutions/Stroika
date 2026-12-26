# Stroika Release Process

Rough steps I go through do do each release (rough draft)

## Before starting: third-party components up to date

Some days before, update each third-party component to its latest version (`version_`, at the top of
`ThirdPartyComponents/<component>/CMakeLists.txt`), so CI and a night's regression runs have tried them before the release
builds. Change them together: a new version rebuilds that component, and every one built on it, in each tree and CI cache.

## Before starting: CodeQL's alerts

Look over CodeQL's open alerts on v3-Dev: fix the real ones, and dismiss the rest (false positive, or won't fix) with a
reason - a dismissal covers every branch. An alert open only in a category no workflow runs any more is stale: dismiss it.

```bash
gh api 'repos/SophistSolutions/Stroika/code-scanning/alerts?ref=refs/heads/v3-Dev&state=open&per_page=100' \
  --jq '.[] | "\(.number) \(.rule.id) \(.most_recent_instance.location.path):\(.most_recent_instance.location.start_line)"'
```

## Release notes

Built purely from the commits since the last release (its tag - the same as `v3-Release...HEAD` while v3-Release is that release):

```bash
git log --reverse --date=short --format='=== %h %ad %s%n%b' 3.0d24..HEAD > a
```

Then summarize them into Release-Notes.md, laid out as the previous release's section is:

- The header says `### 3.0dNNx {DATEx} {[diff](../../compare/3.0dMM...3.0dNN)}` - the x's stay until the release is tagged.
- **Upgrade Notes** come from the commits' `UPGRADE NOTE:` blocks (`UpgradeNotes:` in older ones) - grep them out of `a`, group
  them by area, and merge duplicates. Then check each against the FINAL tree, not the commit: a later commit can restore, move or
  rename what an earlier note says is gone (in 3.0d25: sanitizer macros removed, then restored as deprecated; lock helpers moved
  to another header; "writing needs an XML provider", undone a week later).
- Lay each area out as 3.0d26's is: first "You must act:" - what no longer builds or compiles where it is used, and what
  behaves differently in a way code or stored data may rely on - then "For your information:" - deprecated names (they
  still compile and warn) and changes that need nothing. One short item per change, saying what changed, and under it a
  "To do:" saying what to change; a long list of renames goes in a table. Clear beats short: readers work through it item
  by item, upgrading an app. What a trial upgrade of a downstream app had to change goes under "You must act".
- Then look for upgrade impact that no note mentions:
    - removed or renamed headers - `git diff --name-status 3.0d24 HEAD -- Library/Sources | grep '^[DR]'`
    - the `qCompilerAndStdLib_*_Buggy` defines in `Common/Private/CompilerAndStdLib_.h` at the tag against now
    - changed serialized names (an ObjectVariantMapper's `{"Name"sv, &T::fField}`) - data saved by the old version reads differently
    - a field added in the MIDDLE of a struct (positional initialization shifts; one added at the end breaks nothing)
- **TLDR** and **Change Details** come from the commit subjects, grouped by area. Skip todo/cosmetic commits, and a fix
  plus its follow-up fixes is one line.
- **Release-Validation** comes from `Documentation/SupportedPlatformsAndCompilers.md`, the docker images' Visual Studio versions,
  and - once they finish - the regression runs (its known issues).

## Update STROIKA\-VERSION file

Just delete the 'x' in the version#, and save/checkin/commit - and push it before the docker step below, which reads the version
from the commit it runs on.

## Docker tag the latest containers, and push

Rebuild and publish latest containers using the github action 'build-Dev-Docker-Containers' (and blow away and reload docker containers after build on local systems doing builds or rebuild locally).

Run it on the commit that dropped the 'x', with "run all" checked (no entry in its matrix is marked for a branch). Only then do
the images get `:<version>`, which downstream projects pin (WTF's docker builds): Build/Docker/Makefile's tag-images adds it
only when STROIKA_VERSION has no 'x' - run on any other commit, the images get just `:v3` and `:latest`.

To backfill a missed `:<version>`, run it on the release's tag - then on v3-Dev again: every run also pushes `:v3` and
`:latest` (tag-images, push-images), so a run on the tag moves them back to the release's images.

## Do most builds on medusa-windows-dev VM

see <Regression-Tests.md> for steps to run most regression tests

(more notes to add here)
(some must be run on non-dev vm - )
run all builds on medusa-windows-dev except:
    >   vs2k22 builds
    >   docker/wsl windows builds
(those get run on my laptop)

## make lint on each platform

`make lint` runs the checks a build does not (the top Makefile's `lint` target says which), each where it applies to the
configuration's compiler. The release regression runs run it, on each platform's first configuration with assertions off
(on Windows Release-x86, with each Visual Studio - and its layout check on Debug-x86 too), and so do CI's lint jobs on
v3-Release - `lint (Linux)` (clang++-22 Debug), `lint (macOS)` (Release) and `lint (Windows VS2026)`, `lint (Windows
VS2022)` (x86_64 Release). Read each one's output - the regression results' `<Make lint>` section, each job's Log Data -
and, where neither ran it, run it on a built configuration, e.g.:

```bash
make lint CONFIGURATION=Release-x86_64
```

What each kind of finding means:
- **CheckSelfContainedHeaders**: a header that compiles only after some other - an include-order bug. Make it include, or
  declare, what it uses.
- **RunClangTidy**: a bug of a kind `.clang-tidy` names (e.g. an exception that can escape a `noexcept` function). Fix it.
- **CheckMSVCClassLayouts**: a real bug, on MSVC only - MSVC placed a member on top of other data, so writing one changes the
  other. Order the class's members as Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS's doc (Common/StdCompat.h) says, with the order
  MSVC needs behind `#if qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy`, so it is clear why; a class shape that doc
  does not name yet goes in it, and in that define's comment (Common/Private/CompilerAndStdLib_.h).

## Review all the build logs

If anything looks iffy, fix before release (repeat much of above). But when all tests pass adequately (or documneted issues in release notes) - then checkin/commit the release note files (see instructions in <Regression-Tests.md>)


## Checkin results

Before the tag, so that the release holds its own results - and before STROIKA_VERSION changes, as these commands read it:

```bash
VER=`cat STROIKA_VERSION` sh -c 'mv Tests/HistoricalPerformanceRegressionTestResults/PerformanceDump-*$VER*.txt Tests/HistoricalPerformanceRegressionTestResults/3.0/ && git add Tests/HistoricalPerformanceRegressionTestResults/3.0/PerformanceDump-*$VER.txt'
VER=`cat STROIKA_VERSION` sh -c 'mv Tests/HistoricalRegressionTestResults/REGRESSION-TESTS-*-$VER-OUT.txt Tests/HistoricalRegressionTestResults/3.0/ && git add Tests/HistoricalRegressionTestResults/3.0/REGRESSION-TESTS-*-$VER-OUT.txt'
```

Commit them.

## Git tag and push

Tag that commit, and move v3-Release up to it, which starts CI's run of every platform:

```bash
VER=$(tr -d '\r\n' < STROIKA_VERSION)
git push
git tag $VER
git push origin $VER
git push origin $VER:v3-Release
```

## Update STROIKA\_-_VERSION file

First check that Docker Hub has `:<version>` on every image the docker step built - each line should say 200:

```bash
VER=$(tr -d '\r\n' < STROIKA_VERSION); for i in `grep '"container_images"' .github/workflows/build-Dev-Docker-Containers-Matrix.json | grep -o 'sophistsolutionsinc/[a-z0-9-]*' | sort -u`; do echo "$(curl -s -o /dev/null -w '%{http_code}' https://hub.docker.com/v2/repositories/$i/tags/$VER) $i:$VER"; done
```

Then change to next version, including the suffix 'x' on version name.


## github Draft Release

For late cycle releases (relase candidates or final or point releases) - do a github 'draft release' so easier for those versions to get downloaded.
