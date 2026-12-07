# About this project

This project is created by the Stroika Skel utility.

This is folder is a standalone project, which aggregates its dependencies (like Stroika).

## Building

~~~
make all
~~~

or for a quicker build

~~~
make CONFIGURATION=Debug all -j10
~~~

which builds Stroika's libraries for the configuration, then this project - with CMake (CMakeLists.txt), on Stroika's CMake
package, by the configuration's preset (CMakeUserPresets.json, which applying the configuration writes here). So, once
Stroika's libraries are built, an IDE that reads CMake presets (VS Code's CMake Tools) builds it too:

~~~
cmake --preset Debug
cmake --build --preset Debug
~~~

## IDES

Run make apply-configurations first (or build: make all): it makes the default configurations, if there are none, and
writes each one's CMake preset (CMakeUserPresets.json) - without it Visual Studio lists no configurations. Then Visual
Studio opens this directory (File > Open > Folder); VS Code has a workspace, in Workspaces/VSCode.

## Fixes to Stroika before a Stroika release has them

A fix this project needs in Stroika before a release has it goes in ThirdPartyComponents/Stroika/Patches/<version>/ (the
version as ThirdPartyComponents/Stroika/StroikaRoot/STROIKA_VERSION says it), as a .patch file - git diff's output, from
StroikaRoot. make applies each once, before Stroika's scripts or sources are used: it warns where Stroika's own sources
have the fix now (delete the patch then), and stops where a patch does not apply. make distclean and make
latest-submodules take them out again. A directory for another Stroika version is not applied - delete it when
upgrading Stroika.
