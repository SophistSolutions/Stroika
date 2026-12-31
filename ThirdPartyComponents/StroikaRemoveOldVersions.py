"""
Conan's second deployer (conan install --deployer, after StroikaDeploy.py) for Stroika's third-party components: removes
from the deployer folder - the configuration's Builds directory - the CMake package folders an earlier version of a
component left there, those naming a version in lib/cmake (boost_json-1.92.0, once boost is 1.93.0). A CMake build keeps
where it found a package (boost_json_DIR, in CMakeCache.txt) as long as the folder is there, so would go on using the old
version's - and looks again once it is gone.

A file of its own, not part of StroikaDeploy.py: that is part of each component's identity in Conan's cache (conanfile.py).
"""

import os
import re
import shutil

# <name>-<version>
_VERSIONED = re.compile(r"(.+)-\d+(\.\d+)*")


def _VersionedFolders(directory):
    """The folders in directory named <name>-<version>, each with its <name>"""
    if not os.path.isdir(directory):
        return {}
    return {entry: match[1] for entry in os.listdir(directory)
            if (match := _VERSIONED.fullmatch(entry)) and os.path.isdir(os.path.join(directory, entry))}


def deploy(graph, output_folder, **kwargs):
    # what the packages deployed now hold
    deployed = {}
    for node in graph.nodes[1:]:  # [0] is the consumer, the command line
        if node.context == "host":
            deployed.update(_VersionedFolders(os.path.join(node.conanfile.package_folder, "lib", "cmake")))
    names = set(deployed.values())
    cmakeDirectory = os.path.join(output_folder, "lib", "cmake")
    for folder, name in _VersionedFolders(cmakeDirectory).items():
        if name in names and folder not in deployed:
            shutil.rmtree(os.path.join(cmakeDirectory, folder))
