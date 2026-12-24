# KeePassXL has its own version. KEEPASSXC_VERSION stays the one of the KeePassXC release
# it is based on, which is what the browser extension and the file format care about.
file(STRINGS "${CMAKE_SOURCE_DIR}/utils/xl-version" KEEPASSXL_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/utils/xl-version")
string(REGEX MATCH "^([0-9]+)\\.([0-9]+)\\.([0-9]+)" _ "${KEEPASSXL_VERSION}")
set(KEEPASSXL_VERSION_MAJOR "${CMAKE_MATCH_1}")
set(KEEPASSXL_VERSION_MINOR "${CMAKE_MATCH_2}")
set(KEEPASSXL_VERSION_PATCH "${CMAKE_MATCH_3}")
add_compile_definitions(KEEPASSXL_VERSION="${KEEPASSXL_VERSION}")
# KeePassXL's git tags must not be taken for KeePassXC versions
set(OVERRIDE_VERSION "${KEEPASSXC_VERSION}")
message(STATUS "KeePassXL ${KEEPASSXL_VERSION}, based on KeePassXC ${KEEPASSXC_VERSION}")
