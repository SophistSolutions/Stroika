#
# c-ares, an asynchronous DNS resolver: its library, static only - not its tools or tests
#
# CHECK FOR UPDATED VERSIONS https://github.com/c-ares/c-ares/releases
#
set (version_ 1.34.9)

StroikaThirdPartyComponent (c-ares
    ARCHIVE c-ares-${version_}.tar.gz
    URLS https://github.com/c-ares/c-ares/releases/download/v${version_}/c-ares-${version_}.tar.gz
    CMAKE_ARGS -DCARES_STATIC=ON -DCARES_SHARED=OFF -DCARES_BUILD_TOOLS=OFF -DCARES_BUILD_TESTS=OFF
)
