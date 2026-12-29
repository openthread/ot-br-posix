#
#  Copyright (c) 2020, The OpenThread Authors.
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

cmake_minimum_required(VERSION 3.10.2)
project(openthread-br VERSION 0.3.0)

add_compile_options(-Wall -Wextra -Werror -Wfatal-errors -Wuninitialized -Wno-missing-braces)

add_library(otbr-config INTERFACE)

if(OTBR_VENDOR_NAME AND OTBR_PRODUCT_NAME)
    set(OTBR_NAME "${OTBR_VENDOR_NAME}_${OTBR_PRODUCT_NAME}" CACHE STRING "The package name")
else()
    set(OTBR_NAME "OpenThread_BorderRouter" CACHE STRING "The package name")
endif()

# On macOS the first interface is en0 and the Thread interface is a utun; utun100 is the
# one the service asks for.
if(APPLE)
    set(OTBR_INFRA_IF_NAME_DEFAULT "en0")
    set(OTBR_THREAD_IF_NAME_DEFAULT "utun100")
else()
    set(OTBR_INFRA_IF_NAME_DEFAULT "wlan0")
    set(OTBR_THREAD_IF_NAME_DEFAULT "wpan0")
endif()
set(OTBR_INFRA_IF_NAME "${OTBR_INFRA_IF_NAME_DEFAULT}" CACHE STRING "The infrastructure interface name")
set(OTBR_THREAD_IF_NAME "${OTBR_THREAD_IF_NAME_DEFAULT}" CACHE STRING "The Thread interface name the service starts the agent with")
set(OTBR_MDNS "openthread" CACHE STRING "mDNS publisher provider")
set(OTBR_SYSLOG_FACILITY_ID LOG_USER CACHE STRING "Syslog logging facility")
set(OTBR_RADIO_URL "spinel+hdlc+uart:///dev/ttyACM0" CACHE STRING "The radio URL")

set_property(CACHE OTBR_MDNS PROPERTY STRINGS "mDNSResponder" "openthread")

include("${PROJECT_SOURCE_DIR}/etc/cmake/options.cmake")

# The TREL radio URL the installed service starts with, with the space that separates it from the
# radio URL, so that the defaults file has no trailing space when there is none. Not cached, so that
# it follows OTBR_TREL and OTBR_INFRA_IF_NAME on every configure.
if(OTBR_TREL)
    set(OTBR_SERVICE_TREL_URL " trel://${OTBR_INFRA_IF_NAME}")
else()
    set(OTBR_SERVICE_TREL_URL "")
endif()

if(NOT CMAKE_C_STANDARD)
    set(CMAKE_C_STANDARD 99)
    set(CMAKE_C_STANDARD_REQUIRED ON)
endif()

if(NOT CMAKE_CXX_STANDARD OR "${CMAKE_CXX_STANDARD}" MATCHES "^(98|11|14)$")
    set(CMAKE_CXX_STANDARD 17)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Toolchains setting CMAKE_CXX_COMPILER_FORCED skip compiler feature detection.
function(otbr_require_cxx17 target scope)
    if(CMAKE_CXX_COMPILE_FEATURES)
        target_compile_features(${target} ${scope} cxx_std_17)
    elseif(CMAKE_CXX17_STANDARD_COMPILE_OPTION)
        string(CONCAT cxx_std_needs_17
            "$<OR:"
            "$<NOT:$<BOOL:$<TARGET_PROPERTY:CXX_STANDARD>>>,"
            "$<STREQUAL:$<TARGET_PROPERTY:CXX_STANDARD>,98>,"
            "$<STREQUAL:$<TARGET_PROPERTY:CXX_STANDARD>,11>,"
            "$<STREQUAL:$<TARGET_PROPERTY:CXX_STANDARD>,14>"
            ">"
        )
        if(CMAKE_CXX17_EXTENSION_COMPILE_OPTION
           AND NOT "${CMAKE_CXX17_EXTENSION_COMPILE_OPTION}" STREQUAL "${CMAKE_CXX17_STANDARD_COMPILE_OPTION}")
            set(cxx_ext_on
                "$<OR:$<STREQUAL:$<TARGET_PROPERTY:CXX_EXTENSIONS>,>,$<BOOL:$<TARGET_PROPERTY:CXX_EXTENSIONS>>>"
            )
            set(cxx17_option
                "$<IF:${cxx_ext_on},${CMAKE_CXX17_EXTENSION_COMPILE_OPTION},${CMAKE_CXX17_STANDARD_COMPILE_OPTION}>"
            )
        else()
            set(cxx17_option "${CMAKE_CXX17_STANDARD_COMPILE_OPTION}")
        endif()
        target_compile_options(${target} ${scope}
            "$<$<AND:$<COMPILE_LANGUAGE:CXX>,${cxx_std_needs_17}>:${cxx17_option}>"
        )
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC)
        target_compile_options(${target} ${scope} $<$<COMPILE_LANGUAGE:CXX>:-std=c++17>)
    endif()
endfunction()

otbr_require_cxx17(otbr-config INTERFACE)

set(CMAKE_EXE_LINKER_FLAGS "-rdynamic ${CMAKE_EXE_LINKER_FLAGS}")

if (OTBR_COVERAGE AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    message(STATUS "Coverage: ON")
    target_compile_options(otbr-config INTERFACE -g -O0 --coverage)
    target_link_libraries(otbr-config INTERFACE --coverage)
endif()

message(STATUS "OTBR package name: ${OTBR_NAME}")

if(NOT OTBR_VERSION)
    execute_process(
        COMMAND git describe --dirty --always
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        OUTPUT_VARIABLE OTBR_GIT_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE
    )

    if(OTBR_GIT_VERSION)
        set(OTBR_VERSION "${PROJECT_VERSION}-${OTBR_GIT_VERSION}")
    else()
        set(OTBR_VERSION "${PROJECT_VERSION}")
    endif()
endif()

message(STATUS "Version: ${OTBR_VERSION}")

target_include_directories(otbr-config INTERFACE
    ${PROJECT_SOURCE_DIR}/include
    ${PROJECT_SOURCE_DIR}/src
)
target_compile_definitions(otbr-config INTERFACE
    "OTBR_PACKAGE_NAME=\"${OTBR_NAME}\""
    "OTBR_PACKAGE_VERSION=\"${OTBR_VERSION}\""
    "OTBR_SYSLOG_FACILITY_ID=${OTBR_SYSLOG_FACILITY_ID}"
)

if(OTBR_VENDOR_NAME)
    target_compile_definitions(otbr-config INTERFACE "OTBR_VENDOR_NAME=\"${OTBR_VENDOR_NAME}\"")
endif()
if(OTBR_PRODUCT_NAME)
    target_compile_definitions(otbr-config INTERFACE "OTBR_PRODUCT_NAME=\"${OTBR_PRODUCT_NAME}\"")
endif()
if(OTBR_MESHCOP_SERVICE_INSTANCE_NAME)
    target_compile_definitions(otbr-config INTERFACE "OTBR_MESHCOP_SERVICE_INSTANCE_NAME=\"${OTBR_MESHCOP_SERVICE_INSTANCE_NAME}\"")
endif()

if(BUILD_SHARED_LIBS)
    target_link_libraries(otbr-config INTERFACE -Wl,--unresolved-symbols=ignore-in-shared-libs)
endif()

include(GNUInstallDirs)

pkg_check_modules(SYSTEMD systemd)

if(SYSTEMD_FOUND AND (NOT DEFINED INSTALL_SYSTEMD_UNIT OR INSTALL_SYSTEMD_UNIT))
    pkg_get_variable(OTBR_SYSTEMD_UNIT_DIR systemd systemdsystemunitdir)
endif()

if(APPLE)
    set(OTBR_LAUNCHD_PLIST_DIR "/Library/LaunchDaemons" CACHE PATH "Where the launchd jobs of otbr-agent and otbr-web are installed; empty for none")
    set(OTBR_LAUNCHD_LABEL "io.openthread.otbr-agent" CACHE STRING "The label of the launchd job of otbr-agent")
    set(OTBR_LAUNCHD_WEB_LABEL "io.openthread.otbr-web" CACHE STRING "The label of the launchd job of otbr-web")
endif()

set(OPENTHREAD_PROJECT_DIRECTORY ${PROJECT_SOURCE_DIR}/third_party/openthread/repo)
set(OTBR_PROJECT_DIRECTORY ${PROJECT_SOURCE_DIR})

add_subdirectory(third_party EXCLUDE_FROM_ALL)
add_subdirectory(src)
add_subdirectory(tools)


if(CMAKE_PROJECT_NAME STREQUAL PROJECT_NAME)
    include(CTest)

    if(BUILD_TESTING)
        add_subdirectory(tests)
    endif()

    set(CPACK_GENERATOR "DEB")
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "OpenThread Authors (https://github.com/openthread/openthread)")
    set(CPACK_PACKAGE_CONTACT "OpenThread Authors (https://github.com/openthread/openthread)")
    include(CPack)
endif()

if (OTBR_DOC)
    add_subdirectory(doc)
endif()
