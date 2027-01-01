"""
One of Stroika's third-party components, stroika-<directory> (in lower case, as Conan requires): ThirdPartyComponents/
<directory>, built by its own recipe there (StroikaThirdPartyComponent.cmake) - not by Conan, which only keeps what it builds,
in its cache: so a configuration builds each component once, and every build tree on the machine finds it there after that.
ConanSteps.cmake builds it, and runs Conan: conan export-pkg, which calls package () here, puts what it built into the cache.

What identifies a package:
  - its version: its recipe's (set (version_ ...)), given as Conan's --version;
  - its recipe revision: a digest of the files that build it (export_sources) - StroikaThirdPartyComponent.cmake,
    RemoveFiles.cmake and its directory, and StroikaDeploy.py - so editing them builds it again;
  - the option "configuration": a digest of what the component's build uses of the configuration - its compilers and flags,
    and the Stroika settings its recipe names (StroikaConanConfiguration_, in ThirdPartyComponents/CMakeLists.txt). No Conan
    settings: the compilers and flags are the configuration's;
  - the options "depends" and "tools": the components it is built on, and the tools its build runs (StroikaComponent's
    DEPENDS and TOOLS, in ThirdPartyComponents/CMakeLists.txt), each "stroika-<directory>/<version>", comma-separated - and
    each of those components' packages: built on another, it is built again.
Where the configuration is, and where the component is built, are no part of a package's identity.

A component is built in a folder of its own (self.build_folder) and installed into a directory there, install/ - which first
holds the components it is built on, and the tools its build runs (as the configuration's Builds directory does, for a
component built there), as StroikaDeploy.py copied them, listing them in stroika-staged.json. Its package is just what its own
install adds - packaged with that directory's path (stroika-install-prefix.txt), which StroikaDeploy.py, copying the package
into a configuration's Builds directory, replaces in each text file by that directory. With the configuration's
STROIKA_THIRD_PARTY_SOURCES, the package carries the component's sources too (src/<directory>), for its debug information to
name once deployed (StroikaThirdPartyComponent.cmake).
"""

import json
import os
import shutil

from conan import ConanFile
from conan.tools.files import copy, save

from StroikaDeploy import INSTALL_PREFIX_FILE, Digest


class StroikaThirdPartyComponent(ConanFile):
    options = {"configuration": ["ANY"], "depends": ["ANY"], "tools": ["ANY"]}
    default_options = {"depends": "", "tools": ""}
    exports = ("StroikaDeploy.py",)

    def _directory(self, folder):
        # its directory in folder: the package's name is stroika-<directory> in lower case, as Conan requires of names
        name = self.name[len("stroika-"):]
        return next(d for d in os.listdir(folder) if d.lower() == name and os.path.isdir(os.path.join(folder, d)))

    @property
    def _installPrefix(self):
        return os.path.join(self.build_folder, "install").replace("\\", "/")

    def export_sources(self):
        # what builds it: StroikaThirdPartyComponent.cmake, RemoveFiles.cmake, and its directory - less the sources make's
        # own build (before Stroika v3.0d26) extracted there, CURRENT and ORIGS, which an older tree may still hold
        copy(self, "StroikaThirdPartyComponent.cmake", self.recipe_folder, self.export_sources_folder)
        copy(self, "RemoveFiles.cmake", self.recipe_folder, self.export_sources_folder)
        directory = self._directory(self.recipe_folder)
        copy(self, "*", os.path.join(self.recipe_folder, directory), os.path.join(self.export_sources_folder, directory),
             excludes=("CURRENT*", "ORIGS*", "ORIGs*"))

    def requirements(self):
        for reference in filter(None, str(self.options.depends).split(",")):
            self.requires(reference)

    def build_requirements(self):
        for reference in filter(None, str(self.options.tools).split(",")):
            self.tool_requires(reference)

    def package_id(self):
        # the packages of the components it is built on, not just their versions: their headers and libraries are built in
        self.info.requires.full_mode()

    def package(self):
        # what its install added: each file but those of the components it is built on, and the tools, as they were copied in
        # (none copied in: no list)
        staged = {}
        stagedFile = os.path.join(self.build_folder, "stroika-staged.json")
        if os.path.isfile(stagedFile):
            with open(stagedFile) as f:
                staged = json.load(f)
        for directory, _, files in os.walk(self._installPrefix):
            for name in files:
                source = os.path.join(directory, name)
                relative = os.path.relpath(source, self._installPrefix)
                if relative in staged:
                    with open(source, "rb") as f:
                        if Digest(f.read()) == staged[relative]:
                            continue
                destination = os.path.join(self.package_folder, relative)
                os.makedirs(os.path.dirname(destination), exist_ok=True)
                shutil.copy2(source, destination, follow_symlinks=False)
        # its sources, as src/<directory>, where its debug information names them once deployed - those of its binary
        # directory's files that the build listed (StroikaThirdPartyComponent.cmake: none, without STROIKA_THIRD_PARTY_SOURCES)
        directory = self._directory(self.source_folder)
        binary = os.path.join(self.build_folder, "build", directory)
        listed = os.path.join(binary, "package-sources.txt")
        if os.path.isfile(listed):
            with open(listed) as f:
                for pattern in filter(None, (line.strip() for line in f)):
                    copy(self, pattern, binary, os.path.join(self.package_folder, "src", directory), excludes=("*/CMakeFiles/*",))
        save(self, os.path.join(self.package_folder, INSTALL_PREFIX_FILE), self._installPrefix)
