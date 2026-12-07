#
#  Copyright (c) 2020-2021, The OpenThread Authors.
#  All rights reserved.
#
#  Redistribution and use in source and binary forms, with or without
#  modification, are permitted provided that the following conditions are met:
#  1. Redistributions of source code must retain the above copyright
#     notice, this list of conditions and the following disclaimer.
#  2. Redistributions in binary form must reproduce the above copyright
#     notice, this list of conditions and the following disclaimer in the
#     documentation and/or other materials provided with the distribution.
#  3. Neither the name of the copyright holder nor the
#     names of its contributors may be used to endorse or promote products
#     derived from this software without specific prior written permission.
#
#  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
#  AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
#  IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
#  ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
#  LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
#  CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
#  SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
#  INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
#  CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
#  ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
#  POSSIBILITY OF SUCH DAMAGE.
#

add_executable(otbr-agent
    application.cpp
    main.cpp
    realmain.cpp
    uris.hpp
    vendor.hpp
)

target_link_libraries(otbr-agent PRIVATE
    $<$<BOOL:${OTBR_BORDER_AGENT}>:otbr-border-agent>
    $<$<BOOL:${OTBR_BACKBONE_ROUTER}>:otbr-backbone-router>
    $<$<OR:$<BOOL:${OTBR_NFTABLES}>,$<BOOL:${OTBR_PF}>>:otbr-firewall>
    $<$<BOOL:${OTBR_DBUS}>:otbr-dbus-server>
    $<$<BOOL:${OTBR_MDNS}>:otbr-mdns>
    $<$<BOOL:${OTBR_OPENWRT}>:otbr-ubus>
    $<$<BOOL:${OTBR_REST}>:otbr-rest>
    $<$<BOOL:${OTBR_TREL_DNSSD}>:otbr-trel-dnssd>
    $<$<AND:$<BOOL:${OTBR_MDNS}>,$<NOT:$<STREQUAL:${OTBR_MDNS},openthread>>>:otbr-sdp-proxy>
    otbr-host
    otbr-common
    otbr-utils
    openthread-ftd
    openthread-spinel-rcp
    openthread-radio-spinel
    openthread-hdlc
    openthread-posix
)

add_dependencies(otbr-agent print-ot-config otbr-utils otbr-host)
if (OTBR_BORDER_AGENT)
    add_dependencies(otbr-agent otbr-border-agent)
endif()
if(OTBR_MDNS AND NOT OTBR_MDNS STREQUAL "openthread")
    add_dependencies(otbr-agent otbr-sdp-proxy)
endif()

install(TARGETS otbr-agent DESTINATION sbin)

# OpenThread builds its ot-ctl only with OT_DAEMON, which is off since otbr-agent serves the CLI itself.
add_executable(ot-ctl
    ${OPENTHREAD_PROJECT_DIRECTORY}/src/posix/client.cpp
)

target_compile_definitions(ot-ctl PRIVATE
    "PACKAGE_VERSION=\"${OTBR_VERSION}\""
    $<$<BOOL:${OTBR_READLINE_NAME}>:HAVE_LIB${OTBR_READLINE_UPPER}=1>
)

target_include_directories(ot-ctl PRIVATE
    ${OPENTHREAD_PROJECT_DIRECTORY}/include
    ${OPENTHREAD_PROJECT_DIRECTORY}/src
    ${OPENTHREAD_PROJECT_DIRECTORY}/src/core
    ${OPENTHREAD_PROJECT_DIRECTORY}/src/posix/platform
    ${OPENTHREAD_PROJECT_DIRECTORY}/src/posix/platform/include
)

target_link_libraries(ot-ctl PRIVATE
    ot-posix-config
    ot-config
    ${OTBR_READLINE_LIBS}
)

install(TARGETS ot-ctl DESTINATION sbin)

set(OTBR_AGENT_USER "root" CACHE STRING "set the username running otbr-agent service")
set(OTBR_AGENT_GROUP "root" CACHE STRING "set the group using otbr-agent client")

if(OTBR_MDNS AND NOT OTBR_MDNS STREQUAL "openthread")
    if(OTBR_MDNS STREQUAL "mDNSResponder")
        set(EXEC_START_PRE "ExecStartPre=/usr/sbin/service mdns start\n")
    else()
        message(WARNING "OTBR_MDNS=\"${OTBR_MDNS}\" is not supported")
    endif()
endif()

configure_file(openthread-otbr-posix-config.h.in openthread-otbr-posix-config.h)

if(OTBR_DBUS)
    configure_file(otbr-agent.conf.in otbr-agent.conf)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/otbr-agent.conf
        DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/dbus-1/system.d)
endif()

if(APPLE)
    if(OTBR_LAUNCHD_PLIST_DIR)
        configure_file(otbr-agent.plist.in otbr-agent.plist @ONLY)
        install(FILES ${CMAKE_CURRENT_BINARY_DIR}/otbr-agent.plist
            DESTINATION ${OTBR_LAUNCHD_PLIST_DIR}
            RENAME ${OTBR_LAUNCHD_LABEL}.plist
        )
    endif()
elseif(OTBR_SYSTEMD_UNIT_DIR)
    configure_file(otbr-agent.service.in otbr-agent.service)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/otbr-agent.service
        DESTINATION ${OTBR_SYSTEMD_UNIT_DIR}
    )
elseif(NOT OTBR_OPENWRT)
    configure_file(otbr-agent.init.in otbr-agent.init)
    install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/otbr-agent.init
        DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/init.d
        RENAME otbr-agent)
endif()

set(OTBR_NO_AUTO_ATTACH "0" CACHE STRING "Set to 1 to disable auto Thread attach")

configure_file(otbr-agent.default.in otbr-agent.default)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/otbr-agent.default
    DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/default
    RENAME otbr-agent
)

# Record what the build decided about the firewall backend where the legacy
# firewall scripts can see it, so they need not be told separately. The value
# is written and installed in both cases: installing does not uninstall first,
# so a marker that could only say "on" would outlive a rebuild with the option
# turned back off, leaving the scripts skipping a filter the agent no longer
# installs either. The path pairs with the /usr prefix both install paths pin;
# under another prefix the scripts do not find it and take the legacy path,
# which over-filters rather than leaving the router unfiltered.
if(OTBR_NFTABLES)
    set(OTBR_NFTABLES_MARKER_VALUE 1)
else()
    set(OTBR_NFTABLES_MARKER_VALUE 0)
endif()
configure_file(nftables-backend.in nftables-backend @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/nftables-backend
    DESTINATION ${CMAKE_INSTALL_FULL_DATADIR}/otbr
)


pkg_check_modules(LIBSYSTEMD libsystemd)
if(LIBSYSTEMD_FOUND)
    target_compile_definitions(otbr-config INTERFACE "HAVE_LIBSYSTEMD=1")
    target_link_libraries(otbr-agent PUBLIC ${LIBSYSTEMD_LIBRARIES})
endif()
