#
# Howard Hinnant's date library - its time zone library, date-tz, which C++20's time zone database was standardized from -
# used only where the standard library lacks that database (configure's NeedsHinnantDate_). It reads the operating system's
# time zone files (USE_SYSTEM_TZ_DB), so has no download code (no libcurl) and ships no data.
# https://github.com/HowardHinnant/date/releases
#
set (version_ 3.0.6)

StroikaThirdPartyComponent (HinnantDate
    ARCHIVE HinnantDate-${version_}.zip
    URLS https://github.com/HowardHinnant/date/archive/refs/tags/v${version_}.zip
    CMAKE_ARGS -DBUILD_TZ_LIB=ON -DUSE_SYSTEM_TZ_DB=ON -DBUILD_SHARED_LIBS=OFF -DENABLE_DATE_TESTING=OFF -DCMAKE_INSTALL_LIBDIR=lib
    # its own date.pc names the directory it is installed into (in its build folder, when it is built for Conan's cache): Stroika's
    # names its own, and gives the definition its headers are built with
    INSTALL_COMMAND "${CMAKE_COMMAND}" --install <BINARY_DIR>
            COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_SOURCE_DIR}/date.pc" "${STROIKA_BUILDS_DIR}lib/pkgconfig/date.pc"
)
