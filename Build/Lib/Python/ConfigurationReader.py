"""
Reads a configuration - ConfigurationFiles/<name>.xml (wherever StroikaConfigurationFilesDir is: DirectoryLayout.py), as
configure writes it: each element of <Configuration> is a parameter, its text the value (unescaped, as for any XML), and
<ExtraMakeDefines> the list of its <MakeDefine>s.

Python 3.9 or later (the oldest a supported build host has).
"""

# A GetConfigurationParameter call spends nearly all its time starting Python and importing modules, so this file, and
# DirectoryLayout.py, import few: xml.parsers.expat loads much less than xml.etree
import sys
import xml.parsers.expat

if sys.platform == "win32":  # (run as python3 SCRIPT, say - each script's #! line names a POSIX one)
    sys.exit("Stroika's build scripts need a POSIX python3 - on Windows, MSYS2's (pacman -S python) or Cygwin's - not a native Windows one")

import DirectoryLayout  # noqa: E402

# Bytes are decoded as latin-1, which maps each byte to one character and back, so values round-trip exactly - the file
# names no encoding, and what is written from its values (e.g. Toolchain.cmake) is encoded the same way
ENCODING = "latin-1"


class _State:
    lastReadConfig = None
    configuration = {}
    extraMakeDefines = []


def _ReadConfigFile(path):
    try:
        with open(path, "rb") as f:
            data = f.read().decode(ENCODING)
    except OSError:
        sys.stderr.write("Cannot GetConfigurationParameter: Unable to open " + path + "\n")
        sys.exit(1)
    elements = []  # those open: each its [tag, text]

    def Start(tag, attributes):
        elements.append([tag, ""])

    def Text(text):
        elements[-1][1] += text

    def End(tag):
        text = elements.pop()[1]
        if [tag, len(elements)] == ["MakeDefine", 2] and elements[1][0] == "ExtraMakeDefines":
            _State.extraMakeDefines.append(text)
        elif len(elements) == 1 and tag != "ExtraMakeDefines":  # in <Configuration>
            _State.configuration[tag] = text

    parser = xml.parsers.expat.ParserCreate()
    parser.StartElementHandler = Start
    parser.CharacterDataHandler = Text
    parser.EndElementHandler = End
    try:
        parser.Parse(data, True)
    except xml.parsers.expat.ExpatError as e:
        sys.stderr.write("Cannot read " + path + " (" + str(e) + "): re-run configure for it (make reconfigure)\n")
        sys.exit(1)


def GetConfigurationParameter(configName, paramName):
    """
    The value of paramName in configuration configName, as a str ("" if unset) - or, for "ExtraMakeDefines", a list of
    them. Exits the process (status 1, after printing why to stderr) if that configuration's file cannot be opened, or is not
    well-formed XML.
    """
    if _State.lastReadConfig != configName:
        _State.extraMakeDefines = []
        _State.configuration = {}
        _ReadConfigFile(DirectoryLayout.CONFIGURATION_FILES_DIR + configName + ".xml")
        _State.lastReadConfig = configName

    if paramName == "ExtraMakeDefines":
        return list(_State.extraMakeDefines)

    result = _State.configuration.get(paramName, "")

    # aliases (deprecated)
    if result == "":
        if paramName == "CompilerDriver-C":
            return GetConfigurationParameter(configName, "CC")
        if paramName == "CompilerDriver-C++":
            return GetConfigurationParameter(configName, "CXX")

    # defaults
    if result == "" and paramName in ("LIB_SUFFIX", "OBJ_SUFFIX", "EXE_SUFFIX"):
        buildPlatform = GetConfigurationParameter(configName, "BuildPlatform")
        unix, visualStudio = {"LIB_SUFFIX": (".a", ".lib"), "OBJ_SUFFIX": (".o", ".obj"), "EXE_SUFFIX": ("", ".exe")}[paramName]
        if buildPlatform == "Unix":
            return unix
        if buildPlatform.startswith("VisualStudio.Net"):
            return visualStudio
    return result


def GetBuildPlatform(configName):
    return GetConfigurationParameter(configName, "BuildPlatform")


def GetBuildPlatformIfAny(configName):
    return GetConfigurationParameter(configName, "BuildPlatform")
