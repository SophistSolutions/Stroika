# See https://hub.docker.com/_/microsoft-windows
#   for list of available windows server types.
#
#   It appears empirically, that nanoserver doesn't work with the visual studio installer.
#   servercore is the next smallest, and that appears to work fine.
#
# SEE 
#   https://hub.docker.com/_/microsoft-windows-servercore
#   https://hub.docker.com/_/microsoft-dotnet-framework-sdk/
#        for list of versions
#
ARG BASE_IMAGE=mcr.microsoft.com/windows/servercore:ltsc2025                            ## requres runs_on: windows-2025 in github actions

FROM ${BASE_IMAGE}


#
# VS versions
#       https://learn.microsoft.com/en-us/visualstudio/releases/2026/release-history
#
ARG VS_18_6_2=https://download.visualstudio.microsoft.com/download/pr/471ad3d6-cb2b-4d53-8edf-a9eeade096a5/3cfa3f8fc957f406dc35be713959a85c10b23b9ed9a865626550e8cf676d96a8/vs_BuildTools.exe
ARG VS_18_7_2=https://download.visualstudio.microsoft.com/download/pr/4c1645e2-fb0d-4889-a6b9-3fb6fd3a782f/b7736723c0d5ea2bf11308c2c8d097f039b03ed411a99333912a2f7821b2f7ba/vs_BuildTools.exe
ARG VS_18_9_1=https://download.visualstudio.microsoft.com/download/pr/7834fc97-5a8c-4392-a2a9-ed4b98f77180/e1dcfb35b5b7a285cdf3f877d0bc835c5373999ce0fc78b637c7d5fea2966c05/vs_BuildTools.exe
ARG VS_18_10_3=https://download.visualstudio.microsoft.com/download/pr/e5f740e0-92f9-49d7-ab3b-5d17b84108fd/283d526008bf3ac56ec2c6aeb3102b8ca68b9af75643c8f5d0ee58060a1886bb/vs_BuildTools.exe
ARG VS_18_11_0=https://download.visualstudio.microsoft.com/download/pr/4ee8a2e7-bc71-435a-8180-6703ab4d2017/89341fb2edf12ef29977078fdc72a9e47767ce6895cc297f274bc4a379db4c71/vs_BuildTools.exe
ARG VS_18_12_1=https://download.visualstudio.microsoft.com/download/pr/646c5a89-4d3a-4f43-985e-9c4c6771f304/6a3058c089e2564cac188178cf918d4cca106ea007f04c9f8bc52d7f5d7fe20f/vs_BuildTools.exe
ARG VS_18_13_2=https://download.visualstudio.microsoft.com/download/pr/9c7f87fc-cb71-46b9-8031-d25fdb20ff5a/d21268058d4c823964e42a1dd475b60df473f95ea2a0d4bcdb71b47311c2ab91/vs_BuildTools.exe

# $ProgressPreference = 'SilentlyContinue': Windows PowerShell's progress display slows Invoke-WebRequest many times
# over, and docker build never shows it.
SHELL ["powershell"]
RUN $ProgressPreference = 'SilentlyContinue'; Invoke-WebRequest "$env:VS_18_13_2" \
    -OutFile "$env:TEMP\vs_buildtools.exe" -UseBasicParsing

#
# Where to look for list of these available components?
#   o   visual studio installer tool
#       'export' function and GUI to select.
#       C:\Users\lewis\OneDrive\Documents\.vsconfig
#   o   WebPage
#       https://learn.microsoft.com/en-us/visualstudio/install/workload-component-id-vs-build-tools?view=visualstudio&viewFallbackFrom=vs-2026
#

# According to https://learn.microsoft.com/en-us/visualstudio/install/workload-component-id-vs-build-tools?view=visualstudio&viewFallbackFrom=vs-2026
#   Microsoft.VisualStudio.Workload.VCTools contains many of these below components, but selecting the workload
#   doesn't appear to do anything. So we have to install needed components manually anyhow...

## ALTERNATE COMPONENT LINES TO CONSIDER
#    --add Microsoft.VisualStudio.Component.Windows10SDK.19041 \
#    --add Microsoft.VisualStudio.Component.VC.143 \

# ADD SOON Microsoft.VisualStudio.Component.VC.Modules.x86.x64

#
# recommended or optional from Microsoft.VisualStudio.Workload.VCTools
#
# specific version
    # --add Microsoft.VisualStudio.Component.VC.14.38.17.8.x86.x64 \
    # --add Microsoft.VisualStudio.Component.VC.14.38.17.8.ATL \
    # --add Microsoft.VisualStudio.Component.VC.14.38.17.8.CLI.Support \
    # --add Microsoft.VisualStudio.Component.VC.14.38.17.8.MFC \
# latest ()
    # --add Microsoft.VisualStudio.Component.VC.ATL \
    # --add Microsoft.VisualStudio.Component.VC.ATLMFC \
    # --add Microsoft.VisualStudio.Component.VC.CLI.Support \
    # --add Microsoft.VisualStudio.Component.VC.Tools.x86.x64 \ 

# Probably add soon
    # --add Microsoft.VisualStudio.Component.Vcpkg \

#   WINDOWS SDK:
#       Windows10SDK.20348 is apparently the final Windows 10 SDK (WAG/been this number for a while).
#       Windows10SDK.22621 appears to be a windows 11 SDK (not my typo) - still untested using this instead
#       of the windows 10 SDK... try next release... --LGP 2024-02-24
#ARG USE_WINSDK="--add Microsoft.VisualStudio.Component.Windows11SDK.22621"
ARG USE_WINSDK="--add Microsoft.VisualStudio.Component.Windows11SDK.26100"

# Attempt to save a little space - running out of space on github actions; but didn't materially help --LGP 2024-02-26
# ARG REMOVE_WINSDK="--remove Microsoft.VisualStudio.Component.Windows10SDK.10240 --remove Microsoft.VisualStudio.Component.Windows10SDK.10586 --remove Microsoft.VisualStudio.Component.Windows10SDK.14393 --remove Microsoft.VisualStudio.Component.Windows81SDK"
ARG REMOVE_WINSDK=""

# Microsoft.VisualStudio.Workload.UniversalBuildTools appars to be around 10GB, and doesn't appear needed to build
# Stroika, and bigness causes issues with github actions running out of space, so lose this for now --LGP 2024-02-26
# ARG USE_UniversalBuildTools="--add Microsoft.VisualStudio.Workload.UniversalBuildTools"
ARG USE_UniversalBuildTools=""


# del stuff to minimize space left in the filesystem layer
#
# vs_buildtools.exe's 3010 is success needing a reboot (none in a container), so it is made 0; any other nonzero code
# prints the installer's own logs (bootstrapper, setup errors), which say why, and fails the RUN with that code. Not
# "%ERRORLEVEL%"=="3010": cmd fills %ERRORLEVEL% in when it reads the line, before the installer runs, and a false IF
# counts as success - IF ERRORLEVEL n (code >= n) is tested as it runs, and CALL ... %^ERRORLEVEL% passes the code as
# it is when that CALL runs (the ^ stops cmd filling it in early).
SHELL ["cmd", "/S", "/C"]
# RUN  (wmic logicaldisk get deviceid, freespace, size, description)
RUN %TEMP%\vs_buildtools.exe \
    --installPath "%ProgramFiles%\Microsoft Visual Studio\18\BuildTools" \
    --add Microsoft.VisualStudio.Workload.MSBuildTools  \
    %USE_UniversalBuildTools% \
    --add Microsoft.VisualStudio.Workload.VCTools \
    --add Microsoft.VisualStudio.Component.VC.ASAN \
    --add Microsoft.VisualStudio.Component.VC.CLI.Support \
    --add Microsoft.VisualStudio.Component.VC.CMake.Project \ 
    --add Microsoft.VisualStudio.Component.VC.ATL \
    --add Microsoft.VisualStudio.Component.VC.ATLMFC \
    --add Microsoft.VisualStudio.Component.VC.Tools.x86.x64 \ 
    %USE_WINSDK% \
    %REMOVE_WINSDK% \
    --quiet --wait --norestart --noUpdateInstaller \
    & (IF ERRORLEVEL 3010 IF NOT ERRORLEVEL 3011 cmd /c exit 0) \
    & (CALL cmd /c exit %^ERRORLEVEL% || (CALL powershell -NoProfile -Command "& { param($rc) Get-Content $env:TEMP\dd_bootstrapper_*.log, $env:TEMP\dd_setup_*_errors.log -ErrorAction SilentlyContinue; exit $rc }" %^ERRORLEVEL% & EXIT))
    
# ### NOTE TO RUN
# ###     docker run -v c:\Sandbox:c:\Sandbox -it sophistsolutionsinc/stroika-buildvm-windows-cygin-vs2k26
# ###     docker run -it --storage-opt "size=100GB" sophistsolutionsinc/stroika-buildvm-windows-msys-vs2k26
# ###     see Build/Scripts/RunLocalWindowsDockerRegressionTests
