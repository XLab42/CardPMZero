#
# SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
#
# SPDX-License-Identifier: MIT
# Packaging and install layout for CardputerZero Debian builds.

include(GNUInstallDirs)

set(APP_DISPLAY_NAME "Card_PM_Zero" CACHE STRING "Human-readable application name used by launchers and package filename")
set(APP_DEBIAN_REVISION "rev1" CACHE STRING "Debian package revision/vendor suffix")
set(APP_DEBIAN_ARCHITECTURE "arm64" CACHE STRING "Debian package architecture")
# Deliberately a placeholder: the store rejects packages whose Maintainer is
# still a template/M5Stack identity, so set your own name and email here.
set(APP_MAINTAINER "XEMON at XLab42 <223752974+XLab42@users.noreply.github.com>" CACHE STRING "Debian package maintainer")
set(APP_PACKAGE_DESCRIPTION "Proxmark3-centric RFID/NFC tool for CardputerZero" CACHE STRING "Debian package summary")
set(APP_INSTALL_SYSTEMD_SERVICE OFF CACHE BOOL "Install a systemd service file for embedded deployments")

set(APP_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/package")
configure_file(
    "${CMAKE_CURRENT_LIST_DIR}/templates/app.desktop.in"
    "${APP_GENERATED_DIR}/${PROJECT_NAME}.desktop"
    @ONLY
)

if(APP_INSTALL_SYSTEMD_SERVICE)
    configure_file(
        "${CMAKE_CURRENT_LIST_DIR}/templates/app.service.in"
        "${APP_GENERATED_DIR}/${PROJECT_NAME}.service"
        @ONLY
    )
endif()

install(TARGETS ${PROJECT_NAME}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/config/cardpmzero.conf"
    DESTINATION "/etc"
)

install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/assets/audio/"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/${APP_NAME}/audio"
    PATTERN ".DS_Store" EXCLUDE
)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/${APP_NAME}/fonts"
    PATTERN ".DS_Store" EXCLUDE
)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/assets/images/"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/${APP_NAME}/images"
    PATTERN ".DS_Store" EXCLUDE
)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/assets/images/"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/APPLaunch/share/images"
    FILES_MATCHING
    PATTERN "cardpmzero*.png"
)

install(FILES "${APP_GENERATED_DIR}/${PROJECT_NAME}.desktop"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/APPLaunch/applications"
)

if(APP_INSTALL_SYSTEMD_SERVICE)
    install(FILES "${APP_GENERATED_DIR}/${PROJECT_NAME}.service"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/systemd/system"
    )
endif()

# Proxmark3 client, built by CI (scripts/build-pm3-client.sh) and unpacked here.
# Installed to /usr/share/cardpmzero/pm3, the first place the app looks.
set(APP_PM3_CLIENT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.cache/pm3-client/pm3" CACHE PATH "Prebuilt Proxmark3 client to bundle")
set(APP_PM3_DEPENDS "")
if(EXISTS "${APP_PM3_CLIENT_DIR}/bin/proxmark3")
    message(STATUS "Bundling Proxmark3 client from ${APP_PM3_CLIENT_DIR}")
    install(PROGRAMS "${APP_PM3_CLIENT_DIR}/bin/proxmark3"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/${APP_NAME}/pm3/bin"
    )
    install(DIRECTORY "${APP_PM3_CLIENT_DIR}/share/"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/${APP_NAME}/pm3/share"
    )
    install(FILES "${APP_PM3_CLIENT_DIR}/LICENSE.txt" "${APP_PM3_CLIENT_DIR}/SOURCE.txt"
        "${CMAKE_CURRENT_SOURCE_DIR}/packaging/proxmark3-CREDITS.txt"
        DESTINATION "${CMAKE_INSTALL_DOCDIR}/proxmark3"
    )
    if(EXISTS "${APP_PM3_CLIENT_DIR}/DEPENDS")
        file(READ "${APP_PM3_CLIENT_DIR}/DEPENDS" APP_PM3_DEPENDS)
        string(STRIP "${APP_PM3_DEPENDS}" APP_PM3_DEPENDS)
    endif()
else()
    message(STATUS "No Proxmark3 client to bundle (expected at ${APP_PM3_CLIENT_DIR})")
endif()

# Proxmark3 firmware OS images from the same commit as the client, built by CI
# (scripts/build-pm3-firmware.sh), for flashing from the app (Settings > Proxmark3 firmware).
# Installed to /usr/share/cardpmzero/pm3/firmware/<PLATFORM>/fullimage.elf.
set(APP_PM3_FIRMWARE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.cache/pm3-firmware/firmware" CACHE PATH "Prebuilt Proxmark3 firmware to bundle")
if(EXISTS "${APP_PM3_FIRMWARE_DIR}/VERSION.txt")
    message(STATUS "Bundling Proxmark3 firmware from ${APP_PM3_FIRMWARE_DIR}")
    install(DIRECTORY "${APP_PM3_FIRMWARE_DIR}/"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/${APP_NAME}/pm3/firmware"
    )
else()
    message(STATUS "No Proxmark3 firmware to bundle (expected at ${APP_PM3_FIRMWARE_DIR})")
endif()

# PM5 over Wi-Fi: the helper that runs the CardputerZero hotspot and tells the PM5 to join it
# (the app runs it from the PM5 presets). Installed to /usr/share/cardpmzero/scripts.
install(PROGRAMS "${CMAKE_CURRENT_SOURCE_DIR}/packaging/pm5-wifi.sh"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/${APP_NAME}/scripts"
)

install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/README.md"
    DESTINATION "${CMAKE_INSTALL_DOCDIR}"
)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/LICENSE.txt"
    DESTINATION "${CMAKE_INSTALL_DOCDIR}"
    RENAME "third-party-assets-license.txt"
)

set(CPACK_GENERATOR "DEB")
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
set(CPACK_OUTPUT_FILE_PREFIX "${CMAKE_CURRENT_SOURCE_DIR}/dist")
set(CPACK_PACKAGE_NAME "${APP_DISPLAY_NAME}")
set(CPACK_PACKAGE_VENDOR "${APP_MAINTAINER}")
set(CPACK_PACKAGE_CONTACT "${APP_MAINTAINER}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${APP_PACKAGE_DESCRIPTION}")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/LICENSE.txt")

# Debian name = the system name (project/binary/data dir), e.g. "cardpmzero";
# the display name ("Card_PM_Zero") has characters Debian does not allow.
string(TOLOWER "${PROJECT_NAME}" APP_DEBIAN_PACKAGE_NAME)
string(REGEX REPLACE "[^a-z0-9+.-]" "" APP_DEBIAN_PACKAGE_NAME "${APP_DEBIAN_PACKAGE_NAME}")
set(CPACK_DEBIAN_PACKAGE_NAME "${APP_DEBIAN_PACKAGE_NAME}")
# Template layout (<name>_<version>_<revision>_<arch>.deb, which the bundled
# validator expects), keyed on the Debian package name so it has no spaces.
set(CPACK_PACKAGE_FILE_NAME "${APP_DEBIAN_PACKAGE_NAME}_${PROJECT_VERSION}_${APP_DEBIAN_REVISION}_${APP_DEBIAN_ARCHITECTURE}")
set(CPACK_DEBIAN_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_DEBIAN_PACKAGE_RELEASE "${APP_DEBIAN_REVISION}")
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "${APP_DEBIAN_ARCHITECTURE}")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "${APP_MAINTAINER}")
set(CPACK_DEBIAN_PACKAGE_SECTION "utils")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
# fonts-dejavu-core: DejaVu Sans Mono for the CLI screen, so output columns line up.
set(APP_DEBIAN_DEPENDS "libc6, libstdc++6, libgcc-s1, libfreetype6, libpng16-16, libjpeg62-turbo, zlib1g, fonts-dejavu-core")
if(FMT_INCLUDE_DIR AND FMT_LIBRARY)
    string(APPEND APP_DEBIAN_DEPENDS ", libfmt10")
endif()
if(APP_PM3_DEPENDS)
    string(APPEND APP_DEBIAN_DEPENDS ", ${APP_PM3_DEPENDS}")
endif()
set(CPACK_DEBIAN_PACKAGE_DEPENDS "${APP_DEBIAN_DEPENDS}")
# bluez: bluetoothctl finds a Proxmark 5 over BLE (the row says BT OFF without it).
# libnfc-bin / libnfc-examples: the nfc-* tools the PN532 screen drives (read/write/copy).
# All optional: the app runs without them and says what to install when a screen needs them.
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "bluez, libnfc-bin, libnfc-examples")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS OFF)
set(CPACK_DEBIAN_PACKAGE_CONTROL_STRICT_PERMISSION TRUE)

configure_file(
    "${CMAKE_CURRENT_LIST_DIR}/templates/conffiles.in"
    "${APP_GENERATED_DIR}/conffiles"
    @ONLY
)
set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA "${APP_GENERATED_DIR}/conffiles")

include(CPack)
