#!/usr/bin/env python3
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

import urllib.request
import urllib.error
import ipaddress
import json
import os
import re
import time
import uuid
from threading import Thread

rest_api_addr = "http://127.0.0.1:8081"


def assert_is_ipv6_address(string):
    assert (type(ipaddress.ip_address(string)) is ipaddress.IPv6Address)

def get_data_from_url(url, result, index):
    response = urllib.request.urlopen(urllib.request.Request(url, headers={'Accept': 'application/json'}))
    body = response.read()
    data = json.loads(body)
    result[index] = data


def expect_http_error(code, action):
    try:
        action()
        raise AssertionError("expected HTTP {}".format(code))
    except urllib.error.HTTPError as err:
        assert err.code == code, f"expected HTTP {code}, got {err.code}"


def get_error_from_url(url, result, index):
    try:
        urllib.request.urlopen(urllib.request.Request(url))
        assert False

    except urllib.error.HTTPError as e:
        result[index] = e


def create_multi_thread(func, url, thread_num, response_data):
    threads = [None] * thread_num

    for i in range(thread_num):
        threads[i] = Thread(target=func, args=(url, response_data, i))

    for thread in threads:
        thread.start()

    for thread in threads:
        thread.join()


def error404_check(data):
    assert data is not None

    assert (data.code == 404)

    return True


def diagnostics_check(data):
    assert data is not None

    if len(data) == 0:
        return 1
    for diag in data:
        expected_keys = [
            "extAddress", "rloc16", "mode", "connectivity", "route",
            "leaderData", "networkData", "ip6AddressList", "macCounters",
            "childTable", "channelPages", "maxChildTimeout", "threadVersion",
            "vendorName", "vendorModel", "vendorSwVersion", "threadStackVersion"
        ]
        expected_value_type = [
            str, str, dict, dict, dict, dict, str, list, dict, list,
            str, int, int, str, str, str, str
        ]
        expected_check_dict = dict(zip(expected_keys, expected_value_type))

        for key, value in expected_check_dict.items():
            assert (key in diag)
            assert (type(diag[key]) == value)

        assert (re.match(r'^[a-f0-9]{16}$', diag["extAddress"]) is not None)

        mode = diag["mode"]
        mode_expected_keys = [
            "rxOnWhenIdle", "fullThreadDevice", "fullNetworkData"
        ]
        for key in mode_expected_keys:
            assert (key in mode)
            assert (type(mode[key]) == bool)

        connectivity = diag["connectivity"]
        connectivity_expected_keys = [
            "parentPriority", "linkQuality3", "linkQuality2", "linkQuality1",
            "leaderCost", "idSequence", "activeRouters", "sedBufferSize",
            "sedDatagramCount"
        ]
        for key in connectivity_expected_keys:
            assert (key in connectivity)
            assert (type(connectivity[key]) == int)

        route = diag["route"]
        assert ("idSequence" in route)
        assert (type(route["idSequence"]) == int)

        assert ("routeData" in route)
        route_routedata = route["routeData"]
        assert (type(route["routeData"]) == list)

        routedata_expected_keys = [
            "routeId", "linkQualityOut", "linkQualityIn", "routeCost"
        ]

        for item in route_routedata:
            for key in routedata_expected_keys:
                assert (key in item)
                assert (type(item[key]) == int)

        leaderdata = diag["leaderData"]
        leaderdata_expected_keys = [
            "partitionId", "weighting", "dataVersion", "stableDataVersion",
            "leaderRouterId"
        ]

        for key in leaderdata_expected_keys:
            assert (key in leaderdata)
            assert (type(leaderdata[key]) == int)

        assert (re.match(r'^[a-f0-9]{44}$', diag["networkData"]) is not None)

        ip6_address_list = diag["ip6AddressList"]
        assert (type(ip6_address_list) == list)

        for ip6_address in ip6_address_list:
            assert (type(ip6_address) == str)
            assert_is_ipv6_address(ip6_address)

        mac_counters = diag["macCounters"]
        assert (type(mac_counters) == dict)
        mac_counters_expected_keys = [
            "ifInUnknownProtos", "ifInErrors", "ifOutErrors", "ifInUcastPkts",
            "ifInBroadcastPkts", "ifInDiscards", "ifOutUcastPkts",
            "ifOutBroadcastPkts", "ifOutDiscards"
        ]
        for key in mac_counters_expected_keys:
            assert (key in mac_counters)
            assert (type(mac_counters[key]) == int)

        child_table = diag["childTable"]
        assert (type(child_table) == list)

        for child in child_table:
            assert ("childId" in child)
            assert (type(child["childId"]) == int)
            assert ("timeout" in child)
            assert (type(child["timeout"]) == int)
            assert ("mode" in child)
            mode = child["mode"]
            assert (type(mode) == dict)
            for key in mode_expected_keys:
                assert (key in mode)
                assert (type(mode[key]) == int)

        assert (type(diag["channelPages"]) == str)
        assert (re.match(r'^[a-f0-9]{2}$', diag["channelPages"]) is not None)

    return 2


def node_check(data):
    assert data is not None

    expected_keys = [
        "state", "routerCount", "rlocAddress", "networkName", "extAddress",
        "rloc16", "leaderData", "extPanId"
    ]
    expected_value_type = [
        str, int, str, str, str, str, dict, str
    ]
    expected_check_dict = dict(zip(expected_keys, expected_value_type))

    for key, value in expected_check_dict.items():
        assert (key in data)
        assert (type(data[key]) == value)

    assert_is_ipv6_address(data["rlocAddress"])

    assert (re.match(r'^[a-f0-9]{16}$', data["extAddress"]) is not None)
    assert (re.match(r'[a-f0-9]{16}', data["extPanId"]) is not None)

    leaderdata = data["leaderData"]
    leaderdata_expected_keys = [
        "partitionId", "weighting", "dataVersion", "stableDataVersion",
        "leaderRouterId"
    ]

    for key in leaderdata_expected_keys:
        assert (key in leaderdata)
        assert (type(leaderdata[key]) == int)

    return True


def node_rloc_check(data):
    assert data is not None

    assert (type(data) == str)

    assert_is_ipv6_address(data)

    return True


def node_rloc16_check(data):
    assert data is not None

    assert (type(data) == int)

    return True


def node_ext_address_check(data):
    assert data is not None

    assert (type(data) == str)
    assert (re.match(r'^[a-f0-9]{16}$', data) is not None)

    return True


def node_state_check(data):
    assert data is not None

    assert (type(data) == str)

    return True

def node_state_check_attached(data):
    node_state_check(data)
        
    if (data != "detached") and (data != "disabled"):
        return True
    else:
        return False


def node_network_name_check(data):
    assert data is not None

    assert (type(data) == str)

    return True


def node_leader_data_check(data):
    assert data is not None

    assert (type(data) == dict)

    leaderdata_expected_keys = [
        "partitionId", "weighting", "dataVersion", "stableDataVersion",
        "leaderRouterId"
    ]

    for key in leaderdata_expected_keys:
        assert (key in data)
        assert (type(data[key]) == int)

    return True


def node_num_of_router_check(data):
    assert data is not None

    assert (type(data) == int)

    return True


def node_ext_panid_check(data):
    assert data is not None

    assert (type(data) == str)

    return True


def node_coprocessor_version_check(data):
    assert data is not None

    assert (type(data) == str)

    return True


def node_test(thread_num):
    url = rest_api_addr + "/node"

    response_data = [None] * thread_num

    create_multi_thread(get_data_from_url, url, thread_num, response_data)

    valid = [node_check(data) for data in response_data].count(True)

    print(" /node : all {}, valid {} ".format(thread_num, valid))


def node_rloc_test(thread_num):
    url = rest_api_addr + "/node/rloc"

    response_data = [None] * thread_num

    create_multi_thread(get_data_from_url, url, thread_num, response_data)

    valid = [node_rloc_check(data) for data in response_data].count(True)

    print(" /node/rloc : all {}, valid {} ".format(thread_num, valid))


def node_rloc16_test(thread_num):
    url = rest_api_addr + "/node/rloc16"

    response_data = [None] * thread_num

    create_multi_thread(get_data_from_url, url, thread_num, response_data)

    valid = [node_rloc16_check(data) for data in response_data].count(True)

    print(" /node/rloc16 : all {}, valid {} ".format(thread_num, valid))


def node_ext_address_test(thread_num):
    url = rest_api_addr + "/node/ext-address"

    response_data = [None] * thread_num

    create_multi_thread(get_data_from_url, url, thread_num, response_data)

    valid = [node_ext_address_check(data) for data in response_data].count(True)

    print(" /node/ext-address : all {}, valid {} ".format(thread_num, valid))


def node_state_test(thread_num):
    url = rest_api_addr + "/node/state"

    response_data = [None] * thread_num

    create_multi_thread(get_data_from_url, url, thread_num, response_data)

    valid = [node_state_check(data) for data in response_data].count(True)

    print(" /node/state : all {}, valid {} ".format(thread_num, valid))


def node_state_test_attached():
    url = rest_api_addr + "/node/state"

    response_data = [None]
    is_attached = False
    now = time.time()

    while not is_attached and time.time() - now < 130:
        get_data_from_url(url, response_data, 0)
        is_attached = node_state_check_attached(response_data[0])
        print(" /node/state : attached {} ".format(is_attached))
        if not is_attached:
            time.sleep(1)


def node_state_put_invalid_body_test():
    """Regression test for https://github.com/openthread/ot-br-posix/issues/3522

    A PUT request that fails to process (e.g. an invalid body) must return
    its real error status (400 Bad Request here) instead of being masked as
    405 Method Not Allowed by RoutingErrorHandler.
    """
    url = rest_api_addr + "/node/state"

    # Not valid JSON (missing quotes around the string value), so the
    # handler rejects it with 400 before touching any device state.
    request = urllib.request.Request(url, data=b'enable', method='PUT')

    try:
        urllib.request.urlopen(request)
        assert False
    except urllib.error.HTTPError as e:
        assert (e.code == 400)

    print(" PUT /node/state (invalid body) : status {}, expected 400".format(400))


def node_state_put_unsupported_method_test():
    """A method that genuinely isn't supported (e.g. PATCH) on a PUT-capable
    endpoint must still return 405.
    """
    url = rest_api_addr + "/node/state"

    request = urllib.request.Request(url, method='PATCH')

    try:
        urllib.request.urlopen(request)
        assert False
    except urllib.error.HTTPError as e:
        assert (e.code == 405)

    print(" PATCH /node/state : status {}, expected 405".format(405))


def node_ext_address_put_method_not_allowed_test():
    """A PUT to an endpoint that never registers a PUT handler (e.g.
    /node/ext-address, GET-only) is a genuinely unsupported method on a
    route that does exist, so RouteRegistry must report it as 405 with an
    Allow header listing the methods that are actually registered - not a
    plain 404. Regression test for
    https://github.com/openthread/ot-br-posix/issues/3529.
    """
    url = rest_api_addr + "/node/ext-address"

    request = urllib.request.Request(url, data=b'"0000000000000000"', method='PUT')

    try:
        urllib.request.urlopen(request)
        assert False
    except urllib.error.HTTPError as e:
        assert (e.code == 405)
        assert (e.headers.get("Allow") == "GET, OPTIONS")
        assert e.headers.get("Content-Type") == "application/json"
        body = json.loads(e.read().decode('utf-8'))
        assert body["status"] == 405
        assert body["title"] == "Method Not Allowed"
        assert body.get("detail") == "method not supported"

    print(" PUT /node/ext-address (registered route, wrong method) : status {}, expected 405".format(405))


def node_state_delete_method_not_allowed_test():
    """DELETE on /node/state (which only registers GET and PUT) must be
    rejected with 405, and the Allow header must list every method actually
    registered on that route, not just the one that was tried.
    """
    request = urllib.request.Request(rest_api_addr + "/node/state", method='DELETE')

    try:
        urllib.request.urlopen(request)
        assert False
    except urllib.error.HTTPError as e:
        assert (e.code == 405)
        assert (e.headers.get("Allow") == "GET, PUT, OPTIONS")
        assert e.headers.get("Content-Type") == "application/json"
        body = json.loads(e.read().decode('utf-8'))
        assert body["status"] == 405
        assert body["title"] == "Method Not Allowed"
        assert body.get("detail") == "method not supported"

    print(" DELETE /node/state : status {}, expected 405, Allow 'GET, PUT, OPTIONS'".format(405))


def node_state_options_test():
    """OPTIONS on a route with more than one registered method must report
    all of them via the Allow header (in GET/POST/PUT/DELETE order), plus
    OPTIONS itself.
    """
    req = urllib.request.Request(rest_api_addr + "/node/state", method='OPTIONS')
    with urllib.request.urlopen(req) as response:
        assert response.status == 204
        assert response.headers.get("Allow") == "GET, PUT, OPTIONS"

    print(" OPTIONS /node/state : status 204, Allow 'GET, PUT, OPTIONS'")


def node_ext_address_options_test():
    """OPTIONS on a GET-only route must report only GET plus OPTIONS."""
    req = urllib.request.Request(rest_api_addr + "/node/ext-address", method='OPTIONS')
    with urllib.request.urlopen(req) as response:
        assert response.status == 204
        assert response.headers.get("Allow") == "GET, OPTIONS"

    print(" OPTIONS /node/ext-address : status 204, Allow 'GET, OPTIONS'")


def node_options_test():
    """OPTIONS on /node (GET+DELETE) exercises the DELETE branch of
    RouteRegistry::BuildMethodsString directly, so coverage of that branch
    doesn't depend on some other, unrelated test suite (e.g. schemathesis
    against /api/*) happening to touch a DELETE-bearing route.
    """
    req = urllib.request.Request(rest_api_addr + "/node", method='OPTIONS')
    with urllib.request.urlopen(req) as response:
        assert response.status == 204
        assert response.headers.get("Allow") == "GET, DELETE, OPTIONS"

    print(" OPTIONS /node : status 204, Allow 'GET, DELETE, OPTIONS'")


def api_actions_item_not_found_test():
    """GET /api/actions/unknown UUID: the route AND the method
    match a registered handler (ApiActionsItemGetHandler), but the item itself
    doesn't exist, so the handler legitimately returns 404 on its own - this must
    NOT be rewritten or otherwise touched by RoutingErrorHandler's routing-miss
    logic, which only applies to routes/methods that were never registered.
    """
    url = rest_api_addr + "/api/actions/unknown-uuid"
    request = urllib.request.Request(url, headers={'Accept': 'application/vnd.api+json'})

    try:
        urllib.request.urlopen(request)
        assert False, "expected HTTP 404, but request succeeded"
    except urllib.error.HTTPError as e:
        assert e.code == 404, "expected HTTP 404, got {}".format(e.code)
        assert e.headers.get("Content-Type") == "application/json"
        body = json.loads(e.read().decode('utf-8'))
        assert body["status"] == 404
        assert body["title"] == "Not Found"

    print(" GET /api/actions/unknown-uuid : status 404, expected 404 (matched route/method, app-level miss)")


def unknown_route_test():
    """A path with no registered route at all is a real 404, regardless of
    method (including OPTIONS, which must not be handled generically since
    RouteRegistry has no route to report methods for), and must not carry
    an Allow header.
    """
    url = rest_api_addr + "/node/this-path-does-not-exist"

    for method in ("GET", "OPTIONS", "POST", "PUT", "DELETE"):
        request = urllib.request.Request(url, method=method)
        try:
            urllib.request.urlopen(request)
            assert False, "expected HTTP 404 for {}, but request succeeded".format(method)
        except urllib.error.HTTPError as e:
            assert e.code == 404, "expected HTTP 404 for {}, got {}".format(method, e.code)
            assert e.headers.get("Content-Type") == "application/json"
            body = json.loads(e.read().decode('utf-8'))
            assert body["status"] == 404
            assert body["title"] == "Not Found"
            assert e.headers.get("Allow") is None, "unexpected Allow header on a real 404 for {}".format(method)

        print(" {} /node/this-path-does-not-exist : status 404, no Allow header".format(method))


def node_network_name_test(thread_num):
    url = rest_api_addr + "/node/network-name"

    response_data = [None] * thread_num

    create_multi_thread(get_data_from_url, url, thread_num, response_data)

    valid = [node_network_name_check(data) for data in response_data
             ].count(True)

    print(" /node/network-name : all {}, valid {} ".format(thread_num, valid))


def node_leader_data_test(thread_num):
    url = rest_api_addr + "/node/leader-data"

    response_data = [None] * thread_num

    create_multi_thread(get_data_from_url, url, thread_num, response_data)

    valid = [node_leader_data_check(data) for data in response_data].count(True)

    print(" /node/leader-data : all {}, valid {} ".format(thread_num, valid))


def node_num_of_router_test(thread_num):
    url = rest_api_addr + "/node/num-of-router"

    response_data = [None] * thread_num

    create_multi_thread(get_data_from_url, url, thread_num, response_data)

    valid = [node_num_of_router_check(data) for data in response_data
             ].count(True)

    print(" /v1/node/num-of-router : all {}, valid {} ".format(thread_num, valid))


def node_ext_panid_test(thread_num):
    url = rest_api_addr + "/node/ext-panid"

    response_data = [None] * thread_num

    create_multi_thread(get_data_from_url, url, thread_num, response_data)

    valid = [node_ext_panid_check(data) for data in response_data].count(True)

    print(" /node/ext-panid : all {}, valid {} ".format(thread_num, valid))


def node_coprocessor_version_test(thread_num):
    url = rest_api_addr + "/node/coprocessor/version"

    response_data = [None] * thread_num

    create_multi_thread(get_data_from_url, url, thread_num, response_data)

    valid = [node_coprocessor_version_check(data) for data in response_data].count(True)

    print(" /node/coprocessor/version : all {}, valid {} ".format(thread_num, valid))


def diagnostics_test(thread_num):
    url = rest_api_addr + "/diagnostics"

    response_data = [None] * thread_num

    create_multi_thread(get_data_from_url, url, thread_num, response_data)

    valid = 0
    has_content = 0
    for data in response_data:

        ret = diagnostics_check(data)
        if ret == 1:
            valid += 1
        elif ret == 2:
            valid += 1
            has_content += 1

    print(" /diagnostics : all {}, has content {}, valid {} ".format(
        thread_num, has_content, valid))


def error_test(thread_num):
    url = rest_api_addr + "/hello"

    response_data = [None] * thread_num

    create_multi_thread(get_error_from_url, url, thread_num, response_data)

    valid = [error404_check(data) for data in response_data].count(True)

    print(" /v1/hello : all {}, valid {} ".format(thread_num, valid))


def get_expected_rest_api_version():
    # Regression test for https://github.com/openthread/ot-br-posix/issues/3535:
    # verify that the /.well-known/thread/br-rest discovery endpoint correctly
    # advertises the compile-time OTBR_REST_API_VERSION constant from version.hpp.
    # Parsing the constant directly from the header avoids hardcoding a version string
    # in this test that would require maintenance on future version bumps.
    cur_dir = os.path.dirname(os.path.abspath(__file__))
    version_header = os.path.normpath(os.path.join(cur_dir, "..", "..", "src", "rest", "version.hpp"))

    with open(version_header, encoding="utf-8") as f:
        contents = f.read()

    match = re.search(r'#define\s+OTBR_REST_API_VERSION\s+"([^"]+)"', contents)
    assert match is not None, "OTBR_REST_API_VERSION not found in {}".format(version_header)

    return match.group(1)


def well_known_thread_check(data, expected_version):
    assert data is not None

    assert "api" in data and isinstance(data["api"], dict)
    assert data["api"].get("version") == expected_version
    assert data["api"].get("base") == "/api/"

    assert "links" in data and isinstance(data["links"], list)
    links = {link.get("rel"): link for link in data["links"] if isinstance(link, dict)}

    # Per src/rest/openapi.yaml, the endpoint must advertise itself plus every
    # JSON:API entry point, each typed with the content type it actually serves.
    expected_links = {
        "self": ("/.well-known/thread/br-rest", "application/json"),
        "node": ("/api/node", "application/vnd.api+json"),
        "task": ("/api/actions", "application/vnd.api+json"),
        "device": ("/api/devices", "application/vnd.api+json"),
        "diagnostic": ("/api/diagnostics", "application/vnd.api+json"),
        "traffic-stats": ("/api/traffic-stats", "application/vnd.api+json"),
    }
    # Compare against the raw list length (not len(links), which the dict comprehension
    # above would have already deduplicated) to catch duplicate rel entries as well as
    # unexpected extra links.
    assert len(data["links"]) == len(expected_links), "unexpected or duplicate links: {}".format(
        [link.get("rel") for link in data["links"]])

    for rel, (href, content_type) in expected_links.items():
        link = links.get(rel)
        assert link is not None, "missing link with rel={}".format(rel)
        assert link.get("href") == href
        assert link.get("type") == [content_type]

    return True


def well_known_thread_get(url, result, index):
    req = urllib.request.Request(url, headers={'Accept': 'application/json'})
    with urllib.request.urlopen(req) as response:
        assert response.status == 200
        assert response.headers.get_content_type() == "application/json"
        result[index] = json.loads(response.read())


def well_known_thread_options_test():
    req = urllib.request.Request(rest_api_addr + "/.well-known/thread/br-rest", method='OPTIONS')
    with urllib.request.urlopen(req) as response:
        assert response.status == 204
        assert response.headers.get("Allow") == "GET, OPTIONS"


def well_known_thread_method_not_allowed_test():
    """The discovery endpoint only supports GET and OPTIONS; any other method
    (e.g. DELETE, POST, PUT) must be rejected with 405.
    """
    url = rest_api_addr + "/.well-known/thread/br-rest"

    for method in ("DELETE", "POST", "PUT"):
        request = urllib.request.Request(url, method=method)
        try:
            urllib.request.urlopen(request)
            assert False, "expected HTTP 405 for {}, but request succeeded".format(method)
        except urllib.error.HTTPError as e:
            assert e.code == 405, "expected HTTP 405 for {}, got {}".format(method, e.code)

        print(" {} /.well-known/thread/br-rest : status {}, expected 405".format(method, 405))


def well_known_thread_test(thread_num=1):
    url = rest_api_addr + "/.well-known/thread/br-rest"
    expected_version = get_expected_rest_api_version()

    response_data = [None] * thread_num
    create_multi_thread(well_known_thread_get, url, thread_num, response_data)

    valid = [well_known_thread_check(data, expected_version) for data in response_data].count(True)

    well_known_thread_options_test()
    well_known_thread_method_not_allowed_test()

    print(" /.well-known/thread/br-rest : all {}, valid {} (version {})".format(thread_num, valid, expected_version))


def traffic_stats_test():
    """Exercise task validation, immutable results, retention, and deletion."""
    media_type = 'application/vnd.api+json'
    collection = '/api/traffic-stats'
    action_ids = []

    def request(path, method='GET', body=None, accept=media_type):
        headers = {'Accept': accept}
        data = None
        if body is not None:
            headers['Content-Type'] = media_type
            data = json.dumps(body).encode()
        req = urllib.request.Request(rest_api_addr + path,
                                     data=data,
                                     headers=headers,
                                     method=method)
        return urllib.request.urlopen(req, timeout=5)

    def get(path, accept=media_type):
        with request(path, accept=accept) as response:
            assert response.status == 200
            assert response.headers.get_content_type() == accept
            return json.loads(response.read())

    def delete(path):
        with request(path, method='DELETE') as response:
            assert response.status == 204
            assert response.read() == b''

    def capture():
        body = {'data': [{'type': 'getTrafficStatsTask', 'attributes': {}}]}
        with request('/api/actions', method='POST', body=body) as response:
            assert response.status == 200
            assert response.headers.get_content_type() == media_type
            queued = json.loads(response.read())['data']
        assert len(queued) == 1
        action_id = queued[0]['id']
        assert str(uuid.UUID(action_id)) == action_id
        action_ids.append(action_id)
        deadline = time.monotonic() + 5
        while True:
            action = get('/api/actions/' + action_id)['data']
            assert action['type'] == 'getTrafficStatsTask'
            status = action['attributes']['status']
            if status == 'completed':
                break
            assert status in ('pending', 'active'), action
            assert time.monotonic() < deadline, 'traffic task did not complete'
            time.sleep(0.01)
        assert 'created' in action['attributes']
        result = action['relationships']['result']['data']
        assert result['type'] == 'traffic-stats'
        assert str(uuid.UUID(result['id'])) == result['id']
        return action_id, result['id']

    def check_snapshot(item):
        assert item['type'] == 'trafficStats'
        assert str(uuid.UUID(item['id'])) == item['id']
        attributes = item['attributes']
        assert re.fullmatch(
            r'\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}[+-]\d{2}:\d{2}',
            attributes['created'])
        capacity = attributes['flowCapacityPerDirection']
        assert capacity == 64
        for name in ('threadToExternal', 'externalToThread'):
            direction = attributes[name]
            assert len(direction['flows']) <= capacity
            pairs = set()
            for flow in direction['flows']:
                assert_is_ipv6_address(flow['srcIpv6'])
                assert_is_ipv6_address(flow['dstIpv6'])
                pair = (flow['srcIpv6'], flow['dstIpv6'])
                assert pair not in pairs
                pairs.add(pair)
                for counter in ('packets', 'bytes'):
                    assert type(flow[counter]) is int and flow[counter] >= 0
            for counter in ('packets', 'bytes'):
                total = direction['total'][counter]
                assert type(total) is int and total >= 0
                assert sum(
                    flow[counter] for flow in direction['flows']) <= total

    try:
        delete(collection)
        empty = get(collection)
        assert empty['data'] == []
        assert empty['meta']['collection'] == {
            'offset': 0,
            'limit': 10,
            'total': 0
        }
        assert get(collection, accept='application/json') == []

        for task in ({
                'type': 'getTrafficStatsTask'
        }, {
                'type': 'getTrafficStatsTask',
                'attributes': None
        }, {
                'type': 'getTrafficStatsTask',
                'attributes': {
                    'timeout': 1
                }
        }, {
                'type': 'getTrafficStatsTask',
                'attributes': {
                    'destination': '::1'
                }
        }):
            expect_http_error(
                422,
                lambda task=task: request(
                    '/api/actions', method='POST', body={'data': [task]}))

        action_id, result_id = capture()
        result_path = collection + '/' + result_id
        first = get(result_path)
        check_snapshot(first['data'])
        assert first['data']['id'] == result_id
        attrs = first['data']['attributes']
        counters = {
            key: value for key, value in attrs.items() if key != 'created'
        }
        assert get(result_path, accept='application/json') == counters
        assert counters in get(collection, accept='application/json')
        assert get(collection)['data'] == [first['data']]

        sparse_path = result_path + '?fields%5BtrafficStats%5D=threadToExternal'
        sparse = get(sparse_path)['data']['attributes']
        assert sparse == {
            'created': attrs['created'],
            'threadToExternal': attrs['threadToExternal']
        }
        assert get(sparse_path, accept='application/json') == {
            'threadToExternal': attrs['threadToExternal']
        }
        sparse_collection = get(collection +
                                '?fields%5BtrafficStats%5D=externalToThread')
        assert sparse_collection['data'][0]['attributes'] == {
            'created': attrs['created'],
            'externalToThread': attrs['externalToThread']
        }

        capture()
        assert get(result_path) == first
        for path in (collection, result_path):
            expect_http_error(
                406, lambda path=path: request(path, accept='text/plain'))
            expect_http_error(
                405, lambda path=path: request(path, method='POST', body={}))
            with request(path, method='OPTIONS') as response:
                assert response.status == 204
                assert response.headers.get('Allow') == 'GET, DELETE, OPTIONS'

        for missing_id in ('not-a-uuid', str(uuid.uuid4())):
            missing_path = collection + '/' + missing_id
            expect_http_error(404, lambda path=missing_path: request(path))
            expect_http_error(
                404, lambda path=missing_path: request(path, method='DELETE'))

        delete(result_path)
        expect_http_error(404, lambda: request(result_path))
        assert get('/api/actions/' +
                   action_id)['data']['attributes']['status'] == 'completed'
        delete(collection)
        result_ids = [capture()[1] for _ in range(11)]
        retained = get(collection)
        assert retained['meta']['collection'] == {
            'offset': 0,
            'limit': 10,
            'total': 10
        }
        assert {item['id'] for item in retained['data']} == set(result_ids[1:])
        for item in retained['data']:
            check_snapshot(item)
        expect_http_error(404,
                          lambda: request(collection + '/' + result_ids[0]))
        latest = get(collection + '/' + result_ids[-1])['data']['attributes']
        delete(collection)
        assert get(collection)['data'] == []
        after_delete = get(collection + '/' +
                           capture()[1])['data']['attributes']
        for name in ('threadToExternal', 'externalToThread'):
            for counter in ('packets', 'bytes'):
                assert after_delete[name]['total'][counter] >= latest[name][
                    'total'][counter]
    finally:
        delete(collection)
        for action_id in action_ids:
            delete('/api/actions/' + action_id)

    print(
        ' /api/traffic-stats : tasks, snapshots, sparse fields, retention, deletion, and errors OK'
    )


def epskc_test():
    state_url = rest_api_addr + "/node/ba-epskc/state"
    key_url = rest_api_addr + "/node/ba-epskc/key"

    def put_state(value):
        req = urllib.request.Request(state_url, data=json.dumps(value).encode(), method='PUT')
        req.add_header('Content-Type', 'application/json')
        urllib.request.urlopen(req)

    def get_state():
        return json.loads(urllib.request.urlopen(state_url).read())

    def get_key_status():
        return json.loads(urllib.request.urlopen(key_url).read())

    def post_key(payload):
        req = urllib.request.Request(key_url, data=json.dumps(payload).encode(), method='POST')
        req.add_header('Content-Type', 'application/json')
        return urllib.request.urlopen(req)

    # Regression test for https://github.com/openthread/ot-br-posix/issues/3522: an invalid
    # PUT body must return its real error status (400) rather than being masked as 405.
    expect_http_error(400, lambda: put_state("toggle"))

    # Feature disabled: activation must be refused.
    put_state("disable")
    assert get_state() == "disabled"

    expect_http_error(409, lambda: urllib.request.urlopen(urllib.request.Request(key_url, data=b'{}', method='POST')))

    # Enable, activate, check, deactivate, disable.
    put_state("enable")
    assert get_state() == "enabled"

    status = get_key_status()
    assert status["state"] == "stopped"

    # Invalid payloads must be rejected.
    expect_http_error(400, lambda: post_key({"lifetime": "3600"}))
    expect_http_error(400, lambda: post_key({"port": "49191"}))
    expect_http_error(400, lambda: post_key({"lifetime": 4294967295}))

    # Custom valid parameters (custom lifetime with auto-assigned port).
    data = json.loads(post_key({"lifetime": 30000, "port": 0}).read())
    assert len(data["tap"]) == 9 and data["tap"].isdigit()
    assert 0 < data["port"] <= 65535

    status = get_key_status()
    assert status["state"] == "started" and status["port"] == data["port"]

    # A second activation attempt while one is already active must be refused.
    expect_http_error(409, lambda: urllib.request.urlopen(urllib.request.Request(key_url, data=b'{}', method='POST')))

    urllib.request.urlopen(urllib.request.Request(key_url, method='DELETE'))
    assert get_key_status()["state"] == "stopped"

    put_state("disable")
    assert get_state() == "disabled"

    print(" /node/ba-epskc : OK")


def node_dataset_if_none_match_test():
    url = rest_api_addr + "/node/dataset/pending"

    def put(body, headers, target=None):
        req = urllib.request.Request(target or url, data=body.encode(), method='PUT', headers=headers)
        return urllib.request.urlopen(req)

    body = json.dumps({"activeDataset": {"activeTimestamp": {"seconds": 20}}, "delay": 3600000})

    # A rerun against the same node may find the pending dataset a previous
    # run left behind (there is no DELETE to clean it up with); the
    # conditional create is only expected on a node that has none.
    try:
        with urllib.request.urlopen(url) as response:
            has_pending = response.status == 200
    except urllib.error.HTTPError:
        has_pending = False
    if not has_pending:
        with put(body, {'Content-Type': 'application/json', 'If-None-Match': '*'}) as response:
            assert response.status == 201

    # One is in place now: the conditional write is refused, nothing written.
    expect_http_error(412, lambda: put(body, {'Content-Type': 'application/json', 'If-None-Match': '*'}))

    # Header values other than "*" are rejected, not run unconditionally.
    expect_http_error(400, lambda: put(body, {'Content-Type': 'application/json', 'If-None-Match': '"abc"'}))

    # A failing precondition answers before the body is processed (RFC 9110
    # section 13.2.1), so the malformed body does not turn this into a 400.
    expect_http_error(412, lambda: put("{not json", {'Content-Type': 'application/json', 'If-None-Match': '*'}))

    # On the active dataset of an attached node the role check answers first.
    expect_http_error(409, lambda: put(body, {'Content-Type': 'application/json', 'If-None-Match': '*'},
                                       rest_api_addr + "/node/dataset/active"))

    # Without the header the replace semantics are unchanged.
    body = json.dumps({"activeDataset": {"activeTimestamp": {"seconds": 30}}, "delay": 3600000})
    with put(body, {'Content-Type': 'application/json'}) as response:
        assert response.status == 200

    print(" /node/dataset If-None-Match : OK")


def node_dataset_pending_put_test():
    url = rest_api_addr + "/node/dataset/pending"

    def put(body_dict):
        req = urllib.request.Request(url,
                                     data=json.dumps(body_dict).encode(),
                                     method='PUT',
                                     headers={'Content-Type': 'application/json'})
        return urllib.request.urlopen(req)

    def get_json(target):
        with urllib.request.urlopen(urllib.request.Request(target, headers={'Accept': 'application/json'})) as response:
            assert response.status == 200
            return json.loads(response.read())

    # The pending dataset is registered with the leader via MGMT_PENDING_SET,
    # so the leader raises the delay timer to the allowed minimum (30 s; the
    # network key is unchanged, so not the 5 min key-change default) rather
    # than applying a 1 ms delay verbatim (which, written locally, would
    # migrate this node alone almost immediately).
    body = {"activeDataset": {"activeTimestamp": {"seconds": 20}}, "delay": 1}
    with put(body) as response:
        assert response.status in (200, 201)

    pending = get_json(url)
    assert 1000 < pending["delay"] <= 30000

    # A partial request describes a change to the current network: the fields
    # it leaves out come from the active dataset, not from a freshly generated
    # random one.
    active = get_json(rest_api_addr + "/node/dataset/active")
    assert pending["activeDataset"]["networkKey"] == active["networkKey"]
    assert pending["activeDataset"]["panId"] == active["panId"]

    # A pending timestamp that does not advance is rejected by the leader and
    # reported, not silently accepted.
    body = {
        "activeDataset": {"activeTimestamp": {"seconds": 30}},
        "pendingTimestamp": {"seconds": 1},
        "delay": 3600000,
    }
    expect_http_error(409, lambda: put(body))

    # A request without a pending timestamp gets one generated that advances,
    # even past a pending timestamp ahead of this node's clock.
    body = {
        "activeDataset": {"activeTimestamp": {"seconds": 30}},
        "pendingTimestamp": {"seconds": 1000000000000},
        "delay": 3600000,
    }
    with put(body) as response:
        assert response.status == 200

    body = {"activeDataset": {"activeTimestamp": {"seconds": 30}}, "delay": 3600000}
    with put(body) as response:
        assert response.status == 200
    assert get_json(url)["pendingTimestamp"]["seconds"] > 1000000000000

    # A pending dataset without a delay timer would never apply.
    body = {"activeDataset": {"activeTimestamp": {"seconds": 30}}}
    expect_http_error(400, lambda: put(body))

    print(" /node/dataset/pending PUT : OK")


def api_network_diagnostic_task_test():
    actions_url = rest_api_addr + "/api/actions"
    jsonapi_headers = {
        'Content-Type': 'application/vnd.api+json',
        'Accept': 'application/vnd.api+json',
    }

    def post_action(task_obj):
        req = urllib.request.Request(actions_url,
                                     data=json.dumps({"data": [task_obj]}).encode(),
                                     method='POST',
                                     headers=jsonapi_headers)
        with urllib.request.urlopen(req) as response:
            assert response.status == 200
            return json.loads(response.read())["data"][0]["id"]

    def wait_for_action(action_id, timeout_sec=10):
        deadline = time.time() + timeout_sec
        url = "{}/{}".format(actions_url, action_id)
        while time.time() < deadline:
            req = urllib.request.Request(url, headers={'Accept': 'application/vnd.api+json'})
            with urllib.request.urlopen(req) as response:
                assert response.status == 200
                item = json.loads(response.read())["data"]
                status = item["attributes"]["status"]
                if status not in ("pending", "active"):
                    return item
            time.sleep(0.1)
        raise AssertionError("action {} timed out".format(action_id))

    # Ensure the devices collection is populated with this node's attached attributes.
    discover_id = post_action({
        "type": "updateDeviceCollectionTask",
        "attributes": {"maxAge": 1, "maxRetries": 1, "deviceCount": 1, "timeout": 10},
    })
    discover_item = wait_for_action(discover_id, timeout_sec=15)
    assert discover_item["attributes"]["status"] == "completed"

    with urllib.request.urlopen(urllib.request.Request(rest_api_addr + "/api/node",
                                                       headers={'Accept': 'application/vnd.api+json'})) as resp:
        node_data = json.loads(resp.read())["data"]
    ext_addr = node_data["id"].lower()
    ml_eid_iid = node_data["attributes"]["mlEidIid"].lower()
    rloc_addr = node_data["attributes"]["rlocAddress"]

    with urllib.request.urlopen(urllib.request.Request(rest_api_addr + "/node/rloc16",
                                                       headers={'Accept': 'application/json'})) as resp:
        rloc16 = json.loads(resp.read())

    ml_prefix_int = int(ipaddress.IPv6Address(rloc_addr)) & ~((1 << 64) - 1)
    ml_eid_addr = str(ipaddress.IPv6Address(ml_prefix_int | int(ml_eid_iid, 16)))
    link_local_addr = str(ipaddress.IPv6Address((0xfe80 << 112) | (int(ext_addr, 16) ^ (1 << 57))))
    leader_aloc_addr = str(ipaddress.IPv6Address(ml_prefix_int | 0x000000fffe00fc00))
    realm_local_all_nodes_addr = str(ipaddress.IPv6Address((0xff330040 << 96) | ((ml_prefix_int >> 64) << 32) | 1))

    # 1. Valid extended, rloc (0xXXXX and 00XXXX), mleid, and unicast ipv6 (explicit and implicit) tasks complete
    # with non-empty result IDs.
    for dest_type, dest in (
        ("extended", ext_addr),
        ("rloc", "0x{:04x}".format(rloc16)),
        ("rloc", "00{:04x}".format(rloc16)),
        ("mleid", ml_eid_iid),
        ("ipv6", ml_eid_addr),
        (None, ml_eid_addr),
        ("ipv6", rloc_addr),
        (None, rloc_addr),
        ("ipv6", link_local_addr),
        (None, link_local_addr),
    ):
        attrs = {
            "destination": dest,
            "types": ["extAddress", "rloc16"],
            "timeout": 5,
        }
        if dest_type is not None:
            attrs["destinationType"] = dest_type
        action_id = post_action({
            "type": "getNetworkDiagnosticTask",
            "attributes": attrs,
        })
        item = wait_for_action(action_id, timeout_sec=10)
        assert item["attributes"]["status"] == "completed", "expected completed for {}={}, got {}".format(
            dest_type, dest, item)
        if dest_type in ("ipv6", None):
            assert item["attributes"]["destinationType"] == "ipv6"
        result_id = item.get("relationships", {}).get("result", {}).get("data", {}).get("id", "")
        assert result_id != "", "empty result id for {}={}".format(dest_type, dest)

        diag_url = "{}/api/diagnostics/{}".format(rest_api_addr, result_id)
        with urllib.request.urlopen(urllib.request.Request(diag_url,
                                                           headers={'Accept': 'application/vnd.api+json'})) as resp:
            assert resp.status == 200
            diag_data = json.loads(resp.read())["data"]
            assert diag_data["attributes"]["extAddress"].lower() == ext_addr

    # 2. Invalid destination strings (including non-TMF/reserved multicast, unspecified, loopback, IPv4-mapped) are
    # rejected with HTTP 422.
    for dest_type, invalid_dest in (
        ("extended", "0123456789abcdeg"),
        ("extended", "fd00:0::1234:567"),
        ("rloc", "011234"),
        ("rloc", "0x123g"),
        ("rloc", "fd::12"),
        ("mleid", "0123456789abcdeg"),
        ("ipv6", "not-an-ip"),
        ("ipv6", "ff01::1"),
        ("ipv6", "ff04::1"),
        ("ipv6", "ff0e::1"),
        (None, "ff0e::1"),
        ("ipv6", "ff02::"),
        ("ipv6", "ff03::"),
        ("ipv6", "::"),
        ("ipv6", "::1"),
        ("ipv6", "::ffff:192.0.2.1"),
        ("ipv6", "fe80::"),
    ):

        def _post_invalid(dt=dest_type, d=invalid_dest):
            attrs = {
                "destination": d,
                "types": ["extAddress", "rloc16"],
                "timeout": 2,
            }
            if dt is not None:
                attrs["destinationType"] = dt
            return post_action({
                "type": "getNetworkDiagnosticTask",
                "attributes": attrs,
            })

        expect_http_error(422, _post_invalid)

    # 3. Non-TMF unicast IPv6 (OMR/GUA) and Mesh-Local ALOC destinations fail cleanly with no relationships.
    for bad_scope_addr in ("2001:db8::1", leader_aloc_addr):
        action_id = post_action({
            "type": "getNetworkDiagnosticTask",
            "attributes": {
                "destination": bad_scope_addr,
                "destinationType": "ipv6",
                "types": ["extAddress", "rloc16"],
                "timeout": 5,
            },
        })
        item = wait_for_action(action_id, timeout_sec=10)
        assert item["attributes"]["status"] == "failed", "expected failed for {}, got {}".format(
            bad_scope_addr, item)
        assert "relationships" not in item

    # 4. Unreachable target must not complete with an empty result ID.
    unreachable_rloc = "0x{:04x}".format(rloc16 ^ 0x0400)
    action_id = post_action({
        "type": "getNetworkDiagnosticTask",
        "attributes": {
            "destination": unreachable_rloc,
            "destinationType": "rloc",
            "types": ["extAddress", "rloc16"],
            "timeout": 1,
        },
    })
    item = wait_for_action(action_id, timeout_sec=10)
    assert item["attributes"]["status"] in ("failed", "stopped")
    assert "relationships" not in item

    # 5. Multicast IPv6 getNetworkDiagnosticTask completes after timeout with a to-many result array (or [] on 0 replies).
    for dest_type, dest, expected_count in (
        ("ipv6", "ff03::1", 1),
        (None, "ff03::2", 1),
        (None, "ff02::1", 1),
        ("ipv6", realm_local_all_nodes_addr, 1),
        ("ipv6", "ff03::1234", 0),
    ):
        attrs = {
            "destination": dest,
            "types": ["extAddress", "rloc16"],
            "timeout": 1,
        }
        if dest_type is not None:
            attrs["destinationType"] = dest_type
        action_id = post_action({
            "type": "getNetworkDiagnosticTask",
            "attributes": attrs,
        })
        item = wait_for_action(action_id, timeout_sec=10)
        assert item["attributes"]["status"] == "completed", "expected completed for {}={}, got {}".format(
            dest_type, dest, item)
        assert item["attributes"]["destinationType"] == "ipv6"
        result_data = item.get("relationships", {}).get("result", {}).get("data")
        assert isinstance(result_data, list), "expected to-many result array for {}, got {}".format(dest, item)
        assert len(result_data) == expected_count, "expected {} results for {}, got {}".format(
            expected_count, dest, result_data)
        if expected_count == 1:
            assert result_data[0]["type"] == "diagnostics"
            diag_url = "{}/api/diagnostics/{}".format(rest_api_addr, result_data[0]["id"])
            with urllib.request.urlopen(urllib.request.Request(diag_url,
                                                               headers={'Accept': 'application/vnd.api+json'})) as resp:
                assert resp.status == 200
                diag_data = json.loads(resp.read())["data"]
                assert diag_data["attributes"]["extAddress"].lower() == ext_addr

    # 6. Multicast getNetworkDiagnosticTask rejects synthesized MeshDiag query TLVs with HTTP 422.
    for query_tlv in ("children", "childIpv6Addresses", "routerNeighbors"):

        def _post_mcast_query(tlv=query_tlv):
            return post_action({
                "type": "getNetworkDiagnosticTask",
                "attributes": {
                    "destination": "ff03::1",
                    "destinationType": "ipv6",
                    "types": ["extAddress", tlv],
                    "timeout": 2,
                },
            })

        expect_http_error(422, _post_mcast_query)

    # 7. Multicast resetNetworkDiagCounterTask succeeds for TMF multicast and rejects non-TMF multicast with HTTP 422.
    for dest_type, dest in (("ipv6", "ff03::1"), (None, "ff03::2"), ("ipv6", "ff02::1")):
        attrs = {
            "destination": dest,
            "types": ["macCounters"],
            "timeout": 5,
        }
        if dest_type is not None:
            attrs["destinationType"] = dest_type
        action_id = post_action({
            "type": "resetNetworkDiagCounterTask",
            "attributes": attrs,
        })
        item = wait_for_action(action_id, timeout_sec=10)
        assert item["attributes"]["status"] == "completed", "expected completed reset for {}, got {}".format(dest, item)
        assert item["attributes"]["destinationType"] == "ipv6"

    expect_http_error(
        422,
        lambda: post_action({
            "type": "resetNetworkDiagCounterTask",
            "attributes": {
                "destination": "ff0e::1",
                "destinationType": "ipv6",
                "types": ["macCounters"],
                "timeout": 5,
            },
        }),
    )

    # 8. getEnergyScanTask remains unicast-only and rejects multicast destinations with HTTP 422.
    for dest_type, dest in (("ipv6", "ff03::1"), (None, "ff03::1"), ("ipv6", "ff02::1")):

        def _post_mcast_scan(dt=dest_type, d=dest):
            attrs = {
                "destination": d,
                "channelMask": [11],
                "count": 1,
                "period": 32,
                "scanDuration": 10,
                "timeout": 5,
            }
            if dt is not None:
                attrs["destinationType"] = dt
            return post_action({
                "type": "getEnergyScanTask",
                "attributes": attrs,
            })

        expect_http_error(422, _post_mcast_scan)

    print(" /api/actions getNetworkDiagnosticTask : OK")


def network_diagnostic_enhanced_route_test():
    actions_url = rest_api_addr + "/api/actions"
    jsonapi_headers = {
        'Accept': 'application/vnd.api+json',
        'Content-Type': 'application/vnd.api+json',
    }

    def post_action(payload):
        req = urllib.request.Request(actions_url,
                                     data=json.dumps(payload).encode(),
                                     method='POST',
                                     headers=jsonapi_headers)
        with urllib.request.urlopen(req) as response:
            assert response.status == 200
            return json.loads(response.read())

    def wait_action(action_id, timeout=15):
        url = actions_url + "/" + action_id
        deadline = time.time() + timeout
        while time.time() < deadline:
            req = urllib.request.Request(url, headers={'Accept': 'application/vnd.api+json'})
            with urllib.request.urlopen(req) as response:
                data = json.loads(response.read())
                status = data["data"]["attributes"]["status"]
                if status == "completed":
                    return data
                assert status in ("pending", "active"), f"unexpected action status: {status}"
            time.sleep(0.2)
        raise AssertionError(f"action {action_id} timed out")

    ext_addr = json.loads(urllib.request.urlopen(rest_api_addr + "/node/ext-address").read()).lower()
    leader_data = json.loads(urllib.request.urlopen(rest_api_addr + "/node/leader-data").read())

    discover_resp = post_action({
        "data": [{
            "type": "updateDeviceCollectionTask",
            "attributes": {
                "maxAge": 1,
                "maxRetries": 1,
                "deviceCount": 1,
                "timeout": 10,
            },
        }]
    })
    wait_action(discover_resp["data"][0]["id"])

    diag_resp = post_action({
        "data": [{
            "type": "getNetworkDiagnosticTask",
            "attributes": {
                "destination": ext_addr,
                "types": ["enhancedRoute"],
                "timeout": 10,
            },
        }]
    })
    completed_action = wait_action(diag_resp["data"][0]["id"])
    diag_id = completed_action["data"]["relationships"]["result"]["data"]["id"]

    diag_url = rest_api_addr + "/api/diagnostics/" + diag_id
    req = urllib.request.Request(diag_url, headers={'Accept': 'application/vnd.api+json'})
    with urllib.request.urlopen(req) as response:
        assert response.status == 200
        diag_item = json.loads(response.read())

    attrs = diag_item["data"]["attributes"]
    assert "enhancedRoute" in attrs
    enhanced_route = attrs["enhancedRoute"]
    assert isinstance(enhanced_route, list) and len(enhanced_route) >= 1

    self_entries = [entry for entry in enhanced_route if entry.get("isSelf") is True]
    assert len(self_entries) == 1
    assert self_entries[0] == {
        "routeId": leader_data["leaderRouterId"],
        "isSelf": True,
    }

    urllib.request.urlopen(urllib.request.Request(rest_api_addr + "/api/diagnostics", method='DELETE'))
    urllib.request.urlopen(urllib.request.Request(actions_url, method='DELETE'))

    print(" /api/diagnostics enhancedRoute : OK")


def main():
    node_test(200)
    node_rloc_test(200)
    node_rloc16_test(200)
    node_ext_address_test(200)
    node_state_test(200)
    node_state_put_invalid_body_test()
    node_state_put_unsupported_method_test()
    node_ext_address_put_method_not_allowed_test()
    node_state_delete_method_not_allowed_test()
    node_state_options_test()
    node_ext_address_options_test()
    node_options_test()
    api_actions_item_not_found_test()
    unknown_route_test()
    node_network_name_test(200)
    node_state_test_attached()  # wait for attached state
    node_leader_data_test(200)
    node_num_of_router_test(200)
    node_ext_panid_test(200)
    node_coprocessor_version_test(200)
    # diagnostics_test(20)  # partly replaced with restjsonapi tests
    error_test(10)
    well_known_thread_test(20)
    traffic_stats_test()
    # Pending dataset writes require an attached node. epskc_test disables
    # Thread and the node only comes back through auto-attach, so these run
    # before it, while the attached state is deterministic.
    node_dataset_if_none_match_test()
    node_dataset_pending_put_test()
    api_network_diagnostic_task_test()
    network_diagnostic_enhanced_route_test()
    epskc_test()

    return 0


if __name__ == '__main__':
    exit(main())
