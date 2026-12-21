/*
 *  Copyright (c) 2026, The OpenThread Authors.
 *  All rights reserved.
 *
 *  Redistribution and use in source and binary forms, with or without
 *  modification, are permitted provided that the following conditions are met:
 *  1. Redistributions of source code must retain the above copyright
 *     notice, this list of conditions and the following disclaimer.
 *  2. Redistributions in binary form must reproduce the above copyright
 *     notice, this list of conditions and the following disclaimer in the
 *     documentation and/or other materials provided with the distribution.
 *  3. Neither the name of the copyright holder nor the
 *     names of its contributors may be used to endorse or promote products
 *     derived from this software without specific prior written permission.
 *
 *  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 *  AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 *  IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 *  ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 *  LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 *  CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 *  SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 *  INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 *  CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 *  ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 *  POSSIBILITY OF SUCH DAMAGE.
 */

'use strict';

const assert = require('assert');
const fs = require('fs');
const path = require('path');
const vm = require('vm');

const REPO_ROOT = path.resolve(__dirname, '..', '..');
const APP_JS_PATH = path.join(REPO_ROOT, 'src/web/web-service/frontend/res/js/app.js');
const INDEX_HTML_PATH = path.join(REPO_ROOT, 'src/web/web-service/frontend/index.html');
const NAMES_HPP_PATH = path.join(REPO_ROOT, 'src/rest/names.hpp');
const DIAG_TYPES_HPP_PATH = path.join(REPO_ROOT, 'src/rest/diagnostic_types.hpp');

const APP_JS_SOURCE = fs.readFileSync(APP_JS_PATH, 'utf8');

function createLocalStorageMock(initialEntries) {
    const store = new Map(Object.entries(initialEntries || {}));
    return {
        getItem(key) {
            return store.has(key) ? store.get(key) : null;
        },
        setItem(key, value) {
            store.set(key, String(value));
        },
        removeItem(key) {
            store.delete(key);
        },
        clear() {
            store.clear();
        },
    };
}

function createD3Mock(topographEl) {
    const tooltips = [];
    const linkStrokes = [];
    let drawCount = 0;
    let activeForceCount = 0;
    let totalForceStarts = 0;
    let totalForceStops = 0;

    function makeSelection(kind, boundData) {
        let items = Array.isArray(boundData) ? boundData : null;
        const sel = {
            append(tag) {
                if (kind === 'body' && tag === 'div') {
                    tooltips.push({ className: '' });
                    return makeSelection('tooltip');
                }
                if (kind === 'd3graph' && tag === 'svg') {
                    drawCount += 1;
                    topographEl.innerHTML += '<svg></svg>';
                }
                return makeSelection(tag, items);
            },
            selectAll(selector) {
                if (kind === 'body' && selector === '.tooltip') {
                    return {
                        remove() {
                            tooltips.length = 0;
                        },
                    };
                }
                return makeSelection(selector);
            },
            attr(name, val) {
                if (typeof val === 'function' && items) {
                    items.forEach((item) => val(item));
                }
                return sel;
            },
            style(name, val) {
                if (typeof val === 'function' && items) {
                    items.forEach((item) => {
                        const res = val(item);
                        if (kind === 'line' && name === 'stroke') {
                            linkStrokes.push(res);
                        }
                    });
                }
                return sel;
            },
            text() { return sel; },
            call() { return sel; },
            data(arr) {
                items = Array.isArray(arr) ? arr : [];
                return sel;
            },
            enter() { return sel; },
            on() { return sel; },
            transition() { return sel; },
            remove() { return sel; },
        };
        return sel;
    }

    return {
        getTooltipCount() {
            return tooltips.length;
        },
        getDrawCount() {
            return drawCount;
        },
        getActiveForceCount() {
            return activeForceCount;
        },
        getTotalForceStarts() {
            return totalForceStarts;
        },
        getTotalForceStops() {
            return totalForceStops;
        },
        getLinkStrokes() {
            return linkStrokes.slice();
        },
        clearLinkStrokes() {
            linkStrokes.length = 0;
        },
        behavior: {
            zoom() {
                const z = {
                    scaleExtent() { return z; },
                    on() { return z; },
                };
                return z;
            },
        },
        layout: {
            force() {
                let nodes = [];
                let links = [];
                let running = false;
                const f = {
                    distance() { return f; },
                    charge() { return f; },
                    linkStrength() { return f; },
                    size() { return f; },
                    nodes(n) {
                        if (arguments.length === 0) {
                            return nodes;
                        }
                        nodes = n;
                        return f;
                    },
                    links(l) {
                        if (arguments.length === 0) {
                            return links;
                        }
                        links = l;
                        return f;
                    },
                    start() {
                        if (!running) {
                            running = true;
                            activeForceCount += 1;
                            totalForceStarts += 1;
                        }
                        links.forEach((link) => {
                            if (typeof link.source === 'number') {
                                link.source = nodes[link.source];
                            }
                            if (typeof link.target === 'number') {
                                link.target = nodes[link.target];
                            }
                        });
                        return f;
                    },
                    stop() {
                        if (running) {
                            running = false;
                            activeForceCount -= 1;
                            totalForceStops += 1;
                        }
                        return f;
                    },
                    drag() {},
                    on() { return f; },
                };
                return f;
            },
        },
        scale: {
            linear() {
                const s = (v) => 'color(' + v + ')';
                s.domain = () => s;
                s.range = () => s;
                return s;
            },
        },
        select(selector) {
            if (selector === 'body') {
                return makeSelection('body');
            }
            if (selector === '.d3graph') {
                return makeSelection('d3graph');
            }
            return makeSelection(selector);
        },
        selectAll(selector) {
            if (selector === '.tooltip') {
                return {
                    remove() {
                        tooltips.length = 0;
                    },
                };
            }
            return makeSelection(selector);
        },
        event: { translate: [0, 0], scale: 1, pageX: 0, pageY: 0 },
    };
}

function createControllerHarness(options) {
    const opts = options || {};
    const topographEl = { innerHTML: '' };
    const d3Mock = createD3Mock(topographEl);
    const localStorageMock = opts.localStorage !== undefined ? opts.localStorage : createLocalStorageMock();
    const handlers = opts.http || {};

    let applyAsyncCount = 0;
    let applyCount = 0;
    const destroyCallbacks = [];

    const scope = {
        $applyAsync(fn) {
            applyAsyncCount += 1;
            if (typeof fn === 'function') {
                fn();
            }
        },
        $apply(fn) {
            applyCount += 1;
            if (typeof fn === 'function') {
                fn();
            }
        },
        $on(eventName, cb) {
            if (eventName === '$destroy') {
                destroyCallbacks.push(cb);
            }
        },
    };

    const httpCalls = [];
    const callHandler = (method, url, body, config) => {
        httpCalls.push({ method, url, body, config });
        if (url === 'get_rest_api_info' && !handlers.getRestApiInfo) {
            return Promise.resolve({ data: { error: 0, host: '127.0.0.1', port: '8081' } });
        }
        if (typeof handlers[method] === 'function') {
            return Promise.resolve().then(() => handlers[method](url, body, config));
        }
        return Promise.reject({ status: 404, data: { title: 'Not Found' } });
    };

    const $http = (req) => callHandler(req.method.toLowerCase(), req.url, req.data, req);
    $http.get = (url, config) => callHandler('get', url, null, config);
    $http.post = (url, body, config) => callHandler('post', url, body, config);
    $http.delete = (url, config) => callHandler('delete', url, null, config);

    let registeredCtrl = null;
    let registeredService = null;

    const angularMock = {
        copy(value) {
            return value === undefined ? undefined : JSON.parse(JSON.stringify(value));
        },
        element(el) {
            return el;
        },
        module() {
            const mod = {
                controller(name, fn) {
                    if (name === 'AppCtrl') {
                        registeredCtrl = fn;
                    }
                    return mod;
                },
                service(name, fn) {
                    if (name === 'sharedProperties') {
                        registeredService = fn();
                    }
                    return mod;
                },
            };
            return mod;
        },
    };

    const sandbox = {
        angular: angularMock,
        d3: d3Mock,
        window: {
            location: {
                protocol: 'http:',
                hostname: 'localhost',
                host: 'localhost:8080',
            },
            localStorage: localStorageMock,
        },
        document: {
            body: {},
            getElementById(id) {
                return id === 'topograph' ? topographEl : null;
            },
            querySelector() {
                return {};
            },
        },
        console: {
            log() {},
            warn() {},
            error() {},
        },
        setTimeout,
        clearTimeout,
        encodeURIComponent,
        Promise,
        Set,
        Map,
        Date,
        Object,
        Array,
        Math,
        Number,
        String,
        Boolean,
        JSON,
        parseInt,
    };

    vm.runInNewContext(APP_JS_SOURCE, sandbox, { filename: APP_JS_PATH });
    assert.strictEqual(typeof registeredCtrl, 'function', 'AppCtrl should be registered');

    const $mdDialog = {
        alert: () => ({ parent: () => ({ clickOutsideToClose: () => ({ title: () => ({ textContent: () => ({ ariaLabel: () => ({ ok: () => ({}) }) }) }) }) }) }),
        confirm: () => ({}),
        show: () => Promise.resolve(),
        hide: () => {},
        cancel: () => {},
    };
    const $interval = () => ({});
    $interval.cancel = () => {};

    registeredCtrl(scope, $http, $mdDialog, $interval, registeredService);

    if (opts.instantSleep !== false) {
        scope.sleep = async () => {};
    }

    return {
        scope,
        d3Mock,
        topographEl,
        httpCalls,
        localStorageMock,
        getApplyAsyncCount: () => applyAsyncCount,
        getApplyCount: () => applyCount,
        destroy: () => destroyCallbacks.forEach((cb) => cb()),
    };
}

function makeDiagEntry(extAddress, rloc16, routerId, opts) {
    const extra = opts || {};
    const entry = {
        extAddress,
        rloc16,
        routerId,
    };
    if (extra.isLeader !== undefined) {
        entry.isLeader = extra.isLeader;
    }
    if (extra.leaderData !== undefined) {
        entry.leaderData = extra.leaderData;
    }
    if (extra.routeData !== undefined) {
        entry.route = { idSequence: 1, routeData: extra.routeData };
    }
    if (extra.childTable !== undefined) {
        entry.childTable = extra.childTable;
    }
    if (extra.routerNeighbors !== undefined) {
        entry.routerNeighbors = extra.routerNeighbors;
    }
    if (extra.vendorName !== undefined) {
        entry.vendorName = extra.vendorName;
    }
    if (extra.created !== undefined) {
        entry.created = extra.created;
    }
    return entry;
}

async function testPartialDiagnosticsStoppedAndFailedThenReload() {
    const devices = [
        { extAddress: '1111111111111111', role: 'leader' },
        { extAddress: '2222222222222222', role: 'router' },
        { extAddress: '3333333333333333', role: 'router' },
        { extAddress: '4444444444444444', role: 'router' },
        { extAddress: '5555555555555555', role: 'child' },
    ];

    let reloadRound = 1;
    let nextActionNum = 1;
    let activeActions = 0;
    let maxConcurrentActions = 0;
    const actionsById = new Map();
    const diagsById = new Map();

    const harness = createControllerHarness({
        http: {
            delete(url) {
                throw new Error('Unexpected DELETE call: ' + url);
            },
            get(url) {
                if (url.endsWith('/api/node')) {
                    return { data: { networkName: 'MeshNet', rloc16: '0x0000', leaderData: { leaderRouterId: 0 } } };
                }
                if (url.endsWith('/api/devices')) {
                    return { data: devices };
                }
                if (url.includes('/api/actions/')) {
                    const actionId = url.split('/api/actions/')[1];
                    const action = actionsById.get(actionId);
                    assert(action, 'Unknown action id: ' + actionId);
                    action.polls += 1;
                    if (action.polls === 1) {
                        return { data: { data: { id: actionId, attributes: { status: 'active' } } } };
                    }
                    activeActions -= 1;
                    if (action.terminalStatus === 'completed') {
                        return {
                            data: {
                                data: {
                                    id: actionId,
                                    attributes: { status: 'completed' },
                                    relationships: {
                                        result: { data: { type: 'diagnostics', id: action.diagId } },
                                    },
                                },
                            },
                        };
                    }
                    return { data: { data: { id: actionId, attributes: { status: action.terminalStatus } } } };
                }
                if (url.includes('/api/diagnostics/')) {
                    const diagId = url.split('/api/diagnostics/')[1];
                    const entry = diagsById.get(diagId);
                    assert(entry, 'Unknown diagnostic id: ' + diagId);
                    return { data: entry };
                }
                throw new Error('Unexpected GET url: ' + url);
            },
            post(url, body) {
                assert(url.endsWith('/api/actions'));
                const dest = body.data[0].attributes.destination;
                assert.notStrictEqual(dest, '5555555555555555', 'Child devices should not be queried');

                activeActions += 1;
                if (activeActions > maxConcurrentActions) {
                    maxConcurrentActions = activeActions;
                }

                const actionId = 'act-' + nextActionNum++;
                const diagId = 'diag-' + actionId;
                let terminalStatus = 'completed';

                if (reloadRound === 1) {
                    if (dest === '3333333333333333') {
                        terminalStatus = 'stopped';
                    } else if (dest === '4444444444444444') {
                        terminalStatus = 'failed';
                    }
                }

                if (terminalStatus === 'completed') {
                    const routerIndex = devices.findIndex((d) => d.extAddress === dest);
                    const rloc16 = '0x' + ((routerIndex << 10) >>> 0).toString(16).padStart(4, '0');
                    diagsById.set(
                        diagId,
                        makeDiagEntry(dest, rloc16, routerIndex, {
                            isLeader: routerIndex === 0,
                            routeData: [
                                { routeId: 0, linkQualityIn: 3, linkQualityOut: 3 },
                                { routeId: 1, linkQualityIn: 3, linkQualityOut: 3 },
                                { routeId: 2, linkQualityIn: 3, linkQualityOut: 3 },
                                { routeId: 3, linkQualityIn: 3, linkQualityOut: 3 },
                            ],
                            childTable: routerIndex === 0 ? [{ childId: 1, timeout: 240, mode: {} }] : [],
                            routerNeighbors: routerIndex === 0 ? [{ rloc16: '0x0400', frameErrorRate: 0.5 }] : undefined,
                        })
                    );
                }

                actionsById.set(actionId, { dest, diagId, terminalStatus, polls: 0 });
                return { data: { data: [{ id: actionId, attributes: { status: 'pending' } }] } };
            },
        },
    });

    await harness.scope.showTopology();

    // Every topology HTTP request must pass a bounded per-request timeout.
    const apiCalls = harness.httpCalls.filter((c) => c.url.includes('/api/'));
    assert(apiCalls.length > 0);
    for (const call of apiCalls) {
        assert(call.config && typeof call.config.timeout === 'number' && call.config.timeout > 0,
            'Expected bounded timeout on ' + call.method + ' ' + call.url);
    }

    assert.strictEqual(maxConcurrentActions, 1, 'Diagnostic requests must be serialized');
    assert.strictEqual(harness.scope.graphisReady, true, 'Spinner must be released after partial results');
    assert.strictEqual(harness.scope.isTopologyLoading, false, 'Reload must be re-enabled');
    assert.strictEqual(harness.scope.hasTopologyGraph, true);
    assert.strictEqual(harness.scope.NumOfRouter, 2);
    assert.strictEqual(harness.scope.graphInfo.nodes.length, 3, '2 routers + 1 child');
    assert.strictEqual(harness.scope.topologyStatus.isStale, false);
    assert.strictEqual(harness.scope.topologyStatus.isPartial, true);
    assert.strictEqual(harness.scope.topologyStatus.hasError, false);
    assert(harness.scope.topologyStatus.summary.includes('Loaded 2 of 4 routers'));
    assert.strictEqual(harness.scope.topologyStatus.warnings.length, 2);
    assert(harness.scope.topologyStatus.warnings.some((w) => w.includes('3333333333333333') && w.includes('stopped')));
    assert(harness.scope.topologyStatus.warnings.some((w) => w.includes('4444444444444444') && w.includes('failed')));
    assert.strictEqual(harness.d3Mock.getTooltipCount(), 1, 'Exactly one tooltip element should exist');
    assert.strictEqual(harness.d3Mock.getActiveForceCount(), 1, 'Exactly one D3 force layout should be active');
    assert(harness.d3Mock.getLinkStrokes().includes('color(0.5)'), 'Link stroke callback should color high error rate');
    assert(harness.getApplyAsyncCount() > 0, '$applyAsync should be called');
    assert.strictEqual(harness.getApplyCount(), 0, 'Fragile $scope.$apply() should not be used by showTopology');

    // Second Reload succeeds for all 4 routers and stops previous force layout.
    reloadRound = 2;
    await harness.scope.reloadGraph();

    assert.strictEqual(maxConcurrentActions, 1, 'Second reload must also serialize requests');
    assert.strictEqual(harness.scope.graphisReady, true);
    assert.strictEqual(harness.scope.isTopologyLoading, false);
    assert.strictEqual(harness.scope.NumOfRouter, 4);
    assert.strictEqual(harness.scope.topologyStatus.summary, 'Loaded 4 of 4 routers.');
    assert.strictEqual(harness.scope.topologyStatus.warnings.length, 0);
    assert.strictEqual(harness.scope.topologyStatus.isStale, false);
    assert.strictEqual(harness.scope.topologyStatus.isPartial, false);
    assert.strictEqual(harness.d3Mock.getTooltipCount(), 1, 'Reload must not leak duplicate tooltips');
    assert.strictEqual(harness.d3Mock.getActiveForceCount(), 1, 'Reload must stop prior force simulation');
    assert.strictEqual(harness.d3Mock.getTotalForceStops(), 1);

    // Slider change re-renders graph without leaking force simulations or tooltips.
    harness.scope.drawGraph();
    assert.strictEqual(harness.d3Mock.getActiveForceCount(), 1);
    assert.strictEqual(harness.d3Mock.getTooltipCount(), 1);
}

async function testUnboundedPollProtectionPendingAndActive() {
    const devices = [
        { extAddress: 'aaaaaaaaaaaaaaaa', role: 'router' },
        { extAddress: 'bbbbbbbbbbbbbbbb', role: 'router' },
        { extAddress: 'cccccccccccccccc', role: 'leader' },
    ];
    const pollCounts = new Map();
    const actionMap = new Map();
    let seq = 1;

    const harness = createControllerHarness({
        http: {
            get(url) {
                if (url.endsWith('/api/node')) {
                    return { data: { networkName: 'MeshNet', rloc16: '0x0400', leaderData: { leaderRouterId: 1 } } };
                }
                if (url.endsWith('/api/devices')) {
                    return { data: devices };
                }
                if (url.includes('/api/actions/')) {
                    const id = url.split('/api/actions/')[1];
                    const info = actionMap.get(id);
                    pollCounts.set(id, (pollCounts.get(id) || 0) + 1);
                    if (info.type === 'updateDeviceCollectionTask') {
                        return { data: { data: { id, attributes: { status: 'active' } } } };
                    }
                    if (info.dest === 'aaaaaaaaaaaaaaaa') {
                        return { data: { data: { id, attributes: { status: 'pending' } } } };
                    }
                    if (info.dest === 'bbbbbbbbbbbbbbbb') {
                        return { data: { data: { id, attributes: { status: 'active' } } } };
                    }
                    return {
                        data: {
                            data: {
                                id,
                                attributes: { status: 'completed' },
                                relationships: { result: { data: { type: 'diagnostics', id: 'diag-c' } } },
                            },
                        },
                    };
                }
                if (url.endsWith('/api/diagnostics/diag-c')) {
                    return { data: makeDiagEntry('cccccccccccccccc', '0x0400', 1, { isLeader: true }) };
                }
                throw new Error('Unexpected GET: ' + url);
            },
            post(url, body) {
                const id = 'poll-' + seq++;
                const task = body.data[0];
                actionMap.set(id, { type: task.type, dest: task.attributes.destination });
                return { data: { data: [{ id, attributes: { status: 'pending' } }] } };
            },
        },
    });

    await harness.scope.showTopology();

    assert.strictEqual(harness.scope.graphisReady, true);
    assert.strictEqual(harness.scope.isTopologyLoading, false);
    assert.strictEqual(harness.scope.NumOfRouter, 1);
    assert.strictEqual(harness.scope.topologyStatus.warnings.length, 2);
    assert(harness.scope.topologyStatus.warnings.some((w) => w.includes('aaaaaaaaaaaaaaaa') && w.includes('pending')));
    assert(harness.scope.topologyStatus.warnings.some((w) => w.includes('bbbbbbbbbbbbbbbb') && w.includes('active')));
    assert(pollCounts.get('poll-1') > 1 && pollCounts.get('poll-1') <= 35, 'Pending poll count must be finite');
    assert(pollCounts.get('poll-2') > 1 && pollCounts.get('poll-2') <= 35, 'Active poll count must be finite');

    const discoveryRes = await harness.scope.updateDeviceCollection(16);
    assert.strictEqual(discoveryRes.ok, false);
    assert.strictEqual(discoveryRes.status, 'timeout');
    assert(pollCounts.get('poll-4') > 1 && pollCounts.get('poll-4') <= 45, 'Discovery poll count must be finite');
}

async function testHttpAndNetworkFailuresPreserveStaleGraph() {
    let mode = 'ok';
    const devices = [
        { extAddress: '1010101010101010', role: 'leader' },
        { extAddress: '2020202020202020', role: 'router' },
    ];
    let actionSeq = 1;
    const actionDest = new Map();

    const harness = createControllerHarness({
        http: {
            get(url) {
                if (url.endsWith('/api/node')) {
                    if (mode === 'devices-503') {
                        return Promise.reject({ status: 503 });
                    }
                    return { data: { networkName: 'MeshNet', rloc16: '0x0400', leaderData: { leaderRouterId: 1 } } };
                }
                if (url.endsWith('/api/devices')) {
                    if (mode === 'devices-503') {
                        return Promise.reject({ status: 503, data: { title: 'Service Unavailable' } });
                    }
                    return { data: devices };
                }
                if (url.includes('/api/actions/')) {
                    if (mode === 'action-neterr') {
                        return Promise.reject({ status: -1 });
                    }
                    const id = url.split('/api/actions/')[1];
                    return {
                        data: {
                            data: {
                                id,
                                attributes: { status: 'completed' },
                                relationships: { result: { data: { type: 'diagnostics', id: 'd-' + id } } },
                            },
                        },
                    };
                }
                if (url.includes('/api/diagnostics/')) {
                    if (mode === 'diag-404') {
                        return Promise.reject({ status: 404, data: { title: 'Not Found' } });
                    }
                    const id = url.split('/api/diagnostics/d-')[1];
                    const dest = actionDest.get(id);
                    const isFirst = dest === '1010101010101010';
                    return {
                        data: makeDiagEntry(dest, isFirst ? '0x0400' : '0x0800', isFirst ? 1 : 2, {
                            isLeader: isFirst,
                            routeData: [
                                { routeId: 1, linkQualityIn: 3, linkQualityOut: 3 },
                                { routeId: 2, linkQualityIn: 3, linkQualityOut: 3 },
                            ],
                        }),
                    };
                }
                throw new Error('Unexpected GET: ' + url);
            },
            post(url, body) {
                if (mode === 'post-500') {
                    return Promise.reject({ status: 500, data: { detail: 'backend busy' } });
                }
                const id = 'a-' + actionSeq++;
                actionDest.set(id, body.data[0].attributes.destination);
                return { data: { data: [{ id, attributes: { status: 'pending' } }] } };
            },
        },
    });

    await harness.scope.showTopology();
    assert.strictEqual(harness.scope.NumOfRouter, 2);
    assert.strictEqual(harness.scope.hasTopologyGraph, true);
    const savedSvg = harness.topographEl.innerHTML;
    const savedNodes = harness.scope.graphInfo.nodes.slice();
    assert(savedSvg.length > 0);

    for (const failureMode of ['devices-503', 'post-500', 'action-neterr', 'diag-404']) {
        mode = failureMode;
        await harness.scope.reloadGraph();

        assert.strictEqual(harness.scope.graphisReady, true, failureMode + ': spinner must be released');
        assert.strictEqual(harness.scope.isTopologyLoading, false, failureMode + ': loading must be false');
        assert.strictEqual(harness.scope.hasTopologyGraph, true, failureMode + ': previous graph must stay visible');
        assert.strictEqual(harness.scope.NumOfRouter, 2, failureMode + ': previous router count must be preserved');
        assert.strictEqual(harness.scope.graphInfo.nodes.length, savedNodes.length, failureMode + ': nodes preserved');
        assert.strictEqual(harness.topographEl.innerHTML, savedSvg, failureMode + ': SVG must not be wiped');
        assert.strictEqual(harness.scope.topologyStatus.isStale, true, failureMode + ': must be marked stale');
        assert.strictEqual(harness.scope.topologyStatus.hasError, true, failureMode + ': must set hasError');
        if (failureMode !== 'devices-503') {
            assert.strictEqual(harness.scope.topologyStatus.warnings.length, 2, failureMode + ': warnings per device');
        }
    }

    const emptyHarness = createControllerHarness({
        http: {
            get(url) {
                if (url.endsWith('/api/node') || url.endsWith('/api/devices')) {
                    return Promise.reject({ status: -1 });
                }
                throw new Error('Unexpected GET: ' + url);
            },
        },
    });
    await emptyHarness.scope.showTopology();
    assert.strictEqual(emptyHarness.scope.graphisReady, true);
    assert.strictEqual(emptyHarness.scope.hasTopologyGraph, false);
    assert.strictEqual(emptyHarness.scope.topologyStatus.isStale, false);
    assert.strictEqual(emptyHarness.scope.topologyStatus.hasError, true);
    assert.strictEqual(emptyHarness.scope.NumOfRouter, 0);
}

async function testMissingResultRelationshipFallbackUsesJsonApiTimestamps() {
    let fallbackAcceptHeader = null;
    const harness = createControllerHarness({
        http: {
            delete(url) {
                throw new Error('DELETE must not be called: ' + url);
            },
            get(url, body, config) {
                if (url.endsWith('/api/node')) {
                    return { data: { networkName: 'MeshNet', rloc16: '0x0400', leaderData: { leaderRouterId: 1 } } };
                }
                if (url.endsWith('/api/devices')) {
                    return { data: [{ extAddress: 'aa00bb00cc00dd00', role: 'leader' }] };
                }
                if (url.endsWith('/api/actions/act-fallback')) {
                    return { data: { data: { id: 'act-fallback', attributes: { status: 'completed' } } } };
                }
                if (url.endsWith('/api/diagnostics')) {
                    fallbackAcceptHeader = config && config.headers && config.headers.Accept;
                    return {
                        data: {
                            data: [
                                {
                                    id: 'diag-new',
                                    type: 'networkDiagnostic',
                                    attributes: makeDiagEntry('aa00bb00cc00dd00', '0x0400', 1, {
                                        isLeader: true,
                                        vendorName: 'NewVendor',
                                        created: '2026-12-21T04:00:10Z',
                                    }),
                                },
                                {
                                    id: 'diag-old',
                                    type: 'networkDiagnostic',
                                    attributes: makeDiagEntry('aa00bb00cc00dd00', '0x0400', 1, {
                                        isLeader: true,
                                        vendorName: 'OldVendor',
                                        created: '2026-12-21T04:00:01Z',
                                    }),
                                },
                            ],
                        },
                    };
                }
                throw new Error('Unexpected GET: ' + url);
            },
            post() {
                return { data: { data: [{ id: 'act-fallback', attributes: { status: 'pending' } }] } };
            },
        },
    });

    await harness.scope.showTopology();

    assert.strictEqual(fallbackAcceptHeader, 'application/vnd.api+json', 'Fallback must request JSON:API for timestamps');
    assert.strictEqual(harness.scope.graphisReady, true);
    assert.strictEqual(harness.scope.NumOfRouter, 1);
    assert.strictEqual(harness.scope.graphInfo.nodes[0].vendorName, 'NewVendor', 'Newest created entry must win');
    assert.strictEqual(harness.scope.topologyStatus.summary, 'Loaded 1 of 1 router.');
    assert.strictEqual(harness.scope.topologyStatus.warnings.length, 0);
}

async function testPartialAndCustomTlvBuildTopologyLeaderTransitionAndDataInit() {
    let nodeResolved = false;
    const harness = createControllerHarness({
        http: {
            get(url) {
                if (url.endsWith('/api/node')) {
                    return new Promise((resolve) => {
                        setTimeout(() => {
                            nodeResolved = true;
                            resolve({ data: { networkName: 'DetachedNet' } });
                        }, 10);
                    });
                }
                throw new Error('Unexpected GET: ' + url);
            },
        },
    });

    await harness.scope.dataInit();
    assert.strictEqual(nodeResolved, true, 'await dataInit() must actually wait for /api/node');
    assert.strictEqual(harness.scope.basicInfo.networkName, 'DetachedNet');

    // intToHexString safety checks.
    assert.strictEqual(harness.scope.intToHexString(undefined, 4), '');
    assert.strictEqual(harness.scope.intToHexString(null, 2), '');
    assert.strictEqual(harness.scope.intToHexString(NaN, 2), '');
    assert.strictEqual(harness.scope.intToHexString(0, 4), '0000');
    assert.strictEqual(harness.scope.intToHexString(0x2800, 4), '2800');
    assert.strictEqual(harness.scope.intToHexString('0x0A', 2), '0a');
    assert.strictEqual(harness.scope.intToHexString('0x400', 4), '0400');
    assert.strictEqual(harness.scope.intToHexString('0X00400', 4), '0400');

    // Non-router entry first (including malformed routerId) + routers with route and childTable omitted.
    harness.scope.networksDiagInfo = [
        { extAddress: '9999999999999999', rloc16: '0x0401', routerId: 'not-hex' },
        { extAddress: '1111111111111111', rloc16: '0x0400', routerId: '' },
        { extAddress: '2222222222222222', rloc16: '0x0800', routerId: 2 },
    ];
    harness.scope.buildTopology();
    assert.strictEqual(harness.scope.NumOfRouter, 2);
    assert.strictEqual(harness.scope.graphInfo.nodes.length, 2);
    assert.strictEqual(harness.scope.graphInfo.links.length, 0);
    assert.strictEqual(harness.scope.graphInfo.nodes[0].routerId, '0x01');
    assert.strictEqual(harness.scope.graphInfo.nodes[1].routerId, '0x02');

    // Stale basicInfoLeaderId ('0x01') must not override fresh leaderData/isLeader pointing to '0x02'.
    harness.scope.basicInfo = { rloc16: '0x0400', leaderData: { leaderRouterId: '0x01' } };
    harness.scope.networksDiagInfo = [
        makeDiagEntry('1111111111111111', '0x0400', 1, {
            isLeader: false,
            leaderData: { leaderRouterId: 2 },
        }),
        makeDiagEntry('2222222222222222', '0x0800', 2, {
            isLeader: true,
            leaderData: { leaderRouterId: 2 },
        }),
    ];
    harness.scope.buildTopology();
    assert.strictEqual(harness.scope.graphInfo.nodes[0].role, 'Router', 'Old leader must not remain Leader');
    assert.strictEqual(harness.scope.graphInfo.nodes[1].role, 'Leader', 'New leader must be Leader');

    // Non-router entry first + invalid childIds (NaN, 0, -1, 0x200) must not corrupt router links.
    harness.scope.networksDiagInfo = [
        { extAddress: '9999999999999999', rloc16: '0x0401' },
        makeDiagEntry('1111111111111111', '0x0400', 1, {
            isLeader: true,
            routeData: [
                { routeId: 1, linkQualityIn: 0, linkQualityOut: 0 },
                { routeId: 2, linkQualityIn: 3, linkQualityOut: 3 },
            ],
            childTable: [
                { childId: 0, timeout: 120, mode: {} },
                { childId: NaN, timeout: 120, mode: {} },
                { childId: -1, timeout: 120, mode: {} },
                { childId: 0x200, timeout: 120, mode: {} },
            ],
            routerNeighbors: [
                null,
                { rloc16: 'not-hex', frameErrorRate: 0.9 },
                { rloc16: 0x0800, frameErrorRate: 0.6 },
            ],
        }),
        makeDiagEntry('2222222222222222', '0x0800', 2, {
            routeData: [
                { routeId: 1, linkQualityIn: 3, linkQualityOut: 3 },
                { routeId: 2, linkQualityIn: 0, linkQualityOut: 0 },
            ],
            childTable: [{ childId: 3, timeout: 120, mode: {} }],
            routerNeighbors: 'not-an-array',
        }),
    ];
    harness.d3Mock.clearLinkStrokes();
    harness.scope.buildTopology();
    harness.scope.drawGraph();
    assert(harness.d3Mock.getLinkStrokes().includes('color(0.6)'),
        'Numeric neighbor.rloc16 must match normalized target rloc16 while skipping null/invalid neighbors');
    assert.strictEqual(harness.scope.NumOfRouter, 2);
    assert.strictEqual(harness.scope.graphInfo.nodes.length, 3, '2 routers + 1 valid child');
    const routerLinks = harness.scope.graphInfo.links.filter((l) => l.type === 0);
    const childLinks = harness.scope.graphInfo.links.filter((l) => l.type === 1);
    assert.strictEqual(routerLinks.length, 1);
    assert.strictEqual(routerLinks[0].source.rloc16, '0x0400', 'Router link source must point to router 0');
    assert.strictEqual(routerLinks[0].target.rloc16, '0x0800');
    assert.strictEqual(childLinks.length, 1);
    assert.strictEqual(childLinks[0].source.rloc16, '0x0800');
    assert.strictEqual(childLinks[0].target.rloc16, '0x0803');

    // Also verify uppercase and unprefixed string neighbor.rloc16 match normalized target rloc16.
    for (const neighborRloc of ['0X0800', '0800']) {
        harness.scope.networksDiagInfo[1].routerNeighbors = [{ rloc16: neighborRloc, frameErrorRate: 0.75 }];
        harness.d3Mock.clearLinkStrokes();
        harness.scope.buildTopology();
        harness.scope.drawGraph();
        assert(harness.d3Mock.getLinkStrokes().includes('color(0.75)'),
            `neighbor.rloc16=${neighborRloc} must match normalized target rloc16`);
    }

    // dedupNetworksDiagEntries normalizes rloc16 representations, skips non-hex rloc16,
    // namespaces extAddress vs rloc16, and keeps timestamped entries over untimestamped ones.
    const deduped = harness.scope.dedupNetworksDiagEntries([
        { rloc16: 0, vendorName: 'RouterZeroOld', created: '2026-12-21T04:00:00Z' },
        { rloc16: '0x0000', vendorName: 'RouterZeroNew', created: '2026-12-21T04:01:00Z' },
        { rloc16: 1024, vendorName: 'R1Num', created: '2026-12-21T04:00:00Z' },
        { rloc16: '0400', vendorName: 'R1BareHex', created: '2026-12-21T04:00:30Z' },
        { rloc16: '0X0400', vendorName: 'R1UpperHex', created: '2026-12-21T04:02:00Z' },
        { rloc16: '0x0400', vendorName: 'R1OlderHex', created: '2026-12-21T04:01:00Z' },
        { rloc16: 'not-hex', vendorName: 'InvalidRloc' },
        { extAddress: '0400', vendorName: 'ExtNotCollidingWithRloc' },
        { extAddress: '1111111111111111', vendorName: 'Stamped', created: '2026-12-21T04:00:00Z' },
        { extAddress: '1111111111111111', vendorName: 'Unstamped' },
    ]);
    assert.strictEqual(deduped.length, 4);
    assert(deduped.some((e) => e.vendorName === 'RouterZeroNew'));
    assert(deduped.some((e) => e.vendorName === 'R1UpperHex'));
    assert(deduped.some((e) => e.vendorName === 'ExtNotCollidingWithRloc'));
    assert(deduped.some((e) => e.extAddress === '1111111111111111' && e.vendorName === 'Stamped'));
}

async function testReEntrantRefreshesPanelSwitchDestroyAndDiscoveryFailure() {
    let releaseFirstRefresh;
    const firstRefreshGate = new Promise((resolve) => {
        releaseFirstRefresh = resolve;
    });
    let markFirstDevicesReached;
    const firstDevicesReached = new Promise((resolve) => {
        markFirstDevicesReached = resolve;
    });
    let callNum = 0;

    const harness = createControllerHarness({
        http: {
            get(url) {
                if (url.endsWith('/api/node')) {
                    return { data: { networkName: 'MeshNet', rloc16: '0x0800', leaderData: { leaderRouterId: 2 } } };
                }
                if (url.endsWith('/api/devices')) {
                    callNum += 1;
                    if (callNum === 1) {
                        markFirstDevicesReached();
                        return firstRefreshGate.then(() => ({
                            data: [{ extAddress: '1111111111111111', role: 'router' }],
                        }));
                    }
                    return { data: [{ extAddress: '2222222222222222', role: 'leader' }] };
                }
                if (url.includes('/api/actions/')) {
                    const id = url.split('/api/actions/')[1];
                    return {
                        data: {
                            data: {
                                id,
                                attributes: { status: 'completed' },
                                relationships: { result: { data: { type: 'diagnostics', id: 'd-' + id } } },
                            },
                        },
                    };
                }
                if (url.endsWith('/api/diagnostics/d-act-2')) {
                    return { data: makeDiagEntry('2222222222222222', '0x0800', 2, { isLeader: true }) };
                }
                if (url.endsWith('/api/diagnostics/d-act-1')) {
                    return { data: makeDiagEntry('1111111111111111', '0x0400', 1) };
                }
                throw new Error('Unexpected GET: ' + url);
            },
            post(url, body) {
                const dest = body.data[0].attributes.destination;
                const id = dest === '2222222222222222' ? 'act-2' : 'act-1';
                return { data: { data: [{ id, attributes: { status: 'pending' } }] } };
            },
        },
    });

    const p1 = harness.scope.showTopology();
    await firstDevicesReached;
    const p2 = harness.scope.showTopology();
    await p2;
    releaseFirstRefresh();
    await p1;

    assert.strictEqual(harness.scope.graphisReady, true);
    assert.strictEqual(harness.scope.NumOfRouter, 1);
    assert.strictEqual(harness.scope.graphInfo.nodes[0].extAddress, '2222222222222222', 'Newer refresh must win');

    // Leaving Topology tab cancels an in-flight refresh and stops background diagnostic POSTs.
    let releaseNavGate;
    const navGate = new Promise((resolve) => {
        releaseNavGate = resolve;
    });
    let markNavDevicesReached;
    const navDevicesReached = new Promise((resolve) => {
        markNavDevicesReached = resolve;
    });
    let navPostCount = 0;
    const navHarness = createControllerHarness({
        http: {
            get(url) {
                if (url.endsWith('/api/node')) {
                    return { data: { networkName: 'MeshNet', rloc16: '0x0400', leaderData: { leaderRouterId: 1 } } };
                }
                if (url.endsWith('/api/devices')) {
                    markNavDevicesReached();
                    return navGate.then(() => ({
                        data: [{ extAddress: '1111111111111111', role: 'leader' }],
                    }));
                }
                throw new Error('Unexpected GET: ' + url);
            },
            post() {
                navPostCount += 1;
                return { data: { data: [{ id: 'should-not-run', attributes: { status: 'pending' } }] } };
            },
        },
    });

    const navPromise = navHarness.scope.showTopology();
    await navDevicesReached;
    assert.strictEqual(navHarness.scope.isTopologyLoading, true);
    await navHarness.scope.showPanels(0);
    assert.strictEqual(navHarness.scope.isTopologyLoading, false, 'Switching panels must reset loading flag');
    assert.strictEqual(navHarness.scope.graphisReady, true);
    releaseNavGate();
    await navPromise;
    assert.strictEqual(navPostCount, 0, 'Cancelled refresh must not issue further diagnostic POSTs');

    // $destroy stops active D3 force layout, removes tooltips, and cancels in-flight refreshes.
    harness.destroy();
    assert.strictEqual(harness.d3Mock.getActiveForceCount(), 0, '$destroy must stop active D3 force layout');
    assert.strictEqual(harness.d3Mock.getTooltipCount(), 0, '$destroy must remove tooltip elements');

    // showPanels(6) when updateDeviceCollection fails + partial non-router filtering sets isPartial.
    const panelHarness = createControllerHarness({
        http: {
            get(url) {
                if (url.endsWith('/api/node')) {
                    return { data: { networkName: 'TestNet', rloc16: '0x0400', leaderData: { leaderRouterId: 1 } } };
                }
                if (url.endsWith('/api/devices')) {
                    return {
                        data: [
                            { extAddress: '1111111111111111', role: 'leader' },
                            { extAddress: '2222222222222222', role: '' },
                        ],
                    };
                }
                if (url.includes('/api/actions/')) {
                    const id = url.split('/api/actions/')[1];
                    return {
                        data: {
                            data: {
                                id,
                                attributes: { status: 'completed' },
                                relationships: { result: { data: { type: 'diagnostics', id: 'd-' + id } } },
                            },
                        },
                    };
                }
                if (url.endsWith('/api/diagnostics/d-diag-1')) {
                    return { data: makeDiagEntry('1111111111111111', '0x0400', 1, { isLeader: true }) };
                }
                if (url.endsWith('/api/diagnostics/d-diag-2')) {
                    // Demoted to child -> filtered out by isRouterDiagEntry with 0 per-device failure warnings.
                    return { data: { extAddress: '2222222222222222', rloc16: '0x0401' } };
                }
                throw new Error('Unexpected GET: ' + url);
            },
            post(url, body) {
                if (body.data[0].type === 'updateDeviceCollectionTask') {
                    return Promise.reject({ status: 500, data: { title: 'Internal Server Error' } });
                }
                const id = body.data[0].attributes.destination === '1111111111111111' ? 'diag-1' : 'diag-2';
                return { data: { data: [{ id, attributes: { status: 'pending' } }] } };
            },
        },
    });

    await panelHarness.scope.showPanels(6);
    assert.strictEqual(panelHarness.scope.graphisReady, true);
    assert.strictEqual(panelHarness.scope.NumOfRouter, 1);
    assert.strictEqual(panelHarness.scope.topologyStatus.isPartial, true);
    assert.strictEqual(panelHarness.scope.basicInfo.rloc16, '0x0400');
    assert.strictEqual(panelHarness.scope.basicInfo.leaderData.leaderRouterId, '0x01');
    assert(panelHarness.scope.topologyStatus.warnings.some((w) => w.includes('discovery')));
}

function testLocalStorageTlvPersistenceAndWhitelist() {
    const storageKey = 'otbr.web.topology.tlvSelection';
    const storage = createLocalStorageMock({
        [storageKey]: JSON.stringify({
            vendorName: true,
            vendorModel: true,
            route: false,
            eui: true,
            threadVersion: true,
            eui64: true,
            version: true,
            bogusKey: true,
            extAddress: false,
            rloc16: false,
            mode: 'not-a-boolean',
        }),
    });

    const h1 = createControllerHarness({ localStorage: storage });
    assert.strictEqual(h1.scope.detailList.vendorName.title, true);
    assert.strictEqual(h1.scope.detailList.vendorModel.title, true);
    assert.strictEqual(h1.scope.detailList.route.title, false);
    assert.strictEqual(h1.scope.detailList.eui.title, true);
    assert.strictEqual(h1.scope.detailList.threadVersion.title, true);
    assert.strictEqual(h1.scope.detailList.extAddress.title, true, 'Core extAddress must stay enabled');
    assert.strictEqual(h1.scope.detailList.rloc16.title, true, 'Core rloc16 must stay enabled');
    assert.strictEqual(h1.scope.detailList.mode.title, false, 'Non-boolean saved value must be ignored');
    assert.strictEqual('eui64' in h1.scope.detailList, false, 'Stale eui64 key must be ignored');
    assert.strictEqual('version' in h1.scope.detailList, false, 'Stale version key must be ignored');
    assert.strictEqual('bogusKey' in h1.scope.detailList, false, 'Unknown key must be ignored');

    h1.scope.detailList.eui64 = { title: true, content: false };
    h1.scope.detailList.connectivity.title = true;
    h1.scope.updateRequestBody();
    const types = h1.scope.RequestBody.data[0].attributes.types;
    assert(types.includes('vendorName'));
    assert(types.includes('eui'));
    assert(types.includes('threadVersion'));
    assert(types.includes('connectivity'));
    assert(!types.includes('route'));
    assert(!types.includes('eui64'), 'Invalid key eui64 must never be sent');
    assert(!types.includes('version'), 'Invalid key version must never be sent');

    h1.scope.saveTlvSelection();
    const h2 = createControllerHarness({ localStorage: storage });
    assert.strictEqual(h2.scope.detailList.connectivity.title, true, 'Saved selection must persist across reload');
    assert.strictEqual(h2.scope.detailList.route.title, false);

    const corruptStorage = createLocalStorageMock({ [storageKey]: '{invalid json' });
    const h3 = createControllerHarness({ localStorage: corruptStorage });
    assert.strictEqual(h3.scope.detailList.route.title, true);

    const throwingStorage = {
        getItem() { throw new Error('SecurityError'); },
        setItem() { throw new Error('QuotaExceededError'); },
    };
    const h4 = createControllerHarness({ localStorage: throwingStorage });
    h4.scope.saveTlvSelection();
    assert.strictEqual(h4.scope.detailList.route.title, true);
}

function testIndexHtmlCheckboxBindingsMatchAppJsAndRestBackend() {
    const html = fs.readFileSync(INDEX_HTML_PATH, 'utf8');
    const namesHpp = fs.readFileSync(NAMES_HPP_PATH, 'utf8');
    const diagTypesHpp = fs.readFileSync(DIAG_TYPES_HPP_PATH, 'utf8');

    const macroValues = new Map();
    const defineRe = /^#define\s+(KEY_[A-Z0-9_]+)\s+"([^"]+)"/gm;
    let match;
    while ((match = defineRe.exec(namesHpp)) !== null) {
        macroValues.set(match[1], match[2]);
    }

    const backendDiagKeys = new Set();
    const tableMatch = diagTypesHpp.match(/kTypeInfos\[kTypeListSize\]\s*=\s*\{([\s\S]*?)\};/);
    assert(tableMatch, 'Failed to locate DiagnosticTypes::kTypeInfos');
    const keyRefRe = /\{(KEY_[A-Z0-9_]+),/g;
    while ((match = keyRefRe.exec(tableMatch[1])) !== null) {
        const keyName = macroValues.get(match[1]);
        assert(keyName, 'Missing macro definition in names.hpp for ' + match[1]);
        backendDiagKeys.add(keyName);
    }

    const htmlKeys = [];
    const checkboxRe = /ng-model="detailList\.([A-Za-z0-9_]+)\.title"/g;
    while ((match = checkboxRe.exec(html)) !== null) {
        htmlKeys.push(match[1]);
    }

    assert(htmlKeys.length > 0, 'Expected TLV checkboxes in index.html');
    assert(!htmlKeys.includes('eui64'), 'index.html must not bind stale eui64 key');
    assert(!htmlKeys.includes('version'), 'index.html must not bind stale version key');
    assert(htmlKeys.includes('eui'), 'index.html must bind eui key');
    assert(htmlKeys.includes('threadVersion'), 'index.html must bind threadVersion key');

    const harness = createControllerHarness();
    const detailListKeys = Object.keys(harness.scope.detailList);

    for (const key of htmlKeys) {
        assert(key in harness.scope.detailList, `index.html checkbox key '${key}' missing from $scope.detailList`);
        assert(backendDiagKeys.has(key), `index.html checkbox key '${key}' not accepted by backend DiagnosticTypes`);
    }

    for (const key of detailListKeys) {
        assert(backendDiagKeys.has(key), `$scope.detailList key '${key}' not accepted by backend DiagnosticTypes`);
    }
}

let allTestsCompleted = false;

process.on('beforeExit', () => {
    if (!allTestsCompleted) {
        console.error('FAIL: test runner exited before all tests completed (unresolved promise)');
        process.exit(1);
    }
});

async function main() {
    const tests = [
        ['partial diagnostics (stopped + failed) then reload', testPartialDiagnosticsStoppedAndFailedThenReload],
        ['unbounded poll protection (pending + active)', testUnboundedPollProtectionPendingAndActive],
        ['HTTP/network failures preserve stale graph', testHttpAndNetworkFailuresPreserveStaleGraph],
        ['missing result relationship fallback uses JSON:API timestamps', testMissingResultRelationshipFallbackUsesJsonApiTimestamps],
        ['partial/custom TLV buildTopology, leader transition & dataInit', testPartialAndCustomTlvBuildTopologyLeaderTransitionAndDataInit],
        ['re-entrant refreshes, panel switch, $destroy & discovery failure', testReEntrantRefreshesPanelSwitchDestroyAndDiscoveryFailure],
        ['localStorage TLV persistence & whitelist', testLocalStorageTlvPersistenceAndWhitelist],
        ['index.html checkbox bindings match app.js & REST DiagnosticTypes', testIndexHtmlCheckboxBindingsMatchAppJsAndRestBackend],
    ];

    for (const [name, fn] of tests) {
        await fn();
        console.log('PASS:', name);
    }
    allTestsCompleted = true;
}

main().catch((err) => {
    console.error(err);
    process.exit(1);
});
