# SPDX-License-Identifier: GPL-3.0-or-later
find_package(PkgConfig REQUIRED)
pkg_check_modules(GLIBMM REQUIRED IMPORTED_TARGET glibmm-2.4>=2.32 gthread-2.0 sigc++-2.0)
pkg_check_modules(PARTED REQUIRED IMPORTED_TARGET libparted>=3.2)
pkg_check_modules(UUID REQUIRED IMPORTED_TARGET uuid)
find_library(PARTED_RESIZE parted-fs-resize REQUIRED)
find_program(MSGFMT msgfmt REQUIRED)

# The code of GParted, in its own library so that its warnings aren't ours
file(GLOB GPARTED CONFIGURE_DEPENDS gparted/src/*.cc)
add_library(gparted STATIC ${GPARTED})
target_include_directories(gparted SYSTEM PUBLIC gparted gparted/include shim)
target_compile_definitions(gparted PUBLIC HAVE_CONFIG_H ENABLE_NLS GETTEXT_PACKAGE="waldrich-disks-engine")
target_compile_options(gparted PRIVATE "SHELL:-include sys/stat.h" "SHELL:-include glibmm/main.h") # which came with GTK
target_compile_options(gparted PUBLIC -Wno-deprecated-declarations)
target_link_libraries(gparted PUBLIC PkgConfig::GLIBMM PkgConfig::PARTED PkgConfig::UUID ${PARTED_RESIZE} ${CMAKE_DL_LIBS})

add_executable(waldrich-disks-engine-bin main.cpp wire.cpp session.cpp sizing.cpp progress.cpp)
target_compile_definitions(waldrich-disks-engine-bin PRIVATE QT_NO_KEYWORDS LOCALE_DIR="${CMAKE_INSTALL_FULL_LOCALEDIR}")
target_compile_options(waldrich-disks-engine-bin PRIVATE -Wall -Wextra)
target_link_libraries(waldrich-disks-engine-bin PRIVATE gparted Qt6::Core)

configure_file(waldrich-disks-engine.in waldrich-disks-engine @ONLY)
configure_file(policy.in ${APP_ID}.policy @ONLY)

# The translations of GParted, which has them for sixty languages
file(STRINGS gparted/po/LINGUAS LANGUAGES REGEX "^[^#]")
string(REPLACE " " ";" LANGUAGES "${LANGUAGES}")
foreach(language ${LANGUAGES})
    set(out ${CMAKE_CURRENT_BINARY_DIR}/locale/${language}/LC_MESSAGES)
    file(MAKE_DIRECTORY ${out})
    add_custom_command(OUTPUT ${out}/waldrich-disks-engine.mo COMMAND ${MSGFMT} -o ${out}/waldrich-disks-engine.mo ${CMAKE_CURRENT_SOURCE_DIR}/gparted/po/${language}.po
        DEPENDS gparted/po/${language}.po)
    list(APPEND CATALOGS ${out}/waldrich-disks-engine.mo)
endforeach()
add_custom_target(catalogs ALL DEPENDS ${CATALOGS})

install(TARGETS waldrich-disks-engine-bin DESTINATION ${ENGINE_DIR} COMPONENT engine)
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/waldrich-disks-engine DESTINATION ${ENGINE_DIR} COMPONENT engine)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${APP_ID}.policy DESTINATION ${CMAKE_INSTALL_DATADIR}/polkit-1/actions COMPONENT engine)
install(DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/locale/ DESTINATION ${CMAKE_INSTALL_LOCALEDIR} COMPONENT engine)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND) # on images of disks, without root. What is applied to disks needs a virtual machine: see tests/README.md
    add_test(NAME plan COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/tests/test_plan.py)
    set_tests_properties(plan PROPERTIES ENVIRONMENT "ENGINE=$<TARGET_FILE:waldrich-disks-engine-bin>;LC_ALL=C")
endif()
