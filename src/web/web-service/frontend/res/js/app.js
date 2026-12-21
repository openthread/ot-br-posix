/*
 *    Copyright (c) 2017, The OpenThread Authors.
 *    All rights reserved.
 *
 *    Redistribution and use in source and binary forms, with or without
 *    modification, are permitted provided that the following conditions are met:
 *    1. Redistributions of source code must retain the above copyright
 *       notice, this list of conditions and the following disclaimer.
 *    2. Redistributions in binary form must reproduce the above copyright
 *       notice, this list of conditions and the following disclaimer in the
 *       documentation and/or other materials provided with the distribution.
 *    3. Neither the name of the copyright holder nor the
 *       names of its contributors may be used to endorse or promote products
 *       derived from this software without specific prior written permission.
 *
 *    THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 *    AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 *    IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 *    ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 *    LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 *    CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 *    SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 *    INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 *    CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 *    ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 *    POSSIBILITY OF SUCH DAMAGE.
 */

(function() {
    angular
        .module('StarterApp', ['ngMaterial', 'ngMessages'])
        .controller('AppCtrl', AppCtrl)
        .service('sharedProperties', function() {
            var index = 0;
            var networkInfo;

            return {
                getIndex: function() {
                    return index;
                },
                setIndex: function(value) {
                    index = value;
                },
                getNetworkInfo: function() {
                    return networkInfo;
                },
                setNetworkInfo: function(value) {
                    networkInfo = value;
                },
            };
        });

    function AppCtrl($scope, $http, $mdDialog, $interval, sharedProperties) {
        $scope.menu = [{
                title: 'Home',
                icon: 'home',
                show: true,
            },
            {
                title: 'Join',
                icon: 'add_circle_outline',
                show: false,
            },
            {
                title: 'Form',
                icon: 'open_in_new',
                show: false,
            },
            {
                title: 'Status',
                icon: 'info_outline',
                show: false,
            },
            {
                title: 'Settings',
                icon: 'settings',
                show: false,
            },
            {
                title: 'Commission',
                icon: 'add_circle_outline',
                show: false,
            },
            {
                title: 'Topology',
                icon: 'add_circle_outline',
                show: false,
            },
            {
                title: 'ePSKc',
                icon: 'vpn_key',
                show: false,
            },

        ];

        $scope.thread = {
            networkName: 'OpenThreadDemo',
            extPanId: '1111111122222222',
            panId: '0x1234',
            passphrase: 'j01Nme',
            networkKey: '00112233445566778899aabbccddeeff',
            channel: 15,
            prefix: 'fd11:22::',
            defaultRoute: true,
        };

        $scope.setting = {
            prefix: 'fd11:22::',
            defaultRoute: true,
        };

        $scope.headerTitle = 'Home';
        $scope.status = [];

        $scope.epskc = {
            enabled: false,
            state: 'unknown',
            active: false,
            tap: '',
            port: null,
            lifetimeMinutes: null,
        };
        $scope.isEpskcBusy = false;

        // Polls epskc_status while the ePSKc panel is visible, so the UI reflects a session
        // that times out or gets accepted/stopped on the device without any local user action.
        var epskcStatusPoll = null;
        var startEpskcStatusPoll = function() {
            if (epskcStatusPoll) {
                return;
            }
            epskcStatusPoll = $interval(function() {
                $scope.refreshEpskcStatus(/* suppressAlert */ true);
            }, 4000);
        };
        var stopEpskcStatusPoll = function() {
            if (!epskcStatusPoll) {
                return;
            }
            $interval.cancel(epskcStatusPoll);
            epskcStatusPoll = null;
        };
        $scope.$on('$destroy', stopEpskcStatusPoll);

        $scope.isLoading = false;

        $scope.showScanAlert = function(ev) {
            $mdDialog.show(
                $mdDialog.alert()
                .parent(angular.element(document.querySelector('#popupContainer')))
                .clickOutsideToClose(true)
                .title('Information')
                .textContent('There is no available Thread network currently, please \
                             wait a moment and retry it.')
                .ariaLabel('Alert Dialog Demo')
                .ok('Okay')
            );
        };
        $scope.showPanels = async function(index) {
            $scope.headerTitle = $scope.menu[index].title;
            for (var i = 0; i < $scope.menu.length; i++) {
                $scope.menu[i].show = false;
            }
            $scope.menu[index].show = true;
            if (index == 1) {
                $scope.isLoading = true;
                $http.get('available_network').then(function(response) {
                    $scope.isLoading = false;
                    if (response.data.error == 0) {
                        $scope.networksInfo = response.data.result;
                    } else {
                        $scope.showScanAlert(event);
                    }
                });
            }
            if (index == 3) {
                $http.get('get_properties').then(function(response) {
                    console.log(response);
                    if (response.data.error == 0) {
                        var statusJson = response.data.result;
                        $scope.status = [];
                        for (var i = 0; i < Object.keys(statusJson).length; i++) {
                            $scope.status.push({
                                name: Object.keys(statusJson)[i],
                                value: statusJson[Object.keys(statusJson)[i]],
                                icon: 'res/img/icon-info.png',
                            });
                        }
                    }
                });
            }
            if (index == 7) {
                $scope.refreshEpskcStatus();
                startEpskcStatusPoll();
            } else {
                stopEpskcStatusPoll();
            }
            if (index == 6) {
                await $scope.showTopology({ discover: true });
            } else if ($scope.isTopologyLoading) {
                topologyRefreshToken += 1;
                $scope.isTopologyLoading = false;
                $scope.graphisReady = true;
                $scope.$applyAsync();
            }
        };

        $scope.showJoinDialog = function(ev, index, item) {
            sharedProperties.setIndex(index);
            sharedProperties.setNetworkInfo(item);
            $scope.index = index;
            $mdDialog.show({
                controller: DialogController,
                templateUrl: 'join.dialog.html',
                parent: angular.element(document.body),
                targetEvent: ev,
                clickOutsideToClose: true,
                fullscreen: $scope.customFullscreen,
            });
        };

        function DialogController($scope, $mdDialog, $http, $interval, sharedProperties) {
            var index = sharedProperties.getIndex();
            $scope.isDisplay = false;
            $scope.thread = {
                networkKey: '00112233445566778899aabbccddeeff',
                prefix: 'fd11:22::',
                defaultRoute: true,
            };

            $scope.showAlert = function(ev, message) {
                $mdDialog.show(
                    $mdDialog.alert()
                    .parent(angular.element(document.querySelector('#popupContainer')))
                    .clickOutsideToClose(true)
                    .title('Information')
                    .textContent(message)
                    .ariaLabel('Alert Dialog Demo')
                    .ok('Okay')
                    .targetEvent(ev)
                );
            };

            $scope.showQRAlert = function(ev, message) {
                $mdDialog.show(
                    $mdDialog.alert()
                    .parent(angular.element(document.querySelector('#popupContainer')))
                    .clickOutsideToClose(true)
                    .title('Information')
                    .textContent(message)
                    .ariaLabel('Alert Dialog Demo')
                    .ok('Okay')
                    .targetEvent(ev)
                    .multiple(true)
                );
            };

            $scope.showQRCode = function(ev, image) {
              $mdDialog.show({
                targetEvent: ev,
                parent: angular.element(document.querySelector('#popupContainer')),
                  template:
                    '<md-dialog>' +
                    '  <md-dialog-content>' +
                    '  <h6 style="margin: 10px 10px 10px 10px; "><b>Open your OT Commissioner Android App to scan the Connect QR Code</b></h6>' +
                    '  <div layout="row">' +
                    '  <img ng-src="' + image + '" alt="qr code" style="display: block; margin-left: auto; margin-right: auto; width:40%"></img>' +
                    '  </div>' +
                    '  <md-dialog-actions>' +
                    '    <md-button ng-click="closeDialog()" class="md-primary">' +
                    '      Close' +
                    '    </md-button>' +
                    '  </md-dialog-actions>' +
                    '</md-dialog>',
                   controller: function DialogController($scope, $mdDialog) {
                    $scope.closeDialog = function() {
                    $mdDialog.hide();
                    }
                },
                    multiple: true
             });
            };

            $scope.join = function(valid) {
                if (!valid)
                {
                    return;
                }

                if ($scope.thread.defaultRoute == null) {
                    $scope.thread.defaultRoute = false;
                };
                $scope.isDisplay = true;
                var data = {
                    credentialType: $scope.thread.credentialType,
                    networkKey: $scope.thread.networkKey,
                    pskd: $scope.thread.pskd,
                    prefix: $scope.thread.prefix,
                    defaultRoute: $scope.thread.defaultRoute,
                    index: index,
                };
                var httpRequest = $http({
                    method: 'POST',
                    url: 'join_network',
                    data: data,
                });

                httpRequest.then(function successCallback(response) {
                    $scope.res = response.data.result;
                    if (response.data.result == 'successful') {
                        $mdDialog.hide();
                    }
                    $scope.isDisplay = false;
                    $scope.showAlert(event, "Join operation is " + response.data.result + ". " + response.data.message);
                });
            };

            $scope.cancel = function() {
                $mdDialog.cancel();
            };

            $scope.qrcode = function() {
                $scope.isLoading = false;
                $http.get('get_qrcode').then(function(response) {
                    console.log(response);
                    $scope.res = response.data.result;
                    if (response.data.result == 'successful') {
                        try {
                            var qrData = "v=1&&eui=" + response.data.eui64 + "&&cc=" + $scope.thread.pskd;
                            var qr = qrcode(0, 'L');
                            qr.addData(qrData);
                            qr.make();
                            var image = qr.createDataURL(10, 2);
                            $scope.showQRCode(event, image);
                        } catch (err) {
                            console.error("QR Generation failed:", err);
                            $scope.showQRAlert(event, "sorry, can not generate the QR code.");
                        }
                    } else {
                        $scope.showQRAlert(event, "sorry, server returned an error.");
                    }
                    $scope.isDisplay = true;       
                    
                });
            };
        };


        $scope.showConfirm = function(ev, valid) {
            if (!valid)
            {
                return;
            }

            var confirm = $mdDialog.confirm()
                .title('Are you sure you want to Form the Thread Network?')
                .textContent('')
                .targetEvent(ev)
                .ok('Okay')
                .cancel('Cancel');

            $mdDialog.show(confirm).then(function() {
                if ($scope.thread.defaultRoute == null) {
                    $scope.thread.defaultRoute = false;
                };
                var data = {
                    networkKey: $scope.thread.networkKey,
                    prefix: $scope.thread.prefix,
                    defaultRoute: $scope.thread.defaultRoute,
                    extPanId: $scope.thread.extPanId,
                    panId: $scope.thread.panId,
                    passphrase: $scope.thread.passphrase,
                    channel: $scope.thread.channel,
                    networkName: $scope.thread.networkName,
                };
                $scope.isForming = true;
                var httpRequest = $http({
                    method: 'POST',
                    url: 'form_network',
                    data: data,
                });

                httpRequest.then(function successCallback(response) {
                    $scope.res = response.data.result;
                    if (response.data.result == 'successful') {
                        $mdDialog.hide();
                    }
                    $scope.isForming = false;
                    $scope.showAlert(event, 'FORM', response.data.result);
                });
            }, function() {
                $mdDialog.cancel();
            });
        };

        $scope.showAlert = function(ev, operation, result) {
            $mdDialog.show(
                $mdDialog.alert()
                .parent(angular.element(document.querySelector('#popupContainer')))
                .clickOutsideToClose(true)
                .title('Information')
                .textContent(operation + ' operation is ' + result)
                .ariaLabel('Alert Dialog Demo')
                .ok('Okay')
                .targetEvent(ev)
            );
        };

        $scope.showAddConfirm = function(ev) {
            var confirm = $mdDialog.confirm()
                .title('Are you sure you want to Add this On-Mesh Prefix?')
                .textContent('')
                .targetEvent(ev)
                .ok('Okay')
                .cancel('Cancel');

            $mdDialog.show(confirm).then(function() {
                if ($scope.setting.defaultRoute == null) {
                    $scope.setting.defaultRoute = false;
                };
                var data = {
                    prefix: $scope.setting.prefix,
                    defaultRoute: $scope.setting.defaultRoute,
                };
                var httpRequest = $http({
                    method: 'POST',
                    url: 'add_prefix',
                    data: data,
                });

                httpRequest.then(function successCallback(response) {
                    $scope.showAlert(event, 'Add', response.data.result);
                });
            }, function() {
                $mdDialog.cancel();
            });
        };

        $scope.showDeleteConfirm = function(ev) {
            var confirm = $mdDialog.confirm()
                .title('Are you sure you want to Delete this On-Mesh Prefix?')
                .textContent('')
                .targetEvent(ev)
                .ok('Okay')
                .cancel('Cancel');

            $mdDialog.show(confirm).then(function() {
                var data = {
                    prefix: $scope.setting.prefix,
                };
                var httpRequest = $http({
                    method: 'POST',
                    url: 'delete_prefix',
                    data: data,
                });

                httpRequest.then(function successCallback(response) {
                    $scope.showAlert(event, 'Delete', response.data.result);
                });
            }, function() {
                $mdDialog.cancel();
            });
        };

        $scope.startCommission = function(ev) {
            var data = {
                pskd: $scope.commission.pskd,
                passphrase: $scope.commission.passphrase,
            };
            var httpRequest = $http({
                method: 'POST',
                url: 'commission',
                data: data,
            });
            
            ev.target.disabled = true;
            
            httpRequest.then(function successCallback(response) {
                if (response.data.error == 0) {
                    $scope.showAlert(event, 'Commission', 'success');
                } else {
                    $scope.showAlert(event, 'Commission', 'failed');
                }
                ev.target.disabled = false;
            });
        };

        // When called from the background status poll, pass suppressAlert=true so a transient
        // failure (daemon not running/uninitialized/busy) doesn't pop a modal every 4 seconds.
        $scope.refreshEpskcStatus = function(suppressAlert) {
            $http.get('epskc_status').then(function(response) {
                if (response.data.error == 0) {
                    $scope.epskc.enabled = response.data.enabled;
                    $scope.epskc.state = response.data.state;
                    $scope.epskc.active = response.data.active;
                    $scope.epskc.port = response.data.port;
                    if (!response.data.active) {
                        $scope.epskc.tap = '';
                    }
                } else if (!suppressAlert) {
                    $scope.showAlert(null, 'ePSKc Status', 'failed');
                }
            }, function() {
                if (!suppressAlert) {
                    $scope.showAlert(null, 'ePSKc Status', 'failed');
                }
            });
        };

        $scope.toggleEpskcEnabled = function() {
            var data = {
                enabled: $scope.epskc.enabled,
            };
            $http({
                method: 'POST',
                url: 'epskc_enabled',
                data: data,
            }).then(function(response) {
                if (response.data.error != 0) {
                    $scope.epskc.enabled = !$scope.epskc.enabled; // revert the switch on failure
                    $scope.showAlert(null, 'ePSKc', 'failed');
                }
                $scope.refreshEpskcStatus();
            }, function() {
                $scope.epskc.enabled = !$scope.epskc.enabled; // revert the switch on failure
                $scope.showAlert(null, 'ePSKc', 'failed');
            });
        };

        $scope.activateEpskc = function(ev) {
            var data = {};
            if ($scope.epskc.lifetimeMinutes) {
                data.lifetime = $scope.epskc.lifetimeMinutes * 60 * 1000;
            }
            $scope.isEpskcBusy = true;
            $http({
                method: 'POST',
                url: 'epskc_activate',
                data: data,
            }).then(function(response) {
                if (response.data.error == 0) {
                    $scope.epskc.tap = response.data.tap;
                    $scope.epskc.port = response.data.port;
                    $scope.showAlert(ev, 'Activate ePSKc', 'success');
                } else {
                    $scope.showAlert(ev, 'Activate ePSKc', 'failed');
                }
                $scope.refreshEpskcStatus();
            }, function() {
                $scope.showAlert(ev, 'Activate ePSKc', 'failed');
            }).finally(function() {
                $scope.isEpskcBusy = false;
            });
        };

        $scope.deactivateEpskc = function(ev) {
            $scope.isEpskcBusy = true;
            $http({
                method: 'POST',
                url: 'epskc_deactivate',
                data: {},
            }).then(function(response) {
                $scope.epskc.tap = '';
                if (response.data.error != 0) {
                    $scope.showAlert(ev, 'Deactivate ePSKc', 'failed');
                }
                $scope.refreshEpskcStatus();
            }, function() {
                $scope.showAlert(ev, 'Deactivate ePSKc', 'failed');
            }).finally(function() {
                $scope.isEpskcBusy = false;
            });
        };

        $scope.selectEpskcTap = function(ev) {
            ev.target.select();
        };

        $scope.restServerPort = '8081';
        var formatRestAddr = function(host, port) {
            // Remove existing IPv6 brackets if present
            var normalizedHost = host.replace(/^\[(.*)\]$/, '$1');
            
            var formattedHost = (normalizedHost.indexOf(':') > -1) ? '[' + normalizedHost + ']' : normalizedHost;

            // When using HTTPS and the target API host matches the Web UI host, use the web UI host (including port if present)
            if (window.location.protocol === 'https:' && normalizedHost === window.location.hostname.replace(/^\[(.*)\]$/, '$1')) {
                return window.location.host;
            }
            return formattedHost + ':' + port;
        };
        $scope.ipAddr = formatRestAddr(window.location.hostname, $scope.restServerPort);

        $http.get('get_rest_api_info').then(function(response) {
            if (response.data.error == 0) {
                $scope.restServerPort = response.data.port;
                var host = response.data.host;
                var targetHost = (host && host !== '127.0.0.1' && host !== 'localhost' && host !== '0.0.0.0' && host !== '::1' && host !== '::') ? host : window.location.hostname;
                $scope.ipAddr = formatRestAddr(targetHost, $scope.restServerPort);
            }
        });

        var TOPOLOGY_TLV_STORAGE_KEY = 'otbr.web.topology.tlvSelection';
        var TOPOLOGY_TLV_CHECKBOX_KEYS = [
            'mode',
            'connectivity',
            'route',
            'leaderData',
            'networkData',
            'ipv6Addresses',
            'macCounters',
            'batteryLevel',
            'supplyVoltage',
            'childTable',
            'channelPages',
            'maxChildTimeout',
            'lDevIdSubject',
            'iDevIdCert',
            'eui',
            'threadVersion',
            'vendorName',
            'vendorModel',
            'vendorSwVersion',
            'threadStackVersion',
            'children',
            'childIpv6Addresses',
            'routerNeighbors',
            'mleCounters'
        ];
        var TOPOLOGY_ALLOWED_REQUEST_TLVS = new Set(['extAddress', 'rloc16', 'timeout'].concat(TOPOLOGY_TLV_CHECKBOX_KEYS));
        var ACTION_POLL_INTERVAL_MS = 500;
        var ACTION_POLL_GRACE_MS = 5000;
        var ACTION_DISCOVERY_INITIAL_DELAY_MS = 200;
        var ACTION_DIAG_INITIAL_DELAY_MS = 100;
        var ACTION_HTTP_TIMEOUT_MS = 10000;
        var topologyRefreshToken = 0;
        var topologyForce = null;

        var stopTopologyForce = function() {
            if (topologyForce && typeof topologyForce.stop === 'function') {
                topologyForce.stop();
            }
            topologyForce = null;
        };

        $scope.$on('$destroy', function() {
            topologyRefreshToken += 1;
            stopTopologyForce();
            if (typeof d3 !== 'undefined') {
                d3.select('body').selectAll('.tooltip').remove();
            }
        });

        var formatHttpError = function(error) {
            if (!error) {
                return 'unknown error';
            }
            if (typeof error === 'string') {
                return error;
            }
            if (typeof error.status === 'number') {
                if (error.status <= 0) {
                    return 'network error';
                }
                var detail = error.data && (error.data.detail || error.data.title);
                return detail ? ('HTTP ' + error.status + ' (' + detail + ')') : ('HTTP ' + error.status);
            }
            if (error.message) {
                return error.message;
            }
            return 'request failed';
        };

        var isRouterDiagEntry = function(diagOfNode) {
            if (!diagOfNode || typeof diagOfNode !== 'object') {
                return false;
            }
            if (diagOfNode.routerId !== undefined && diagOfNode.routerId !== null && diagOfNode.routerId !== '') {
                return true;
            }
            if (diagOfNode.rloc16 !== undefined && diagOfNode.rloc16 !== null) {
                var rlocNum = (typeof diagOfNode.rloc16 === 'number')
                    ? diagOfNode.rloc16
                    : parseInt(diagOfNode.rloc16, 16);
                if (!Number.isNaN(rlocNum) && (rlocNum & 0x1ff) === 0) {
                    return true;
                }
            }
            return false;
        };

        // Basic information line
        $scope.basicInfo = {
            'networkName' : 'Unknown',
            'leaderData'  :{'leaderRouterId' : 'Unknown'}
        };
        // Num of router calculated by diagnostic
        $scope.NumOfRouter = 'Unknown';

        // Diagnostic information for detailed display
        $scope.nodeDetailInfo = 'Unknown';
        // For response of Diagnostic
        $scope.networksDiagInfo = [];
        $scope.deviceList = '';
        $scope.graphisReady = false;
        $scope.isTopologyLoading = false;
        $scope.hasTopologyGraph = false;
        $scope.topologyStatus = {
            summary: '',
            isStale: false,
            isPartial: false,
            hasError: false,
            warnings: []
        };
        $scope.detailList = {
            'extAddress': { 'title': true, 'content': true },
            'rloc16': { 'title': true, 'content': true },
            'ipv6Addresses': { 'title': false, 'content': false },
            'routerNeighbors': { 'title': true, 'content': false },
            'route': { 'title': true, 'content': false },
            'leaderData': { 'title': false, 'content': false },
            'networkData': { 'title': false, 'content': true },
            'macCounters': { 'title': false, 'content': false },
            'childTable': { 'title': true, 'content': false },
            'channelPages': { 'title': false, 'content': false },
            'mode': { 'title': false, 'content': false },
            'timeout': { 'title': false, 'content': false },
            'connectivity': { 'title': false, 'content': false },
            'batteryLevel': { 'title': false, 'content': false },
            'supplyVoltage': { 'title': false, 'content': false },
            'maxChildTimeout': { 'title': false, 'content': false },
            'lDevIdSubject': { 'title': false, 'content': false },
            'iDevIdCert': { 'title': false, 'content': false },
            'eui': { 'title': false, 'content': false },
            'threadVersion': { 'title': false, 'content': false },
            'vendorName': { 'title': false, 'content': false },
            'vendorModel': { 'title': false, 'content': false },
            'vendorSwVersion': { 'title': false, 'content': false },
            'threadStackVersion': { 'title': false, 'content': false },
            'children': { 'title': false, 'content': false },
            'childIpv6Addresses': { 'title': false, 'content': false },
            'mleCounters': { 'title': false, 'content': false }
        };

        $scope.loadTlvSelection = function() {
            try {
                if (typeof window === 'undefined' || !window.localStorage) {
                    return;
                }
                var raw = window.localStorage.getItem(TOPOLOGY_TLV_STORAGE_KEY);
                if (!raw) {
                    return;
                }
                var saved = JSON.parse(raw);
                if (!saved || typeof saved !== 'object' || Array.isArray(saved)) {
                    return;
                }
                TOPOLOGY_TLV_CHECKBOX_KEYS.forEach(function(key) {
                    if (Object.prototype.hasOwnProperty.call(saved, key) &&
                        typeof saved[key] === 'boolean' &&
                        $scope.detailList[key]) {
                        $scope.detailList[key].title = saved[key];
                    }
                });
            } catch (error) {
                console.warn(`Failed to load TLV selection from localStorage: ${formatHttpError(error)}`);
            }
        };

        $scope.saveTlvSelection = function() {
            try {
                if (typeof window === 'undefined' || !window.localStorage) {
                    return;
                }
                var selection = {};
                TOPOLOGY_TLV_CHECKBOX_KEYS.forEach(function(key) {
                    if ($scope.detailList[key]) {
                        selection[key] = Boolean($scope.detailList[key].title);
                    }
                });
                window.localStorage.setItem(TOPOLOGY_TLV_STORAGE_KEY, JSON.stringify(selection));
            } catch (error) {
                console.warn(`Failed to save TLV selection to localStorage: ${formatHttpError(error)}`);
            }
        };

        $scope.loadTlvSelection();

        $scope.graphInfo = {
            'nodes': [],
            'links': []
        };

        $scope.dataInit = async function() {
            try {
                const response = await $http.get(window.location.protocol + '//' + $scope.ipAddr + '/api/node', {
                    headers: {
                        'Accept': 'application/json'
                    },
                    timeout: ACTION_HTTP_TIMEOUT_MS
                });
                const data = response?.data;
                if (!data || typeof data !== 'object') {
                    return;
                }
                const basicInfo = angular.copy(data);
                if (basicInfo.rloc16 !== undefined && basicInfo.rloc16 !== null) {
                    const rlocHex = $scope.intToHexString(basicInfo.rloc16, 4);
                    if (rlocHex) {
                        basicInfo.rloc16 = '0x' + rlocHex;
                    }
                }
                if (basicInfo.leaderData &&
                    basicInfo.leaderData.leaderRouterId !== undefined &&
                    basicInfo.leaderData.leaderRouterId !== null) {
                    const leaderHex = $scope.intToHexString(basicInfo.leaderData.leaderRouterId, 2);
                    if (leaderHex) {
                        basicInfo.leaderData.leaderRouterId = '0x' + leaderHex;
                    }
                }
                $scope.basicInfo = basicInfo;
            } catch (error) {
                console.warn(`Failed getting api/node: ${formatHttpError(error)}.`);
            }
        };
        $scope.isObject = function(obj) {
            return !!obj && obj.constructor === Object;
        };
        $scope.isArray = function(arr) {
            return !!arr && arr.constructor === Array;
        };

        $scope.clickList = function(key) {
            $scope.detailList[key]['content'] = !$scope.detailList[key]['content'];
        };

        $scope.intToHexString = function(num, len) {
            if (num === undefined || num === null) {
                return '';
            }

            var value = '';
            if (typeof num === 'string') {
                var trimmed = num.trim();
                if (/^0x[0-9a-f]+$/i.test(trimmed)) {
                    value = trimmed.slice(2).toLowerCase().replace(/^0+(?=.)/, '');
                } else if (/^[0-9a-f]+$/i.test(trimmed)) {
                    value = trimmed.toLowerCase().replace(/^0+(?=.)/, '');
                } else {
                    return '';
                }
            } else if (typeof num === 'number') {
                if (!Number.isFinite(num) || num < 0) {
                    return '';
                }
                value = Math.trunc(num).toString(16);
            } else {
                return '';
            }

            var targetLen = (typeof len === 'number' && len > 0) ? len : 0;
            return value.padStart(targetLen, '0');
        };

        // Body for POST request to /actions endpoint for network discovery assuming to expect 16 devices
        $scope.RequestBodyUpdateDeviceCollectionDefault = {
            "data": [
                {
                "type": "updateDeviceCollectionTask",
                "attributes": {
                    "maxAge": 30,
                    "maxRetries": 5,
                    "deviceCount": 16,
                    "timeout": 15
                    }
                }
            ]
        };

        // Body for POST request to /actions endpoint with given deviceCount
        // deviceCount does not limit the items in device collection but may stop discovery before exceeding retries or timeout
        $scope.createRequestBodyUpdateDeviceCollection = function(deviceCount) {
            var Body = angular.copy($scope.RequestBodyUpdateDeviceCollectionDefault);
            Body.data[0].attributes.deviceCount = deviceCount;
            return Body;
        };

        // Body for POST request to /actions endpoint with default TLVs
        $scope.RequestBodyDefault = {
            "data": [
                {
                "type": "getNetworkDiagnosticTask",
                "attributes": {
                    "destination": null,
                    "types": [],
                    "timeout": 10
                    }
                }
            ]
        };

        // Body for POST request to /actions endpoint for fetching device diagnostic
        $scope.RequestBody = {};

        // Returns request body for given destination
        $scope.createRequestBody = function(destination) {
            var Body = angular.copy($scope.RequestBody);
            Body.data[0].attributes.destination = destination;
            return Body;
        };

        // Add TLV to request body
        $scope.updateRequestBody = function() {
            $scope.RequestBody = angular.copy($scope.RequestBodyDefault);

            Object.keys($scope.detailList).forEach(function(key) {
                if (TOPOLOGY_ALLOWED_REQUEST_TLVS.has(key) && $scope.detailList[key]?.title === true) {
                    $scope.RequestBody.data[0].attributes.types.push(key);
                }
            });
        };

        // Sleep for given time
        $scope.sleep = async function(ms) {
            return new Promise(resolve => setTimeout(resolve, ms));
        };

        $scope.getAction = async function(actionId) {
            if (!actionId) {
                return { status: null, resultIds: [], error: 'missing action id' };
            }

            try {
                const response = await $http.get(
                    window.location.protocol + '//' + $scope.ipAddr + '/api/actions/' + encodeURIComponent(actionId),
                    {
                        headers: {
                            'Accept': 'application/vnd.api+json'
                        },
                        timeout: ACTION_HTTP_TIMEOUT_MS
                    }
                );
                const item = response?.data?.data;
                const status = item?.attributes?.status;
                const relData = item?.relationships?.result?.data;
                const resultIds = [];
                if (Array.isArray(relData)) {
                    relData.forEach(function(entry) {
                        if (entry && entry.id) {
                            resultIds.push(entry.id);
                        }
                    });
                } else if (relData && relData.id) {
                    resultIds.push(relData.id);
                }
                return { status: status, resultIds: resultIds, error: null };
            } catch (error) {
                const detail = formatHttpError(error);
                console.warn(`Failed to get action status for id ${actionId}: ${detail}`);
                return { status: null, resultIds: [], error: detail };
            }
        };

        // GET request to check action status
        $scope.getActionStatus = async function(action_id) {
            const action = await $scope.getAction(action_id);
            return action.status;
        };

        var pollAction = async function(actionId, timeoutSec, isCancelled) {
            if (!actionId) {
                return { status: 'error', resultIds: [], error: 'missing action id' };
            }

            const timeoutMs = (typeof timeoutSec === 'number' && timeoutSec > 0 ? timeoutSec : 10) * 1000;
            const maxDurationMs = timeoutMs + ACTION_POLL_GRACE_MS;
            const maxPolls = Math.max(1, Math.ceil(maxDurationMs / ACTION_POLL_INTERVAL_MS)) + 1;
            const deadline = Date.now() + maxDurationMs;

            for (let poll = 0; poll < maxPolls; poll++) {
                if (isCancelled && isCancelled()) {
                    return { status: 'cancelled', resultIds: [], error: null };
                }

                const action = await $scope.getAction(actionId);
                if (isCancelled && isCancelled()) {
                    return { status: 'cancelled', resultIds: [], error: null };
                }

                if (action.error) {
                    return { status: 'http_error', resultIds: [], error: action.error };
                }

                switch (action.status) {
                    case 'completed':
                        return { status: 'completed', resultIds: action.resultIds, error: null };
                    case 'stopped':
                        return { status: 'stopped', resultIds: [], error: 'action stopped' };
                    case 'failed':
                        return { status: 'failed', resultIds: [], error: 'action failed' };
                    case 'pending':
                    case 'active':
                        if (poll + 1 >= maxPolls || Date.now() >= deadline) {
                            return { status: 'timeout', resultIds: [], error: 'timed out while ' + action.status };
                        }
                        await $scope.sleep(ACTION_POLL_INTERVAL_MS);
                        break;
                    default:
                        return { status: 'error', resultIds: [], error: 'unexpected status: ' + String(action.status) };
                }
            }

            return { status: 'timeout', resultIds: [], error: 'polling timed out' };
        };

        // POST action to update device collection and poll until terminal state or deadline
        $scope.updateDeviceCollection = async function(deviceCount = 16, isCancelled = null) {
            const maxAttempts = 2;
            const discoveryTimeoutSec = $scope.RequestBodyUpdateDeviceCollectionDefault.data[0].attributes.timeout;

            console.log("discover network ...");
            for (let attempt = 0; attempt < maxAttempts; attempt++) {
                if (isCancelled && isCancelled()) {
                    return { ok: false, status: 'cancelled', error: null };
                }

                let postResponse;
                try {
                    postResponse = await $http.post(
                        window.location.protocol + '//' + $scope.ipAddr + '/api/actions',
                        $scope.createRequestBodyUpdateDeviceCollection(deviceCount),
                        {
                            headers: {
                                'Content-Type': 'application/vnd.api+json',
                                'Accept': 'application/vnd.api+json'
                            },
                            timeout: ACTION_HTTP_TIMEOUT_MS
                        }
                    );
                } catch (error) {
                    const detail = formatHttpError(error);
                    console.warn(`Failed to start network discovery: ${detail}`);
                    return { ok: false, status: 'http_error', error: detail };
                }

                if (isCancelled && isCancelled()) {
                    return { ok: false, status: 'cancelled', error: null };
                }

                const actionItem = postResponse?.data?.data?.[0];
                const actionId = actionItem?.id;
                const initialStatus = actionItem?.attributes?.status;
                console.log("action_id:", actionId);

                if (!actionId) {
                    return { ok: false, status: 'error', error: 'missing action id' };
                }
                if (initialStatus === 'completed') {
                    return { ok: true, status: 'completed', error: null };
                }
                if (initialStatus === 'failed') {
                    return { ok: false, status: 'failed', error: 'action failed' };
                }
                if (initialStatus === 'stopped') {
                    if (attempt + 1 < maxAttempts) {
                        continue;
                    }
                    return { ok: false, status: 'stopped', error: 'action stopped' };
                }

                await $scope.sleep(ACTION_DISCOVERY_INITIAL_DELAY_MS);
                const pollResult = await pollAction(actionId, discoveryTimeoutSec, isCancelled);
                if (pollResult.status === 'cancelled') {
                    return { ok: false, status: 'cancelled', error: null };
                }
                if (pollResult.status === 'completed') {
                    console.log("Completed discovery action (id: %s)", actionId);
                    return { ok: true, status: 'completed', error: null };
                }
                if (pollResult.status === 'stopped' && attempt + 1 < maxAttempts) {
                    console.log("Retry discovery ...");
                    continue;
                }
                return { ok: false, status: pollResult.status, error: pollResult.error };
            }

            return { ok: false, status: 'stopped', error: 'action stopped' };
        };

        // GET device collection
        $scope.fetchDevices = async function() {
            try {
                const response = await $http.get(window.location.protocol + '//' + $scope.ipAddr + '/api/devices', {
                    headers: {
                        'Accept': 'application/json'
                    },
                    timeout: ACTION_HTTP_TIMEOUT_MS
                });
                if (!Array.isArray(response?.data)) {
                    return { devices: null, error: 'invalid /api/devices response' };
                }
                console.log("Devices:", response.data);
                return { devices: response.data, error: null };
            } catch (error) {
                const detail = formatHttpError(error);
                console.warn(`Get device collection failed: ${detail}.`);
                return { devices: null, error: detail };
            }
        };

        $scope.fetchDiagnosticEntry = async function(diagnosticId) {
            try {
                const response = await $http.get(
                    window.location.protocol + '//' + $scope.ipAddr + '/api/diagnostics/' + encodeURIComponent(diagnosticId),
                    {
                        headers: {
                            'Accept': 'application/json'
                        },
                        timeout: ACTION_HTTP_TIMEOUT_MS
                    }
                );
                if (!response?.data || typeof response.data !== 'object' || Array.isArray(response.data)) {
                    return { entry: null, error: 'invalid diagnostic response' };
                }
                return { entry: response.data, error: null };
            } catch (error) {
                const detail = formatHttpError(error);
                console.warn(`Failed to get diagnostic entry ${diagnosticId}: ${detail}`);
                return { entry: null, error: detail };
            }
        };

        // Request JSON:API so entries carry attributes.created timestamps for newest-entry selection.
        $scope.fetchDiagnosticFallback = async function(deviceId) {
            try {
                const response = await $http.get(
                    window.location.protocol + '//' + $scope.ipAddr + '/api/diagnostics',
                    {
                        headers: {
                            'Accept': 'application/vnd.api+json'
                        },
                        timeout: ACTION_HTTP_TIMEOUT_MS
                    }
                );
                let items = null;
                if (Array.isArray(response?.data?.data)) {
                    items = response.data.data.map(function(item) {
                        return (item && item.attributes && typeof item.attributes === 'object') ? item.attributes : null;
                    });
                } else if (Array.isArray(response?.data)) {
                    items = response.data;
                }
                if (!Array.isArray(items)) {
                    return { entry: null, error: 'invalid /api/diagnostics response' };
                }
                const target = String(deviceId).toLowerCase();
                let matched = null;
                for (let i = 0; i < items.length; i++) {
                    const item = items[i];
                    if (item && typeof item === 'object' && item.extAddress &&
                        String(item.extAddress).toLowerCase() === target) {
                        if (!matched) {
                            matched = item;
                        } else {
                            const prevTime = Date.parse(matched.created);
                            const curTime = Date.parse(item.created);
                            if (!Number.isNaN(curTime)) {
                                if (Number.isNaN(prevTime) || curTime >= prevTime) {
                                    matched = item;
                                }
                            } else if (Number.isNaN(prevTime)) {
                                matched = item;
                            }
                        }
                    }
                }
                if (!matched) {
                    return { entry: null, error: 'no diagnostic entry returned' };
                }
                return { entry: matched, error: null };
            } catch (error) {
                const detail = formatHttpError(error);
                console.warn(`Fallback GET /api/diagnostics failed for ${deviceId}: ${detail}`);
                return { entry: null, error: detail };
            }
        };

        $scope.fetchDeviceDiagnostic = async function(device_id, isCancelled = null) {
            if (isCancelled && isCancelled()) {
                return { deviceId: device_id, ok: false, status: 'cancelled', diagEntries: [], warning: null };
            }

            const diagTimeoutSec = $scope.RequestBody?.data?.[0]?.attributes?.timeout ||
                $scope.RequestBodyDefault.data[0].attributes.timeout;

            let postResponse;
            try {
                postResponse = await $http.post(
                    window.location.protocol + '//' + $scope.ipAddr + '/api/actions',
                    $scope.createRequestBody(device_id),
                    {
                        headers: {
                            'Content-Type': 'application/vnd.api+json',
                            'Accept': 'application/vnd.api+json'
                        },
                        timeout: ACTION_HTTP_TIMEOUT_MS
                    }
                );
            } catch (error) {
                const detail = formatHttpError(error);
                console.error(`Error posting diagnostic action for ${device_id}: ${detail}`);
                return {
                    deviceId: device_id,
                    ok: false,
                    status: 'http_error',
                    diagEntries: [],
                    warning: 'Router ' + device_id + ': failed to start diagnostic task (' + detail + ')'
                };
            }

            if (isCancelled && isCancelled()) {
                return { deviceId: device_id, ok: false, status: 'cancelled', diagEntries: [], warning: null };
            }

            const actionItem = postResponse?.data?.data?.[0];
            const actionId = actionItem?.id;
            const initialStatus = actionItem?.attributes?.status;
            console.log("action_id:", actionId);

            if (!actionId) {
                return {
                    deviceId: device_id,
                    ok: false,
                    status: 'error',
                    diagEntries: [],
                    warning: 'Router ' + device_id + ': missing action id in response'
                };
            }

            if (initialStatus === 'failed' || initialStatus === 'stopped') {
                return {
                    deviceId: device_id,
                    ok: false,
                    status: initialStatus,
                    diagEntries: [],
                    warning: 'Router ' + device_id + ': diagnostic task ' + initialStatus
                };
            }

            if (initialStatus !== 'completed') {
                await $scope.sleep(ACTION_DIAG_INITIAL_DELAY_MS);
            }

            const pollResult = await pollAction(actionId, diagTimeoutSec, isCancelled);
            if (pollResult.status === 'cancelled') {
                return { deviceId: device_id, ok: false, status: 'cancelled', diagEntries: [], warning: null };
            }

            if (pollResult.status !== 'completed') {
                let warning;
                if (pollResult.status === 'stopped' || pollResult.status === 'failed') {
                    warning = 'Router ' + device_id + ': diagnostic task ' + pollResult.status;
                } else if (pollResult.status === 'timeout') {
                    warning = 'Router ' + device_id + ': diagnostic polling ' + pollResult.error;
                } else if (pollResult.status === 'http_error') {
                    warning = 'Router ' + device_id + ': status check failed (' + pollResult.error + ')';
                } else {
                    warning = 'Router ' + device_id + ': ' + (pollResult.error || 'diagnostic task error');
                }
                return { deviceId: device_id, ok: false, status: pollResult.status, diagEntries: [], warning: warning };
            }

            // Fetch each action's diagnostic entry by UUID to avoid disturbing shared /api/diagnostics state.
            if (pollResult.resultIds.length > 0) {
                const entries = [];
                let lastError = null;
                for (let i = 0; i < pollResult.resultIds.length; i++) {
                    if (isCancelled && isCancelled()) {
                        return { deviceId: device_id, ok: false, status: 'cancelled', diagEntries: [], warning: null };
                    }
                    const entryResult = await $scope.fetchDiagnosticEntry(pollResult.resultIds[i]);
                    if (entryResult.entry) {
                        entries.push(entryResult.entry);
                    } else if (entryResult.error) {
                        lastError = entryResult.error;
                    }
                }
                if (entries.length > 0) {
                    return { deviceId: device_id, ok: true, status: 'completed', diagEntries: entries, warning: null };
                }
                return {
                    deviceId: device_id,
                    ok: false,
                    status: 'http_error',
                    diagEntries: [],
                    warning: 'Router ' + device_id + ': failed to fetch diagnostic result (' + (lastError || 'empty result') + ')'
                };
            }

            // Fallback when a completed action omits relationships.result.data.id.
            const fallbackResult = await $scope.fetchDiagnosticFallback(device_id);
            if (isCancelled && isCancelled()) {
                return { deviceId: device_id, ok: false, status: 'cancelled', diagEntries: [], warning: null };
            }
            if (fallbackResult.entry) {
                return { deviceId: device_id, ok: true, status: 'completed', diagEntries: [fallbackResult.entry], warning: null };
            }
            return {
                deviceId: device_id,
                ok: false,
                status: 'missing_result',
                diagEntries: [],
                warning: 'Router ' + device_id + ': ' + (fallbackResult.error || 'no diagnostic entry returned')
            };
        };

        // Serialize per-router diagnostic tasks because backend NetworkDiagHandler is single-flight
        // and each queued action's timeout starts when POST /api/actions is accepted.
        $scope.fetchDiagnosticsForDevices = async function(devices, isCancelled = null) {
            const outcomes = [];
            const diagEntries = [];
            const seenExtAddresses = new Set();

            if (!Array.isArray(devices)) {
                return { totalRouters: 0, succeededRouters: 0, outcomes: outcomes, diagEntries: diagEntries, warnings: [] };
            }

            const targetDevices = [];
            for (let i = 0; i < devices.length; i++) {
                const device = devices[i];
                if (!device || !device.extAddress || device.role === 'child') {
                    continue;
                }
                const normalizedExt = String(device.extAddress).toLowerCase();
                if (seenExtAddresses.has(normalizedExt)) {
                    continue;
                }
                seenExtAddresses.add(normalizedExt);
                targetDevices.push(device);
            }

            for (let i = 0; i < targetDevices.length; i++) {
                if (isCancelled && isCancelled()) {
                    break;
                }
                const outcome = await $scope.fetchDeviceDiagnostic(targetDevices[i].extAddress, isCancelled);
                if (outcome.status === 'cancelled') {
                    break;
                }
                outcomes.push(outcome);
                if (outcome.ok && Array.isArray(outcome.diagEntries)) {
                    for (let j = 0; j < outcome.diagEntries.length; j++) {
                        diagEntries.push(outcome.diagEntries[j]);
                    }
                }
            }

            const succeededRouters = outcomes.filter(function(o) { return o.ok; }).length;
            const warnings = outcomes
                .filter(function(o) { return !o.ok && o.warning; })
                .map(function(o) { return o.warning; });

            return {
                totalRouters: targetDevices.length,
                succeededRouters: succeededRouters,
                outcomes: outcomes,
                diagEntries: diagEntries,
                warnings: warnings
            };
        };

        // Deduplicate node entries based on "extAddress" and retain newest entries
        $scope.dedupNetworksDiagEntries = function(entries) {
            const source = Array.isArray(entries) ? entries : $scope.networksDiagInfo;
            if (!Array.isArray(source)) {
                return [];
            }
            const acc = {};
            for (let i = 0; i < source.length; i++) {
                const entry = source[i];
                if (!entry || typeof entry !== 'object') {
                    continue;
                }
                let key = null;
                if (entry.extAddress) {
                    key = 'ext:' + String(entry.extAddress).toLowerCase();
                } else {
                    const rlocHex = $scope.intToHexString(entry.rloc16, 4);
                    if (rlocHex) {
                        key = 'rloc:' + rlocHex;
                    }
                }
                if (!key) {
                    continue;
                }
                if (!acc[key]) {
                    acc[key] = entry;
                } else {
                    const prevTime = Date.parse(acc[key].created);
                    const curTime = Date.parse(entry.created);
                    if (!Number.isNaN(curTime)) {
                        if (Number.isNaN(prevTime) || curTime >= prevTime) {
                            acc[key] = entry;
                        }
                    } else if (Number.isNaN(prevTime)) {
                        acc[key] = entry;
                    }
                }
            }
            return Object.values(acc);
        };

        var buildTopologyData = function(diagEntries) {
            var graphInfo = {
                'nodes': [],
                'links': []
            };
            var nodeMap = {};
            var routerLinkKeys = new Set();
            var normalizedEntries = [];
            var routerCount = 0;
            var count = 0;
            var previousSelectedRloc = ($scope.nodeDetailInfo && typeof $scope.nodeDetailInfo === 'object')
                ? $scope.nodeDetailInfo.rloc16
                : null;
            var previousSelectedExt = ($scope.nodeDetailInfo && typeof $scope.nodeDetailInfo === 'object')
                ? $scope.nodeDetailInfo.extAddress
                : null;
            var basicInfoRloc = ($scope.basicInfo && typeof $scope.basicInfo === 'object')
                ? $scope.basicInfo.rloc16
                : null;
            var basicInfoLeaderId = ($scope.basicInfo && $scope.basicInfo.leaderData && $scope.basicInfo.leaderData.leaderRouterId)
                ? $scope.basicInfo.leaderData.leaderRouterId
                : null;

            if (!Array.isArray(diagEntries)) {
                return { graphInfo: graphInfo, numOfRouter: 0, nodeDetailInfo: 'Unknown' };
            }

            for (var i = 0; i < diagEntries.length; i++) {
                var rawNode = diagEntries[i];
                if (!rawNode || typeof rawNode !== 'object') {
                    continue;
                }
                var diagOfNode = angular.copy(rawNode);

                if (diagOfNode.rloc16 !== undefined && diagOfNode.rloc16 !== null) {
                    var rlocHex = $scope.intToHexString(diagOfNode.rloc16, 4);
                    diagOfNode.rloc16 = rlocHex ? ('0x' + rlocHex) : null;
                }

                var routerIdHex = '';
                if (diagOfNode.routerId !== undefined && diagOfNode.routerId !== null) {
                    routerIdHex = $scope.intToHexString(diagOfNode.routerId, 2);
                }
                if (!routerIdHex && diagOfNode.rloc16) {
                    var parsedRloc = parseInt(diagOfNode.rloc16, 16);
                    if (!Number.isNaN(parsedRloc) && (parsedRloc & 0x1ff) === 0) {
                        routerIdHex = $scope.intToHexString(parsedRloc >> 10, 2);
                    }
                }

                if (!diagOfNode.rloc16 && routerIdHex) {
                    var parsedRouterId = parseInt(routerIdHex, 16);
                    if (!Number.isNaN(parsedRouterId)) {
                        diagOfNode.rloc16 = '0x' + ((parsedRouterId << 10) >>> 0).toString(16).padStart(4, '0');
                    }
                }

                var hasNodeLeaderInfo = typeof diagOfNode.isLeader === 'boolean';
                if (diagOfNode.leaderData && typeof diagOfNode.leaderData === 'object' &&
                    diagOfNode.leaderData.leaderRouterId !== undefined &&
                    diagOfNode.leaderData.leaderRouterId !== null) {
                    var leaderRouterIdHex = $scope.intToHexString(diagOfNode.leaderData.leaderRouterId, 2);
                    if (leaderRouterIdHex) {
                        if (routerIdHex) {
                            hasNodeLeaderInfo = true;
                            diagOfNode.isLeader = (routerIdHex === leaderRouterIdHex);
                        }
                        diagOfNode.leaderData.leaderRouterId = '0x' + leaderRouterIdHex;
                    }
                }

                if (routerIdHex) {
                    diagOfNode.routerId = '0x' + routerIdHex;
                    if (!hasNodeLeaderInfo && basicInfoLeaderId && diagOfNode.routerId === basicInfoLeaderId) {
                        diagOfNode.isLeader = true;
                    }
                } else if (diagOfNode.routerId !== undefined) {
                    delete diagOfNode.routerId;
                }

                if (diagOfNode.route && Array.isArray(diagOfNode.route.routeData)) {
                    for (var r = 0; r < diagOfNode.route.routeData.length; r++) {
                        var linkNode = diagOfNode.route.routeData[r];
                        if (linkNode && linkNode.routeId !== undefined && linkNode.routeId !== null) {
                            var routeIdHex = $scope.intToHexString(linkNode.routeId, 2);
                            if (routeIdHex) {
                                linkNode.routeId = '0x' + routeIdHex;
                            }
                        }
                    }
                }

                normalizedEntries.push(diagOfNode);
            }

            var matchedLocalNode = null;
            var matchedPreviousNode = null;
            for (var j = 0; j < normalizedEntries.length; j++) {
                var node = normalizedEntries[j];
                if (!isRouterDiagEntry(node) || !node.rloc16 || (node.rloc16 in nodeMap)) {
                    continue;
                }

                nodeMap[node.rloc16] = count;
                node.role = (node.isLeader === true) ? 'Leader' : 'Router';
                graphInfo.nodes.push(node);

                if (basicInfoRloc && node.rloc16 === basicInfoRloc) {
                    matchedLocalNode = node;
                }
                if ((previousSelectedExt && node.extAddress === previousSelectedExt) ||
                    (previousSelectedRloc && node.rloc16 === previousSelectedRloc)) {
                    matchedPreviousNode = node;
                }

                count += 1;
            }

            routerCount = count;

            var selectedNodeDetail;
            if (matchedPreviousNode) {
                selectedNodeDetail = matchedPreviousNode;
            } else if (matchedLocalNode) {
                selectedNodeDetail = matchedLocalNode;
            } else if (graphInfo.nodes.length > 0) {
                selectedNodeDetail = graphInfo.nodes[0];
            } else {
                selectedNodeDetail = 'Unknown';
            }

            for (var k = 0; k < routerCount; k++) {
                var routerNode = graphInfo.nodes[k];
                var src = nodeMap[routerNode.rloc16];

                if (routerNode.route && Array.isArray(routerNode.route.routeData)) {
                    for (var m = 0; m < routerNode.route.routeData.length; m++) {
                        var routeEntry = routerNode.route.routeData[m];
                        if (!routeEntry || routeEntry.routeId === undefined || routeEntry.routeId === null) {
                            continue;
                        }
                        var peerRouterId = parseInt(routeEntry.routeId, 16);
                        if (Number.isNaN(peerRouterId)) {
                            continue;
                        }
                        var peerRloc = '0x' + ((peerRouterId << 10) >>> 0).toString(16).padStart(4, '0');
                        if (peerRloc in nodeMap) {
                            var dist = nodeMap[peerRloc];
                            if (src !== dist) {
                                var linkKey = Math.min(src, dist) + ':' + Math.max(src, dist);
                                if (!routerLinkKeys.has(linkKey)) {
                                    routerLinkKeys.add(linkKey);
                                    graphInfo.links.push({
                                        'source': src,
                                        'target': dist,
                                        'weight': 1,
                                        'type': 0,
                                        'linkInfo': {
                                            'inQuality': routeEntry.linkQualityIn,
                                            'outQuality': routeEntry.linkQualityOut
                                        }
                                    });
                                }
                            }
                        }
                    }
                }
            }

            for (var k2 = 0; k2 < routerCount; k2++) {
                var parentNode = graphInfo.nodes[k2];
                var parentSrc = nodeMap[parentNode.rloc16];

                if (Array.isArray(parentNode.childTable)) {
                    var parentRlocNum = parseInt(parentNode.rloc16, 16);
                    if (!Number.isNaN(parentRlocNum)) {
                        for (var c = 0; c < parentNode.childTable.length; c++) {
                            var childInfo = parentNode.childTable[c];
                            if (!childInfo || !Number.isInteger(childInfo.childId) ||
                                childInfo.childId <= 0 || childInfo.childId > 0x1ff) {
                                continue;
                            }
                            var rlocOfChild = ((parentRlocNum + childInfo.childId) >>> 0).toString(16).padStart(4, '0');
                            var childRloc = '0x' + rlocOfChild;
                            if (childRloc in nodeMap) {
                                continue;
                            }
                            var child = {
                                'rloc16': childRloc,
                                'routerId': parentNode.routerId,
                                'role': 'Child'
                            };
                            nodeMap[childRloc] = count;
                            graphInfo.nodes.push(child);
                            graphInfo.links.push({
                                'source': parentSrc,
                                'target': count,
                                'weight': 1,
                                'type': 1,
                                'linkInfo': {
                                    'timeout': childInfo.timeout,
                                    'mode': childInfo.mode
                                }
                            });
                            count += 1;
                        }
                    }
                }
            }

            return {
                graphInfo: graphInfo,
                numOfRouter: routerCount,
                nodeDetailInfo: selectedNodeDetail
            };
        };

        // Upon pressing the Reload button
        $scope.reloadGraph = function() {
            if ($scope.isTopologyLoading) {
                return;
            }
            return $scope.showTopology();
        };

        // Behaviour upon pressing show Topology menu or Reload
        $scope.showTopology = async function(options) {
            const shouldDiscover = Boolean(options && options.discover);
            const refreshToken = ++topologyRefreshToken;
            const isCancelled = function() {
                return refreshToken !== topologyRefreshToken;
            };
            const hadPreviousGraph = Boolean(
                $scope.hasTopologyGraph &&
                $scope.graphInfo &&
                Array.isArray($scope.graphInfo.nodes) &&
                $scope.graphInfo.nodes.length > 0
            );
            const warnings = [];

            console.log("show topology...");

            $scope.isTopologyLoading = true;
            $scope.graphisReady = false;
            $scope.$applyAsync();

            try {
                if (shouldDiscover) {
                    try {
                        const discoveryResult = await $scope.updateDeviceCollection(16, isCancelled);
                        if (isCancelled()) {
                            return;
                        }
                        if (discoveryResult && !discoveryResult.ok && discoveryResult.error) {
                            warnings.push('Network discovery incomplete (' + discoveryResult.error + ').');
                        }
                    } catch (discoveryError) {
                        if (isCancelled()) {
                            return;
                        }
                        const detail = formatHttpError(discoveryError);
                        console.error(`Error discovering the network: ${detail}`);
                        warnings.push('Network discovery failed (' + detail + ').');
                    }
                }

                await $scope.dataInit();
                if (isCancelled()) {
                    return;
                }

                $scope.updateRequestBody();

                const devicesResult = await $scope.fetchDevices();
                if (isCancelled()) {
                    return;
                }

                if (devicesResult.error) {
                    $scope.topologyStatus = {
                        summary: hadPreviousGraph
                            ? ('Showing stale topology: failed to fetch devices (' + devicesResult.error + ').')
                            : ('Failed to load topology: could not fetch devices (' + devicesResult.error + ').'),
                        isStale: hadPreviousGraph,
                        isPartial: false,
                        hasError: true,
                        warnings: warnings
                    };
                    if (!hadPreviousGraph) {
                        $scope.hasTopologyGraph = false;
                        $scope.NumOfRouter = 0;
                    }
                    return;
                }

                const fetchResult = await $scope.fetchDiagnosticsForDevices(devicesResult.devices, isCancelled);
                if (isCancelled()) {
                    return;
                }

                const allWarnings = warnings.concat(fetchResult.warnings);
                const freshEntries = $scope.dedupNetworksDiagEntries(fetchResult.diagEntries);
                const built = buildTopologyData(freshEntries);

                if (built.graphInfo.nodes.length > 0) {
                    $scope.networksDiagInfo = freshEntries;
                    $scope.graphInfo = built.graphInfo;
                    $scope.NumOfRouter = built.numOfRouter;
                    $scope.nodeDetailInfo = built.nodeDetailInfo;
                    $scope.hasTopologyGraph = true;
                    $scope.drawGraph();

                    const totalRouters = fetchResult.totalRouters;
                    const loadedRouters = built.numOfRouter;
                    const isPartial = loadedRouters < totalRouters;
                    const routerWord = totalRouters === 1 ? 'router' : 'routers';
                    let summary = 'Loaded ' + loadedRouters + ' of ' + totalRouters + ' ' + routerWord + '.';
                    if (isPartial) {
                        summary = 'Loaded ' + loadedRouters + ' of ' + totalRouters + ' ' + routerWord + ' (partial results).';
                    }
                    $scope.topologyStatus = {
                        summary: summary,
                        isStale: false,
                        isPartial: isPartial,
                        hasError: false,
                        warnings: allWarnings
                    };
                    console.log("Graph rendered");
                } else {
                    const routerWord = fetchResult.totalRouters === 1 ? 'router' : 'routers';
                    const reason = fetchResult.totalRouters === 0
                        ? 'no routers found in device list'
                        : ('loaded 0 of ' + fetchResult.totalRouters + ' ' + routerWord);
                    $scope.topologyStatus = {
                        summary: hadPreviousGraph
                            ? ('Showing stale topology: ' + reason + '.')
                            : ('Failed to load topology: ' + reason + '.'),
                        isStale: hadPreviousGraph,
                        isPartial: false,
                        hasError: true,
                        warnings: allWarnings
                    };
                    if (!hadPreviousGraph) {
                        $scope.networksDiagInfo = [];
                        $scope.graphInfo = { 'nodes': [], 'links': [] };
                        $scope.NumOfRouter = 0;
                        $scope.nodeDetailInfo = 'Unknown';
                        $scope.hasTopologyGraph = false;
                        $scope.drawGraph();
                    }
                }
            } catch (error) {
                if (isCancelled()) {
                    return;
                }
                const detail = formatHttpError(error);
                console.error(`Failed to refresh topology: ${detail}`);
                $scope.topologyStatus = {
                    summary: hadPreviousGraph
                        ? ('Showing stale topology: refresh error (' + detail + ').')
                        : ('Failed to load topology: ' + detail + '.'),
                    isStale: hadPreviousGraph,
                    isPartial: false,
                    hasError: true,
                    warnings: warnings
                };
                if (!hadPreviousGraph) {
                    $scope.hasTopologyGraph = false;
                }
            } finally {
                if (!isCancelled()) {
                    $scope.isTopologyLoading = false;
                    $scope.graphisReady = true;
                    $scope.$applyAsync();
                }
            }
        };

        // Build Topology by populating $scope.graphInfo based on $scope.networksDiagInfo
        $scope.buildTopology = function() {
            var built = buildTopologyData($scope.networksDiagInfo);
            $scope.graphInfo = built.graphInfo;
            $scope.NumOfRouter = built.numOfRouter;
            $scope.nodeDetailInfo = built.nodeDetailInfo;
            console.log("graphInfo:", $scope.graphInfo);
        };
        

        $scope.updateDetailLabel = function() {
            for (var detailInfoKey in $scope.detailList) {
                $scope.detailList[detailInfoKey]['title'] = false;
            }
            for (var diagInfoKey in $scope.nodeDetailInfo) {
                if (diagInfoKey in $scope.detailList) {
                    $scope.detailList[diagInfoKey]['title'] = true;
                }
            }
        }

        
        // Initialize the slider model
        $scope.thresholdFrameErrorRate = 20;

        // Draw SVG
        $scope.drawGraph = function() {
            var json, svg, svgLegend, tooltip, force;
            var scale, len;
            var graphElement = document.getElementById('topograph');

            console.log("D3: updating SVG");

            stopTopologyForce();
            if (typeof d3 === 'undefined') {
                return;
            }
            d3.select('body').selectAll('.tooltip').remove();

            if (!graphElement) {
                return;
            }
            graphElement.innerHTML = '';

            if (!$scope.graphInfo || !Array.isArray($scope.graphInfo.nodes) || $scope.graphInfo.nodes.length === 0) {
                return;
            }

            scale = $scope.graphInfo.nodes.length;
            len = 50 * Math.sqrt(scale) + 200;

            // Create the zoom behavior
            var zoom = d3.behavior.zoom()
                .scaleExtent([0.5, 3]) 
                .on('zoom', zoomed);

            function zoomed() {
                svg.attr("transform", "translate(" + d3.event.translate + ")scale(" + d3.event.scale + ")");
            }
        
            // Legend
            svgLegend = d3.select('.d3graph').append('svg')
                .attr('preserveAspectRatio', 'xMidYMid meet')
                .attr('viewBox', '0, 0, ' + len.toString(10) + ',' + (len/7).toString(10))

                    
            const scale_legend = len/250;

            svgLegend.append('circle')
                .attr('cx',len-20 * scale_legend)
                .attr('cy',10 * scale_legend).attr('r', 3 * scale_legend)
                .style('fill', "#7e77f8")
                .style('stroke', '#484e46')
                .style('stroke-width', '0.4px');
            
            svgLegend.append('circle')
                .attr("cx",len-20 * scale_legend)
                .attr('cy',20 * scale_legend)
                .attr('r', 3 * scale_legend)
                .style('fill', '#03e2dd')
                .style('stroke', '#484e46')
                .style('stroke-width', '0.4px');
            
            svgLegend.append('circle')
                .attr('cx',len-20 * scale_legend)
                .attr('cy',30 * scale_legend)
                .attr('r', 3 * scale_legend)
                .style('fill', '#aad4b0')
                .style('stroke', '#484e46')
                .style('stroke-width', '0.4px')
                .style('stroke-dasharray','2 1');
        
            svgLegend.append('circle')
                .attr('cx',len-50 * scale_legend)
                .attr('cy',10 * scale_legend).attr('r', 3 * scale_legend)
                .style('fill', '#ffffff')
                .style('stroke', '#f39191')
                .style('stroke-width', '0.4px');
            
            svgLegend.append('text')
                .attr('x', len-15 * scale_legend)
                .attr('y', 10 * scale_legend)
                .text('Leader')
                .style('font-size', (4 * scale_legend).toString(10) + 'px')
                .attr('alignment-baseline','middle');
            
            svgLegend.append('text')
                .attr('x', len-15 * scale_legend)
                .attr('y',20 * scale_legend )
                .text('Router')
                .style('font-size', (4 * scale_legend).toString(10) + 'px')
                .attr('alignment-baseline','middle');
            
            svgLegend.append('text')
                .attr('x', len-15 * scale_legend)
                .attr('y',30 * scale_legend )
                .text('Child')
                .style('font-size', (4 * scale_legend).toString(10) + 'px')
                .attr('alignment-baseline','middle');
            
            svgLegend.append('text')
                .attr('x', len-45 * scale_legend)
                .attr('y',10 * scale_legend)
                .text('Selected')
                .style('font-size', (4 * scale_legend).toString(10) + 'px')
                .attr('alignment-baseline','middle');


            // Topology graph
            svg = d3.select('.d3graph').append('svg')
                .attr('preserveAspectRatio', 'xMidYMid meet')
                .attr('viewBox', '0, 0, ' + len.toString(10) + ', ' + len.toString(10))
                .call(zoom) // Attach the zoom behavior
                .append('g')  // Group for zoomable content

            // Tooltip style  for each node
            tooltip = d3.select('body')
                .append('div')
                .attr('class', 'tooltip')
                .style('position', 'absolute')
                .style('z-index', '10')
                .style('visibility', 'hidden')
                .text('a simple tooltip');

            force = d3.layout.force()
                .distance(function(link) {
                    return link.type ? 50 : (link.linkInfo.inQuality ? 100 / link.linkInfo.inQuality + 50 : 250);
                })
                .charge(-50)
                .linkStrength(0.5)
                .size([len, len]);

            json = $scope.graphInfo;
           
            force
                .nodes(json.nodes)
                .links(json.links)
                .start();
            topologyForce = force;
            
            // Define color scale for errorRate
            var colorScale = d3.scale.linear()
            .domain([0, 0.5, 0.75, 1]) // Define points for each color stop
            .range(['green', 'yellow', 'orange', 'red']); // Green for low error rate, red for high        

            var link = svg.selectAll('.link')
                .data(json.links)
                .enter().append('line')
                .attr('class', 'link')
                // Color-grade based on errorRate
                .style('stroke', function(item) {
                    const targetHex = $scope.intToHexString(item.target?.rloc16, 4);
                    const target = (targetHex && Array.isArray(item.source?.routerNeighbors))
                        ? (item.source.routerNeighbors.find(neighbor => {
                            if (!neighbor || typeof neighbor !== 'object') {
                                return false;
                            }
                            const neighborHex = $scope.intToHexString(neighbor.rloc16, 4);
                            return neighborHex !== '' && neighborHex === targetHex;
                        }) || null)
                        : null;
                    if (target && target.frameErrorRate >= $scope.thresholdFrameErrorRate/100) {
                        return colorScale(target.frameErrorRate);
                    } else {
                        return '#908484'; // Default color
                    }
                })
                // Dash line for link between child and parent
                .style('stroke-dasharray', function(item) {
                    if ('timeout' in item.linkInfo) return '4 4';
                    else return '0 0'
                })
                // Line width representing link quality
                .style('stroke-width', function(item) {
                    if ('inQuality' in item.linkInfo)
                        return Math.sqrt(item.linkInfo.inQuality);
                    else return 1;
                })
                // Effect of mouseover on a link
                .on('mouseover', function(item) {
                    return tooltip.style('visibility', 'visible')
                        .text(JSON.stringify(item.linkInfo));
                })
                .on('mousemove', function() {
                    return tooltip.style('top', (d3.event.pageY - 10) + 'px')
                        .style('left', (d3.event.pageX + 10) + 'px');
                })
                .on('mouseout', function() {
                    return tooltip.style('visibility', 'hidden');
                });


            var node = svg.selectAll('.node')
                .data(json.nodes)
                .enter().append('g')
                .attr('class', function(item) {
                        return item.role;
                })
                .call(force.drag)
                // Tooltip effect of mouseover on a node 
                .on('mouseover', function(item) {
                    return tooltip.style('visibility', 'visible')
                                  .text(item.rloc16);
                })
                .on('mousemove', function() {
                    return tooltip.style('top', (d3.event.pageY - 10) + 'px')
                                  .style('left', (d3.event.pageX + 10) + 'px');
                })
                .on('mouseout', function() {
                    return tooltip.style('visibility', 'hidden');
                });

            d3.selectAll('.Child')
                .append('circle')
                .attr('r', '6')
                .attr('fill', '#aad4b0')
                .style('stroke', '#484e46')
                .style('stroke-dasharray','2 1')
                .style('stroke-width', '0.5px')
                .attr('class', function(item) {
                    return item.rloc16;
                })
                .on('mouseover', function(item) {
                    return tooltip.style('visibility', 'visible')
                                  .text(item.rloc16);
                })
                .on('mousemove', function() {
                    return tooltip.style('top', (d3.event.pageY - 10) + 'px')
                                  .style('left', (d3.event.pageX + 10) + 'px');
                })
                .on('mouseout', function() {
                    return tooltip.style('visibility', 'hidden');
                });


            d3.selectAll('.Leader')
                .append('circle')
                .attr('r', '8')
                .attr('fill', '#7e77f8')
                .style('stroke', '#484e46')
                .style('stroke-width', '1px')
                .attr('class', function(item) {
                    return 'Stroke';
                })
                // Effect that node will become bigger when mouseover
                .on('mouseover', function(item) {
                    d3.select(this)
                        .transition()
                        .attr('r','9');
                    return tooltip.style('visibility', 'visible')
                                  .text(item.rloc16);
                })
                .on('mousemove', function() {
                    return tooltip.style('top', (d3.event.pageY - 10) + 'px')
                                  .style('left', (d3.event.pageX + 10) + 'px');
                })
                .on('mouseout', function() {
                    d3.select(this).transition().attr('r','8');
                        return tooltip.style('visibility', 'hidden');
                })
                // Effect that node will have a yellow edge when clicked
                .on('click', function(item) {
                    d3.selectAll('.Stroke')
                        .style('stroke', '#484e46')
                        .style('stroke-width', '1px');
                    d3.select(this)
                        .style('stroke', '#f39191')
                        .style('stroke-width', '1px');
                    $scope.$applyAsync(function() {
                        $scope.nodeDetailInfo = item;
                    });
                });
            d3.selectAll('.Router')
                .append('circle')
                .attr('r', '8')
                .style('stroke', '#484e46')
                .style('stroke-width', '1px')
                .attr('fill', '#03e2dd')
                .attr('class','Stroke')
                .on('mouseover', function(item) {
                    d3.select(this)
                        .transition()
                        .attr('r','8');
                    return tooltip.style('visibility', 'visible')
                                  .text(item.rloc16);
                })
                .on('mousemove', function() {
                    return tooltip.style('top', (d3.event.pageY - 10) + 'px')
                                  .style('left', (d3.event.pageX + 10) + 'px');
                })
                .on('mouseout', function() {
                    d3.select(this)
                        .transition()
                        .attr('r','7');
                    return tooltip.style('visibility', 'hidden');
                })
                // The same effect as Leader
                .on('click', function(item) {
                    d3.selectAll('.Stroke')
                        .style('stroke', '#484e46')
                        .style('stroke-width', '1px');
                    d3.select(this)
                        .style('stroke', '#f39191')
                        .style('stroke-width', '1px');
                    $scope.$applyAsync(function() {
                        $scope.nodeDetailInfo = item;
                    });
                });

            force.on('tick', function() {
                link.attr('x1', function(item) { return item.source.x; })
                    .attr('y1', function(item) { return item.source.y; })
                    .attr('x2', function(item) { return item.target.x; })
                    .attr('y2', function(item) { return item.target.y; });
                node.attr('transform', function(item) {
                    return 'translate(' + item.x + ',' + item.y + ')';
                });
            });
        };
    };
})();
