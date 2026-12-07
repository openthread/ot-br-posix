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

cmake_minimum_required(VERSION 3.14)
project(openthread-br-gtest)

find_package(GTest CONFIG REQUIRED COMPONENTS GTest GMock Main)

# GoogleTest requires at least C++14
set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(GoogleTest)

add_executable(otbr-gtest-unit
    test_async_task.cpp
    test_common_types.cpp
    test_dns_utils.cpp
    test_hex.cpp
    test_logging.cpp
    test_once_callback.cpp
    test_pskc.cpp
    test_socket_utils.cpp
    test_task_runner.cpp
)
target_link_libraries(otbr-gtest-unit
    mbedtls
    otbr-common
    otbr-host
    otbr-utils
    GTest::gmock_main
)
gtest_discover_tests(otbr-gtest-unit)

if(OTBR_WEB)
    pkg_check_modules(JSONCPP_GTEST jsoncpp REQUIRED)

    add_executable(otbr-gtest-web
        ${OTBR_PROJECT_DIRECTORY}/src/web/web-service/ot_client.cpp
        ${OTBR_PROJECT_DIRECTORY}/src/web/web-service/wpan_service.cpp
        test_web.cpp
    )
    target_include_directories(otbr-gtest-web
        PRIVATE
            ${JSONCPP_GTEST_INCLUDE_DIRS}
    )
    target_link_libraries(otbr-gtest-web
        $<$<BOOL:${JSONCPP_GTEST_LIBRARY_DIRS}>:-L$<JOIN:${JSONCPP_GTEST_LIBRARY_DIRS}," -L">>
        ${JSONCPP_GTEST_LIBRARIES}
        otbr-common
        otbr-utils
        openthread-ftd
        openthread-posix
        mbedtls
        pthread
        GTest::gmock_main
    )
    gtest_discover_tests(otbr-gtest-web)
endif()
add_executable(otbr-gtest-firewall
    test_firewall_manager.cpp
)
target_link_libraries(otbr-gtest-firewall
    otbr-config
    otbr-firewall
    otbr-common
    GTest::gmock_main
)

if(OTBR_NFTABLES)
    target_sources(otbr-gtest-firewall PRIVATE
        test_nftables_monitor.cpp
    )
    target_include_directories(otbr-gtest-firewall PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )

    # The fake socket parses replies with mnl_cb_run(), and otbr-firewall links
    # libmnl PRIVATE, so the test binary needs its own link to it.
    target_link_libraries(otbr-gtest-firewall
        PkgConfig::LIBNFTNL
        PkgConfig::LIBMNL
    )
endif()
if(OTBR_PF)
    target_sources(otbr-gtest-firewall PRIVATE
        test_pf_firewall.cpp
    )
endif()
gtest_discover_tests(otbr-gtest-firewall)

add_executable(otbr-gtest-unit-dnssd
    ${OTBR_PROJECT_DIRECTORY}/src/common/types.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/common/logging.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/common/mainloop.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/common/mainloop_manager.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/common/task_runner.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/host/posix/dnssd.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/mdns/mdns.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/utils/dns_utils.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/utils/string_utils.cpp
    test_dnssd.cpp
)
target_compile_options(otbr-gtest-unit-dnssd
    PRIVATE
        -DOTBR_ENABLE_DNSSD_PLAT=1
        -DOTBR_ENABLE_MDNS=1
)
target_include_directories(otbr-gtest-unit-dnssd
    PRIVATE
        ${OTBR_PROJECT_DIRECTORY}/include
        ${OTBR_PROJECT_DIRECTORY}/src
        ${OPENTHREAD_PROJECT_DIRECTORY}/include
        ${OPENTHREAD_PROJECT_DIRECTORY}/src
        ${OPENTHREAD_PROJECT_DIRECTORY}/src/posix/platform/include
)
target_link_libraries(otbr-gtest-unit-dnssd
    GTest::gmock_main
)
gtest_discover_tests(otbr-gtest-unit-dnssd)

add_executable(otbr-gtest-advertising-proxy
    ${OTBR_PROJECT_DIRECTORY}/src/common/logging.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/common/mainloop.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/common/mainloop_manager.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/common/task_runner.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/common/types.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/host/posix/cli_daemon.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/mdns/mdns.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/sdp_proxy/advertising_proxy.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/utils/dns_utils.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/utils/socket_utils.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/utils/string_utils.cpp
    test_advertising_proxy.cpp
)
target_compile_options(otbr-gtest-advertising-proxy
    PRIVATE
        -DOTBR_ENABLE_SRP_ADVERTISING_PROXY=1
        -DOTBR_ENABLE_MDNS_MDNSSD=1
)
target_include_directories(otbr-gtest-advertising-proxy
    PRIVATE
        ${OTBR_PROJECT_DIRECTORY}/include
        ${OTBR_PROJECT_DIRECTORY}/src
        ${OPENTHREAD_PROJECT_DIRECTORY}/include
        ${OPENTHREAD_PROJECT_DIRECTORY}/src
        ${OPENTHREAD_PROJECT_DIRECTORY}/src/posix/platform/include
)
target_link_libraries(otbr-gtest-advertising-proxy
    GTest::gmock_main
)
if(OTBR_COVERAGE AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(otbr-gtest-advertising-proxy PRIVATE -g -O0 --coverage)
    target_link_libraries(otbr-gtest-advertising-proxy --coverage)
endif()
gtest_discover_tests(otbr-gtest-advertising-proxy)

if(OTBR_MDNS AND NOT OTBR_MDNS STREQUAL "openthread")
    add_executable(otbr-gtest-mdns-subscribe
        test_mdns_subscribe.cpp
    )
    target_link_libraries(otbr-gtest-mdns-subscribe
        otbr-common
        otbr-mdns
        otbr-posix
        GTest::gmock_main
    )
    gtest_discover_tests(otbr-gtest-mdns-subscribe)
endif()

add_executable(otbr-posix-gtest-unit
    ${OPENTHREAD_PROJECT_DIRECTORY}/tests/gtest/fake_platform.cpp
    fake_posix_platform.cpp
    test_backbone_multicast_routing.cpp
    test_cli_daemon.cpp
    test_infra_if.cpp
    test_infra_link_selector.cpp
    test_netif.cpp
    test_udp_proxy.cpp
)
target_include_directories(otbr-posix-gtest-unit
    PRIVATE
        ${OTBR_PROJECT_DIRECTORY}/src
        ${OPENTHREAD_PROJECT_DIRECTORY}/src/core
        ${OPENTHREAD_PROJECT_DIRECTORY}/tests/gtest
)
target_link_libraries(otbr-posix-gtest-unit
    otbr-posix
    openthread-ftd
    otbr-common
    GTest::gmock_main
)
gtest_discover_tests(otbr-posix-gtest-unit PROPERTIES LABELS "sudo")

add_executable(otbr-gtest-host-api
    ${OTBR_PROJECT_DIRECTORY}/src/host/rcp_host.cpp
    ${OPENTHREAD_PROJECT_DIRECTORY}/tests/gtest/fake_platform.cpp
    fake_posix_platform.cpp
    test_rcp_host_api.cpp
)
target_include_directories(otbr-gtest-host-api
    PRIVATE
        ${OTBR_PROJECT_DIRECTORY}/src
        ${OPENTHREAD_PROJECT_DIRECTORY}/src/core
        ${OPENTHREAD_PROJECT_DIRECTORY}/tests/gtest
)
target_link_libraries(otbr-gtest-host-api
    mbedtls
    otbr-common
    otbr-utils
    otbr-posix
    otbr-host
    GTest::gmock_main
)
gtest_discover_tests(otbr-gtest-host-api)

add_executable(otbr-gtest-ncp-host-api
    test_ncp_host_api.cpp
)
target_include_directories(otbr-gtest-ncp-host-api
    PRIVATE
        ${OTBR_PROJECT_DIRECTORY}/src
        ${OPENTHREAD_PROJECT_DIRECTORY}/src/core
)
target_link_libraries(otbr-gtest-ncp-host-api
    mbedtls
    otbr-common
    otbr-utils
    otbr-host
    otbr-posix
    $<$<BOOL:${OTBR_MDNS}>:otbr-mdns>
    openthread-ftd
    openthread-posix
    GTest::gmock_main
)
gtest_discover_tests(otbr-gtest-ncp-host-api)

add_executable(otbr-gtest-border-agent
    ${OTBR_PROJECT_DIRECTORY}/src/border_agent/border_agent.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/common/logging.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/common/mainloop.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/common/mainloop_manager.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/common/task_runner.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/common/types.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/host/posix/entropy.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/mdns/mdns.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/utils/csprng.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/utils/dns_utils.cpp
    ${OTBR_PROJECT_DIRECTORY}/src/utils/string_utils.cpp
    test_border_agent.cpp
)
target_compile_options(otbr-gtest-border-agent
    PRIVATE
        -DOTBR_ENABLE_BORDER_AGENT=1
        -DOTBR_ENABLE_BORDER_AGENT_MESHCOP_SERVICE=1
        -DOTBR_ENABLE_MDNS_MDNSSD=1
)
target_include_directories(otbr-gtest-border-agent
    PRIVATE
        ${OTBR_PROJECT_DIRECTORY}/include
        ${OTBR_PROJECT_DIRECTORY}/src
        ${OPENTHREAD_PROJECT_DIRECTORY}/include
        ${OPENTHREAD_PROJECT_DIRECTORY}/src
        ${OPENTHREAD_PROJECT_DIRECTORY}/src/posix/platform/include
        ${OPENTHREAD_PROJECT_DIRECTORY}/third_party/mbedtls/repo/include
)
target_link_libraries(otbr-gtest-border-agent
    mbedtls
    openthread-ftd
    GTest::gmock_main
)
if(OTBR_COVERAGE AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(otbr-gtest-border-agent PRIVATE -g -O0 --coverage)
    target_link_libraries(otbr-gtest-border-agent --coverage)
endif()
gtest_discover_tests(otbr-gtest-border-agent)

if(OTBR_TREL_DNSSD)
    add_executable(otbr-gtest-trel-dnssd
        ${OPENTHREAD_PROJECT_DIRECTORY}/tests/gtest/fake_platform.cpp
        fake_posix_platform.cpp
        test_trel_dnssd.cpp
    )
    target_include_directories(otbr-gtest-trel-dnssd
        PRIVATE
            ${OTBR_PROJECT_DIRECTORY}/src
            ${OPENTHREAD_PROJECT_DIRECTORY}/src/core
            ${OPENTHREAD_PROJECT_DIRECTORY}/tests/gtest
    )
    target_link_libraries(otbr-gtest-trel-dnssd
        mbedtls
        otbr-common
        otbr-utils
        otbr-posix
        otbr-host
        otbr-mdns
        otbr-trel-dnssd
        GTest::gmock_main
    )
    gtest_discover_tests(otbr-gtest-trel-dnssd)
endif()

if(OTBR_TELEMETRY_DATA_API)
    add_executable(otbr-gtest-telemetry
        ${OTBR_PROJECT_DIRECTORY}/src/host/telemetry/telemetry_retriever_border_agent.cpp
        test_telemetry.cpp
    )
    target_compile_options(otbr-gtest-telemetry
    PRIVATE
        -DOTBR_ENABLE_TELEMETRY_DATA_API=1
        -DOTBR_ENABLE_BORDER_AGENT=1
    )
    target_include_directories(otbr-gtest-telemetry
        PRIVATE
            ${OTBR_PROJECT_DIRECTORY}/include
            ${OTBR_PROJECT_DIRECTORY}/src
            ${OPENTHREAD_PROJECT_DIRECTORY}/include
            ${OPENTHREAD_PROJECT_DIRECTORY}/tests/gtest
    )
    target_link_libraries(otbr-gtest-telemetry
        otbr-config
        otbr-proto
        GTest::gmock_main
    )
    gtest_discover_tests(otbr-gtest-telemetry)
endif()

if(OTBR_REST)
    if (CJSON_FOUND)
        set(CJSON_LIB_TARGETS ${CJSON_LINK_LIBRARIES})
    else()
        set(CJSON_LIB_TARGETS cjson)
    endif()

    add_executable(otbr-gtest-rest
        ${OPENTHREAD_PROJECT_DIRECTORY}/tests/gtest/fake_platform.cpp
        fake_posix_platform.cpp
        test_rest.cpp
        test_rest_diag.cpp
    )
    target_include_directories(otbr-gtest-rest
        PRIVATE
            ${OTBR_PROJECT_DIRECTORY}/src
            ${OPENTHREAD_PROJECT_DIRECTORY}/src/core
            ${OPENTHREAD_PROJECT_DIRECTORY}/tests/gtest
            ${CJSON_INCLUDE_DIRS}
    )
    target_link_libraries(otbr-gtest-rest
        ${CJSON_LIB_TARGETS}
        mbedtls
        otbr-common
        otbr-utils
        otbr-posix
        otbr-host
        otbr-rest
        openthread-ftd
        openthread-posix
        GTest::gmock_main
    )
    gtest_discover_tests(otbr-gtest-rest)
endif()
