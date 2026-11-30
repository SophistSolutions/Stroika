FROM sophistsolutionsinc/stroika-buildvm-ubuntu2604-small

# Get latest packages system, so can do installs
RUN apt-get update

#locale support not strictly required, but some regression tests depend on it
RUN apt-get -qq install -y locales && locale-gen en_US en_US.UTF-8

# Just to echo information in regression test output
RUN apt-get -qq install -y lsb-release

#install the latest (C++20 compat) g++ compilers
RUN apt-get -qq install -y g++-12 g++-13 g++-14 g++-15 g++-16; \
    apt-get -qq clean -y;

#Just so we test this in installers (some samples build rpm installers)
RUN apt-get -qq install -y rpm; \
    apt-get -qq clean -y;

#the clang compilers, each with libclang-rt-N-dev (the sanitizer runtimes the debug configurations link) and llvm-N
#(llvm-ar-N and llvm-ranlib-N, a clang configuration's AR and RANLIB) - named, as clang-N only recommends them (llvm-N
#through llvm-N-dev), and apt skips a recommended package it cannot install without a word; libc++ for the newest only:
#installing one libc++-N-dev removes the others
RUN apt-get -qq update && \
    apt-get -qq install -y clang-17 lld-17 libclang-rt-17-dev llvm-17 && \
    apt-get -qq install -y clang-18 lld-18 libclang-rt-18-dev llvm-18 && \
    apt-get -qq install -y clang-19 lld-19 libclang-rt-19-dev llvm-19 && \
    apt-get -qq install -y clang-20 lld-20 libclang-rt-20-dev llvm-20 && \
    apt-get -qq install -y clang-21 lld-21 libclang-rt-21-dev llvm-21 && \
    apt-get -qq install -y clang-22 lld-22 libclang-rt-22-dev llvm-22 libc++-22-dev libc++abi-22-dev && \
    apt-get -qq clean -y

#Only needed to run with valgrind regtests
RUN apt-get -qq install -y valgrind; \
    apt-get -qq clean -y;

#gdb: to debug a test that crashes or hangs, also from a sibling container of this image (AGENTS.md, "A hung test inside a
#release regression container"). Named itself: valgrind, where installed, only recommends it
RUN apt-get -qq install -y gdb && \
    apt-get -qq clean -y

# Cross-compile tests for ARM (iputils-ping is how we detect if machine exists to run regtests on)
#     arm-linux-gnueabihf = 32-bit ARM (armhf), aarch64-linux-gnu = 64-bit ARM (arm64)
RUN apt-get -qq install -y g++-13-arm-linux-gnueabihf g++-14-arm-linux-gnueabihf iputils-ping; \
    apt-get -qq clean -y;
# Uses && (unlike the line above) so a missing package fails the image build - a cross compiler absent
# from the image fails nothing later, --only-if-has-compiler just skips its configurations. Refreshes the
# package lists itself because earlier layers may come from cache, with lists too stale to install from.
# g++-16 cross is deliberately omitted: as packaged here it is several times the size of any other cross
# toolchain, and the native g++-16 above already exercises that compiler.
RUN apt-get -qq update && \
    apt-get -qq install -y g++-15-arm-linux-gnueabihf && \
    apt-get -qq install -y g++-13-aarch64-linux-gnu g++-14-aarch64-linux-gnu g++-15-aarch64-linux-gnu && \
    apt-get -qq clean -y

## Because whatever comes with 24.04 stopped working with quasar 2024-12-18
ARG NODE_MAJOR=26
RUN apt-get install -y curl; \
    apt-get -qq clean -y;
RUN curl -fsSL https://deb.nodesource.com/setup_${NODE_MAJOR}.x | sudo -E bash -

# Used for Samples/HTMLUI (not needed - autodetected - but good to test)
RUN apt-get update; apt-get install -y nodejs ;apt-get install -y  npm ; npm i -g npm @quasar/cli; \
    apt-get -qq clean -y;
