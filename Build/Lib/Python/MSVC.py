"""
Running MSVC's compiler, cl, as an entry of a configuration's compile_commands.json says - with options changed (syntax only,
writing nothing), and from any of the Pythons a Windows build runs: MSYS2's, Cygwin's or a native one. So paths are spelled
as Windows programs take them, C:/... (which those Pythons take too), and cl is given its command line in a response file:
no POSIX layer splits it, or converts what looks like a POSIX path in it (as MSYS2 does to a native program's arguments).

Python 3.9 or later (the oldest a supported build host has).
"""

import ntpath
import os
import re
import subprocess

import DirectoryLayout

# cl's diagnostics: "file(line): error C2065: ...", "fatal error C1083: ...", "cl : Command line warning D9025 : ..."
ERROR = re.compile(r"\berror [A-Z]+\d+\s*:")
WARNING = re.compile(r"\bwarning [A-Z]+\d+\s*:")

# an argument of a command line as cl reads it: runs of anything but white space, or of anything quoted ("..."), e.g.
# -I"C:\Program Files\..."
_ARGUMENT = re.compile(r'(?:[^\s"]+|"[^"]*")+')
# an option naming a file the compile writes - its object file (/Fo), its debug information (/Fd)
_OUTPUT_OPTION = re.compile(r"[/-]F[od]")


def IsMSVC(compiler):
    """Is compiler (a compile_commands.json entry's) MSVC's cl?"""
    return ntpath.basename(compiler).lower() in ("cl", "cl.exe")


def CompilerAndArguments(entry):
    """(the compiler a compile_commands.json entry runs, the rest of its command line, as cl reads it)"""
    if "arguments" in entry:
        return (entry["arguments"][0], " ".join('"' + a + '"' if re.search(r"\s", a) else a for a in entry["arguments"][1:]))
    m = re.match(r'\s*("[^"]*"|\S+)(.*)$', entry["command"], re.DOTALL)
    return (m[1].strip('"'), m[2])


def Source(entry):
    """the source a compile_commands.json entry compiles, spelled as there - C:/... on Windows - and absolute"""
    file = entry["file"].replace("\\", "/")
    return file if re.match(r"([A-Za-z]:)?/", file) else entry["directory"].replace("\\", "/").rstrip("/") + "/" + file


def WindowsPath(path):
    """path as cl takes it, and compile_commands.json gives it: absolute, C:/..."""
    return DirectoryLayout.AbsoluteDir(path).replace("\\", "/").rstrip("/")


def Arguments(arguments, source=None):
    """cl's arguments (a command line's rest, as CompilerAndArguments gives it), less the options naming a file the compile
    writes - and less source, if given (as Source spells it)"""
    def Kept(argument):
        bare = argument.replace('"', "")
        return not _OUTPUT_OPTION.match(bare) and (source is None or bare.replace("\\", "/").lower() != source.lower())
    return " ".join(a for a in _ARGUMENT.findall(arguments) if Kept(a))


def Run(compiler, arguments, directory, responseFile):
    """
    cl (compiler) run in directory with arguments - given them in responseFile, a C:/... path, which it removes after.
    Returns its subprocess.CompletedProcess, with its stdout and stderr (bytes) apart.
    """
    with open(responseFile, "w") as f:
        f.write(arguments + "\n")
    try:
        # C:/...: the program's path as all three Pythons run it; MSYS2_ARG_CONV_EXCL: MSYS2's passes the arguments unconverted
        return subprocess.run([compiler.replace("\\", "/"), "@" + responseFile], cwd=directory, stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, env=dict(os.environ, MSYS2_ARG_CONV_EXCL="*"))
    finally:
        os.remove(responseFile)


def Version(compiler):
    """cl's version and target, as its banner gives them (e.g. 19.52.37032 for x64) - or its path, if it gives none"""
    banner = subprocess.run([compiler.replace("\\", "/")], stdout=subprocess.PIPE, stderr=subprocess.PIPE).stderr.decode(errors="replace")
    m = re.search(r"Version (\S+) for (\S+)", banner)
    return m[1] + " for " + m[2] if m else compiler
