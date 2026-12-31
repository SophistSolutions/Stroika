# **_Regression Tests_**

## Background

This is the test script I use to test each release. It assumes appropriately setup machines on
my local network.

For what these runs cover - which compilers and standard libraries, and how that compares with what
GitHub Actions covers - see
[Supported Platforms and Compilers](SupportedPlatformsAndCompilers.md).

To simply run the regression tests on your system, use (on that sysmtem)

```bash
./Build/Scripts/RegressionTests
```

## Pre-requisites

### MongoDB

If you wish to test against mongodb, a mongo instance can be setup as:

~~~bash
docker run --name mongodb -d -p 27017:27017 -e MONGO_INITDB_ROOT_USERNAME=admin -e MONGO_INITDB_ROOT_PASSWORD=pass mongo:latest
~~~

or 

~~~bash
docker run --name mongodb -d -p 27017:27017 -e MONGO_INITDB_ROOT_USERNAME=admin -e MONGO_INITDB_ROOT_PASSWORD=pass --restart=unless-stopped mongo:latest
~~~

Then pass this ENV variable to the regression tests

~~~bash
MONGO_CONNECTION_STRING=mongodb://admin:pass@localhost:27017
~~~

or 

~~~bash
MONGO_CONNECTION_STRING=mongodb://admin:pass@medusa.lan:27017
~~~

For my home regression tests, I run that on 'medusa', and use MONGO_CONNECTION_STRING=mongodb://admin:pass@medusa.lan:27017

### Dev Docker Containers

~~~
make build-images stroika-dev-containers start-stroika-dev-containers
~~~


## File Output (for each \$TEST_TARGET)

- PerformanceDump-$TEST_TARGET-$VER.txt
- REGRESSION-TESTS-$TEST_TARGET-$VER-OUT.txt

## Tests run for each release (currently used \$TEST_TARGET values)

These can all be run at the same time (each in a separate bash shell window). Most of them
do work remotely on other machines (MACHINE=ARG), and then copy back results to this machine where I can
checkin from one spot.

Times below are approximate, from what the runs actually recorded - every run ends with a
`Finished at ... (N minutes)` line in `Tests/HistoricalRegressionTestResults` - and are for a medusa running nothing
else: runs sharing it (its docker runs, and medusa-windows-dev, a VM on it) slow each other, up to twice as long, so a
run made beside another is not counted. To recompute:

  ```bash
  grep -h 'Finished at' Tests/HistoricalRegressionTestResults/REGRESSION-TESTS-*-OUT.txt
  ```

Last updated from the 3.0d25 release runs (2026-10-12 to 10-21), and Ubuntu2610_x86_64's first runs (2026-11-14). A
run that did not build and run in full is not counted - its target keeps its earlier estimate (Ubuntu2404_x86_64 this
time).

- \$TEST_TARGET=MacOS_XCode26_m1

  (takes about 3 h; -j3 because the Mac has 8 GB of memory - more jobs swap, and build slower)

  ```bash
  MACHINE=lewis-Mac2 USE_TEST_BASENAME=MacOS_XCode26_m1 PARALELLMAKEFLAG=-j3 \
      MONGO_CONNECTION_STRING=mongodb://admin:pass@medusa.lan:27017 \
      ./Build/Scripts/RunRemoteRegressionTests
  ```

- \$TEST_TARGET=Windows_VS2k22

  (on windows bash shell run; takes about 5 h on medusa-windows-dev vm)

  ```bash
  USE_TEST_BASENAME=Windows_`./Build/Scripts/DetectedHostOS`_VS2k22 PLATFORM=VisualStudio.Net-2022 \
    MONGO_CONNECTION_STRING=mongodb://admin:pass@medusa.lan:27017 \
      ./Build/Scripts/RegressionTests
  ```

- \$TEST_TARGET=Windows_VS2k26

  (on windows bash shell run; takes about 5.5 h on medusa-windows-dev vm)

  ```bash
  USE_TEST_BASENAME=Windows_`./Build/Scripts/DetectedHostOS`_VS2k26 PLATFORM=VisualStudio.Net-2026 \
    MONGO_CONNECTION_STRING=mongodb://admin:pass@medusa.lan:27017 \
      ./Build/Scripts/RegressionTests
  ```

- \$TEST_TARGET=Ubuntu2204_x86_64

  (remote execute on machine medusa using docker and copy back results; takes about 4.5 h)

  ```bash
  RUN_IN_DOCKER=1 \
      USE_TEST_BASENAME=Ubuntu2204_x86_64 \
      BUILD_CONFIGURATIONS_MAKEFILE_TARGET=basic-unix-test-configurations \
      MONGO_CONNECTION_STRING=mongodb://admin:pass@medusa.lan:27017 \
      CONTAINER_IMAGE=sophistsolutionsinc/stroika-buildvm-ubuntu2204-regression-tests \
      MACHINE=medusa.lan \
      ./Build/Scripts/RunRemoteRegressionTests
  ```

- \$TEST_TARGET=Ubuntu2404_x86_64

  (remote execute on machine medusa using docker and copy back results; takes about 9.5 h)

  ```bash
  RUN_IN_DOCKER=1 \
      USE_TEST_BASENAME=Ubuntu2404_x86_64 \
      BUILD_CONFIGURATIONS_MAKEFILE_TARGET=basic-unix-test-configurations \
      MONGO_CONNECTION_STRING=mongodb://admin:pass@medusa.lan:27017 \
      CONTAINER_IMAGE=sophistsolutionsinc/stroika-buildvm-ubuntu2404-regression-tests \
      MACHINE=medusa.lan \
      ./Build/Scripts/RunRemoteRegressionTests
  ```

- \$TEST_TARGET=Ubuntu2604_x86_64

  (remote execute on machine medusa using docker and copy back results; takes about 11 h)

  ```bash
  RUN_IN_DOCKER=1 \
      USE_TEST_BASENAME=Ubuntu2604_x86_64 \
      BUILD_CONFIGURATIONS_MAKEFILE_TARGET=basic-unix-test-configurations \
      MONGO_CONNECTION_STRING=mongodb://admin:pass@medusa.lan:27017 \
      CONTAINER_IMAGE=sophistsolutionsinc/stroika-buildvm-ubuntu2604-regression-tests \
      MACHINE=medusa.lan \
      ./Build/Scripts/RunRemoteRegressionTests
  ```

- \$TEST_TARGET=Ubuntu2610_x86_64

  (remote execute on machine medusa using docker and copy back results; takes about 5.5 h)

  ```bash
  RUN_IN_DOCKER=1 \
      USE_TEST_BASENAME=Ubuntu2610_x86_64 \
      BUILD_CONFIGURATIONS_MAKEFILE_TARGET=basic-unix-test-configurations \
      MONGO_CONNECTION_STRING=mongodb://admin:pass@medusa.lan:27017 \
      CONTAINER_IMAGE=sophistsolutionsinc/stroika-buildvm-ubuntu2610-regression-tests \
      MACHINE=medusa.lan \
      ./Build/Scripts/RunRemoteRegressionTests
  ```

- Raspberry Pi (armhf, and aarch64 from 24.04 on) - one run per Ubuntu LTS build host. The 22.04 run is
  the only home of the oldest armhf compilers (g++-11/12), so it is not redundant with the other two.

  Remote execute on machine medusa: the cross-compile happens in docker there, then each test is copied
  to raspberrypi and run INSIDE an arm container of the build host's own Ubuntu release
  (`RASPBERRYPI_REMOTE_DOCKER_IMAGE`). That makes the test's runtime match the sysroot the cross
  compiler built against, whatever OS the Pi itself runs: a binary built on Ubuntu N can need up to
  Ubuntu N's glibc (26.04's Test02 needs `GLIBC_2.43`). The image is Docker's `buildpack-deps:CODENAME`
  (jammy, noble, resolute) rather than plain `ubuntu:N`: the same Ubuntu underneath, so the same glibc,
  plus tools some tests run - `make`, `awk`, `openssl` - which plain `ubuntu` lacks, so those tests warn
  instead (https://github.com/SophistSolutions/Stroika/issues/1200). The price is about 800 MB per image
  on the Pi's SD card, pulled once. Drop `RASPBERRYPI_REMOTE_DOCKER_IMAGE` to run natively on the Pi
  instead. The aarch64 configurations run the same way in
  `RASPBERRYPI_REMOTE_DOCKER_IMAGE_AARCH64`, and have no native option (the Pi's userland is armhf):
  left unset, they are built but their tests are skipped. The Pi needs docker (Raspberry Pi OS 13,
  64-bit kernel - see https://github.com/SophistSolutions/Stroika/issues/1171). Pi test time,
  measured 2026-09-23 in the 26.04 containers: about 11 min per release configuration (armhf or
  aarch64), 13 for release-sanitize_address, 23 for debug-sanitize_undefined - small next to the
  builds. A compiler both 24.04 and 26.04 have (armhf g++-13/14) gets its release configuration on both
  but its sanitizer configurations on 26.04 only, and the only armhf asan configuration is g++-14
  (https://github.com/SophistSolutions/Stroika/issues/1174). So the Pi time per run is about 20 min for
  22.04, 45 min for 24.04, and 3 hours for 26.04.

- \$TEST_TARGET=Ubuntu2204-Cross-Compile2RaspberryPi

  (takes about 1.25 h, builds included)

  ```bash
  RUN_IN_DOCKER=1 \
      USE_TEST_BASENAME=Ubuntu2204-Cross-Compile2RaspberryPi \
      RASPBERRYPI_REMOTE_MACHINE=raspberrypi.lan \
      RASPBERRYPI_REMOTE_DOCKER_IMAGE=arm32v7/buildpack-deps:jammy \
      BUILD_CONFIGURATIONS_MAKEFILE_TARGET=raspberrypi-cross-compile-test-configurations \
      MONGO_CONNECTION_STRING=mongodb://admin:pass@medusa.lan:27017 \
      CONTAINER_IMAGE=sophistsolutionsinc/stroika-buildvm-ubuntu2204-regression-tests \
      MACHINE=medusa.lan \
      ./Build/Scripts/RunRemoteRegressionTests
  ```

- \$TEST_TARGET=Ubuntu2404-Cross-Compile2RaspberryPi

  (takes about 2 h, builds included)

  ```bash
  RUN_IN_DOCKER=1 \
      USE_TEST_BASENAME=Ubuntu2404-Cross-Compile2RaspberryPi \
      RASPBERRYPI_REMOTE_MACHINE=raspberrypi.lan \
      RASPBERRYPI_REMOTE_DOCKER_IMAGE=arm32v7/buildpack-deps:noble \
      RASPBERRYPI_REMOTE_DOCKER_IMAGE_AARCH64=arm64v8/buildpack-deps:noble \
      BUILD_CONFIGURATIONS_MAKEFILE_TARGET=raspberrypi-cross-compile-test-configurations \
      MONGO_CONNECTION_STRING=mongodb://admin:pass@medusa.lan:27017 \
      CONTAINER_IMAGE=sophistsolutionsinc/stroika-buildvm-ubuntu2404-regression-tests \
      MACHINE=medusa.lan \
      ./Build/Scripts/RunRemoteRegressionTests
  ```

- \$TEST_TARGET=Ubuntu2604-Cross-Compile2RaspberryPi

  (takes about 7.5 h, builds included)

  ```bash
  RUN_IN_DOCKER=1 \
      USE_TEST_BASENAME=Ubuntu2604-Cross-Compile2RaspberryPi \
      RASPBERRYPI_REMOTE_MACHINE=raspberrypi.lan \
      RASPBERRYPI_REMOTE_DOCKER_IMAGE=arm32v7/buildpack-deps:resolute \
      RASPBERRYPI_REMOTE_DOCKER_IMAGE_AARCH64=arm64v8/buildpack-deps:resolute \
      BUILD_CONFIGURATIONS_MAKEFILE_TARGET=raspberrypi-cross-compile-test-configurations \
      MONGO_CONNECTION_STRING=mongodb://admin:pass@medusa.lan:27017 \
      CONTAINER_IMAGE=sophistsolutionsinc/stroika-buildvm-ubuntu2604-regression-tests \
      MACHINE=medusa.lan \
      ./Build/Scripts/RunRemoteRegressionTests
  ```

  Each `RUN_IN_DOCKER=1` run keeps Conan's cache in a docker volume on MACHINE named for its test,
  `<USE_TEST_BASENAME>-conan-cache` (as `Ubuntu2604_x86_64-conan-cache`), holding what its last run used - so a run builds
  only the third-party components changed since. A change to a file every component's recipe exports (ThirdPartyComponents'
  conanfile.py, StroikaDeploy.py, StroikaThirdPartyComponent.cmake, RemoveFiles.cmake) changes them all, here and in the
  Windows runs below. `docker system df -v` (on MACHINE) shows the volumes' sizes; `docker volume rm <name>` starts one
  afresh; `CONAN_CACHE_VOLUME=` (empty) runs without one.


- Docker windows tests

  (takes 4.5 to 6.5 h each, and there are four of them - much the most expensive target)

Must be done on a Windows machine - medusa-windows-dev runs them (docker with hyperv isolation)

  There are four of these images (see `Build/Docker/Makefile`): cygwin and msys, each on a
  VisualStudio.Net-2022 and a VisualStudio.Net-2026 base.

  ```bash
  for var in  "Cygwin-VS2k22" "MSYS-VS2k22" "Cygwin-VS2k26" "MSYS-VS2k26" ; do LCV=`echo "${var}" | tr '[:upper:]' '[:lower:]'` MONGO_CONNECTION_STRING=mongodb://admin:pass@medusa.lan:27017 CONTAINER_IMAGE=sophistsolutionsinc/stroika-buildvm-windows-${LCV} USE_TEST_BASENAME=Windows-${var}-In-Docker ./Build/Scripts/RunLocalWindowsDockerRegressionTests ; done
  ```

  OR alternatively

  ```sh
  MONGO_CONNECTION_STRING=mongodb://admin:pass@medusa.lan:27017 \
    CONTAINER_IMAGE=sophistsolutionsinc/stroika-buildvm-windows-cygwin-vs2k22 USE_TEST_BASENAME=Windows-Cygwin-VS2k22-In-Docker ./Build/Scripts/RunLocalWindowsDockerRegressionTests
  MONGO_CONNECTION_STRING=mongodb://admin:pass@medusa.lan:27017 \
    CONTAINER_IMAGE=sophistsolutionsinc/stroika-buildvm-windows-msys-vs2k22 USE_TEST_BASENAME=Windows-MSYS-VS2k22-In-Docker ./Build/Scripts/RunLocalWindowsDockerRegressionTests
  MONGO_CONNECTION_STRING=mongodb://admin:pass@medusa.lan:27017 \
    CONTAINER_IMAGE=sophistsolutionsinc/stroika-buildvm-windows-cygwin-vs2k26 USE_TEST_BASENAME=Windows-Cygwin-VS2k26-In-Docker ./Build/Scripts/RunLocalWindowsDockerRegressionTests
  MONGO_CONNECTION_STRING=mongodb://admin:pass@medusa.lan:27017 \
    CONTAINER_IMAGE=sophistsolutionsinc/stroika-buildvm-windows-msys-vs2k26 USE_TEST_BASENAME=Windows-MSYS-VS2k26-In-Docker ./Build/Scripts/RunLocalWindowsDockerRegressionTests
  ```

  Each image's runs keep Conan's cache in a docker volume of their own, `<image>-conan-cache` (as
  `stroika-buildvm-windows-msys-vs2k26-conan-cache`), so a run builds only the third-party components changed since the
  last. Do not have the MSYS and Cygwin images share one: native Windows builds share a cache between the two shells, so it is
  these runs, and CI's jobs, that test building the components from each shell. `docker system df -v` shows the volumes'
  sizes; `docker volume rm <name>` starts one afresh; `CONAN_CACHE_VOLUME=` (empty) runs without one.

- WSL (tested on Ubuntu 26.04) test
  (inside WSL2 bash prompt)
  (may work on WSL1, but very slow, and not worth it - just test WSL2 from now on)
  (takes about 8 h on medusa-windows-dev)
  (no TSAN, deliberately: it needs `vm.mmap_rnd_bits=28`, weakening ASLR for the whole WSL VM, and Ubuntu2604_x86_64
  already runs it with the same g++)

On WINDOWS:

  ```bash
  STROIKA_WSL_REGTEST_DIR=/var/tmp/Stroika-Build-Dir-WSL_Ubuntu_Simple MONGO_CONNECTION_STRING=mongodb://admin:pass@medusa.lan:27017 Build/Scripts/RunLocalWSLRegressionTests
  ```

  STROIKA_WSL_REGTEST_DIR because the default, ~/Sandbox/..., is on the Windows drive (far slower) wherever ~/Sandbox
  is a symbolic link to /mnt/c/Sandbox. /var/tmp, not /tmp - on Ubuntu 25.10+ /tmp is a RAM-backed tmpfs, too small
  for the build.


#### NOTES

- if you have trouble resolving names inside docker you can use

  EXTRA_DOCKER_ARGS=" --add-host medusa:`./Build/Scripts/ResolveIP medusa` "
  EXTRA_DOCKER_ARGS=" --add-host medusa:`./Build/Scripts/ResolveIP medusa`  --add-host raspberrypi:`./Build/Scripts/ResolveIP raspberrypi.lan` "
