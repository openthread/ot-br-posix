/*
 *    Copyright (c) 2019, The OpenThread Authors.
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

#define OTBR_LOG_TAG "RCP_HOST"

#include "host/rcp_host.hpp"

#include <assert.h>
#include <limits.h>
#include <memory>
#include <stdio.h>
#include <string.h>

#include <openthread/backbone_router_ftd.h>
#include <openthread/border_agent.h>
#include <openthread/border_routing.h>
#include <openthread/dataset.h>
#include <openthread/dnssd_server.h>
#include <openthread/link.h>
#include <openthread/link_metrics.h>
#include <openthread/logging.h>
#include <openthread/mdns.h>
#include <openthread/nat64.h>
#include <openthread/netdiag.h>
#include <openthread/srp_server.h>
#include <openthread/tasklet.h>
#include <openthread/thread.h>
#include <openthread/thread_ftd.h>
#include <openthread/trel.h>
#include <openthread/platform/logging.h>
#include <openthread/platform/misc.h>
#include <openthread/platform/radio.h>
#include <openthread/platform/settings.h>

#include "common/callback.hpp"
#include "common/code_utils.hpp"
#include "common/logging.hpp"
#include "common/types.hpp"
#if OTBR_ENABLE_FEATURE_FLAGS
#include "proto/feature_flag.pb.h"
#endif

namespace otbr {
namespace Host {

static const uint16_t kThreadVersion11 = 2; ///< Thread Version 1.1
static const uint16_t kThreadVersion12 = 3; ///< Thread Version 1.2
static const uint16_t kThreadVersion13 = 4; ///< Thread Version 1.3
static const uint16_t kThreadVersion14 = 5; ///< Thread Version 1.4

// =============================== OtNetworkProperties ===============================

OtNetworkProperties::OtNetworkProperties(void)
    : mInstance(nullptr)
{
}

otDeviceRole OtNetworkProperties::GetDeviceRole(void) const
{
    return otThreadGetDeviceRole(mInstance);
}

bool OtNetworkProperties::Ip6IsEnabled(void) const
{
    return otIp6IsEnabled(mInstance);
}

uint32_t OtNetworkProperties::GetPartitionId(void) const
{
    return otThreadGetPartitionId(mInstance);
}

void OtNetworkProperties::GetDatasetActiveTlvs(otOperationalDatasetTlvs &aDatasetTlvs) const
{
    otError error = otDatasetGetActiveTlvs(mInstance, &aDatasetTlvs);

    if (error != OT_ERROR_NONE)
    {
        aDatasetTlvs.mLength = 0;
        memset(aDatasetTlvs.mTlvs, 0, sizeof(aDatasetTlvs.mTlvs));
    }
}

void OtNetworkProperties::GetDatasetPendingTlvs(otOperationalDatasetTlvs &aDatasetTlvs) const
{
    otError error = otDatasetGetPendingTlvs(mInstance, &aDatasetTlvs);

    if (error != OT_ERROR_NONE)
    {
        aDatasetTlvs.mLength = 0;
        memset(aDatasetTlvs.mTlvs, 0, sizeof(aDatasetTlvs.mTlvs));
    }
}

const otMeshLocalPrefix *OtNetworkProperties::GetMeshLocalPrefix(void) const
{
    return otThreadGetMeshLocalPrefix(mInstance);
}

void OtNetworkProperties::SetInstance(otInstance *aInstance)
{
    mInstance = aInstance;
}

// =============================== RcpHost ===============================

RcpHost::RcpHost(const char                      *aInterfaceName,
                 const std::vector<const char *> &aRadioUrls,
                 const char                      *aBackboneInterfaceName,
                 bool                             aDryRun,
                 bool                             aEnableAutoAttach,
                 const char                      *aDataPath,
                 uint8_t                          aDaemonMode)
    : mInstance(nullptr)
    , mEnableAutoAttach(aEnableAutoAttach)
    , mThreadEnabledState(ThreadEnabledState::kStateDisabled)
    , mCliDaemon(*this, aDaemonMode)
{
    VerifyOrDie(aRadioUrls.size() <= OT_PLATFORM_CONFIG_MAX_RADIO_URLS, "Too many Radio URLs!");

    memset(&mConfig, 0, sizeof(mConfig));

    mConfig.mInterfaceName         = aInterfaceName;
    mConfig.mBackboneInterfaceName = aBackboneInterfaceName;
    mConfig.mDryRun                = aDryRun;

    if (aDataPath != nullptr && strlen(aDataPath) > 0)
    {
        mConfig.mDataPath = aDataPath;
    }

    for (const char *url : aRadioUrls)
    {
        mConfig.mCoprocessorUrls.mUrls[mConfig.mCoprocessorUrls.mNum++] = url;
    }
    mConfig.mSpeedUpFactor = 1;
}

RcpHost::~RcpHost(void)
{
    // Make sure OpenThread Instance was gracefully de-initialized.
    assert(mInstance == nullptr);
}

otbrLogLevel RcpHost::ConvertToOtbrLogLevel(otLogLevel aLogLevel)
{
    otbrLogLevel otbrLogLevel;

    switch (aLogLevel)
    {
    case OT_LOG_LEVEL_NONE:
        otbrLogLevel = OTBR_LOG_EMERG;
        break;
    case OT_LOG_LEVEL_CRIT:
        otbrLogLevel = OTBR_LOG_CRIT;
        break;
    case OT_LOG_LEVEL_WARN:
        otbrLogLevel = OTBR_LOG_WARNING;
        break;
    case OT_LOG_LEVEL_NOTE:
        otbrLogLevel = OTBR_LOG_NOTICE;
        break;
    case OT_LOG_LEVEL_INFO:
        otbrLogLevel = OTBR_LOG_INFO;
        break;
    case OT_LOG_LEVEL_DEBG:
    default:
        otbrLogLevel = OTBR_LOG_DEBUG;
        break;
    }

    return otbrLogLevel;
}

#if OTBR_ENABLE_FEATURE_FLAGS
/* Converts ProtoLogLevel to otbrLogLevel */
otbrLogLevel ConvertProtoToOtbrLogLevel(ProtoLogLevel aProtoLogLevel)
{
    otbrLogLevel otbrLogLevel;

    switch (aProtoLogLevel)
    {
    case PROTO_LOG_EMERG:
        otbrLogLevel = OTBR_LOG_EMERG;
        break;
    case PROTO_LOG_ALERT:
        otbrLogLevel = OTBR_LOG_ALERT;
        break;
    case PROTO_LOG_CRIT:
        otbrLogLevel = OTBR_LOG_CRIT;
        break;
    case PROTO_LOG_ERR:
        otbrLogLevel = OTBR_LOG_ERR;
        break;
    case PROTO_LOG_WARNING:
        otbrLogLevel = OTBR_LOG_WARNING;
        break;
    case PROTO_LOG_NOTICE:
        otbrLogLevel = OTBR_LOG_NOTICE;
        break;
    case PROTO_LOG_INFO:
        otbrLogLevel = OTBR_LOG_INFO;
        break;
    case PROTO_LOG_DEBUG:
    default:
        otbrLogLevel = OTBR_LOG_DEBUG;
        break;
    }

    return otbrLogLevel;
}
#endif

otError RcpHost::SetOtbrAndOtLogLevel(otbrLogLevel aLevel)
{
    otError error = OT_ERROR_NONE;

    otbrLogSetLevel(aLevel);

    if (GetInstance() != nullptr)
    {
        error = otSetLogLevel(GetInstance(), ConvertToOtLogLevel(aLevel));
    }

    return error;
}

void RcpHost::Init(void)
{
    otbrError  error = OTBR_ERROR_NONE;
    otLogLevel level = ConvertToOtLogLevel(otbrLogGetLevel());

#if OTBR_ENABLE_FEATURE_FLAGS && OTBR_ENABLE_TREL
    FeatureFlagList featureFlagList;
#endif

    mInstance = otSysInit(&mConfig);
    assert(mInstance != nullptr);

    VerifyOrExit(otSetLogLevel(mInstance, level) == OT_ERROR_NONE, error = OTBR_ERROR_OPENTHREAD);

    {
        otError result = otSetStateChangedCallback(mInstance, &RcpHost::HandleStateChanged, this);

        ThreadHelper::LogOpenThreadResult("Set state callback", result);
        VerifyOrExit(result == OT_ERROR_NONE, error = OTBR_ERROR_OPENTHREAD);
    }

#if OTBR_ENABLE_FEATURE_FLAGS && OTBR_ENABLE_TREL
    // Enable/Disable trel according to feature flag default value.
    otTrelSetEnabled(mInstance, featureFlagList.enable_trel());
#endif

#if OTBR_ENABLE_SRP_SERVER_AUTO_ENABLE_MODE && OTBR_ENABLE_SRP_SERVER_ON_INIT
#error \
    "OTBR_ENABLE_SRP_SERVER_AUTO_ENABLE_MODE and OTBR_ENABLE_SRP_SERVER_ON_INIT shouldn't be enabled at the same time"
#endif

#if OTBR_ENABLE_SRP_SERVER
#if OTBR_ENABLE_SRP_SERVER_AUTO_ENABLE_MODE
    // Let SRP server use auto-enable mode. The auto-enable mode delegates the control of SRP server to the Border
    // Routing Manager. SRP server automatically starts when bi-directional connectivity is ready.
    otSrpServerSetAutoEnableMode(mInstance, /* aEnabled */ true);
#endif

#if OTBR_ENABLE_SRP_SERVER_ON_INIT
    otSrpServerSetEnabled(mInstance, /* aEnabled */ true);
#endif
#endif

#if !OTBR_ENABLE_FEATURE_FLAGS
    // Bring up all features when feature flags is not supported.
#if OTBR_ENABLE_NAT64
    otNat64SetEnabled(mInstance, /* aEnabled */ true);
#endif
#if OTBR_ENABLE_DNS_UPSTREAM_QUERY
    otDnssdUpstreamQuerySetEnabled(mInstance, /* aEnabled */ true);
#endif
#if OTBR_ENABLE_DHCP6_PD && OTBR_ENABLE_BORDER_ROUTING
    otBorderRoutingDhcp6PdSetEnabled(mInstance, /* aEnabled */ true);
#endif
#endif // OTBR_ENABLE_FEATURE_FLAGS

    ReapplyInstanceSettings();

    otBorderAgentSetMeshCoPServiceChangedCallback(mInstance, RcpHost::HandleMeshCoPServiceChanged, this);
    otBorderAgentEphemeralKeySetCallback(mInstance, RcpHost::HandleEpskcStateChanged, this);

    mThreadHelper = std::make_unique<ThreadHelper>(mInstance, this);

    if (!mConfig.mDryRun)
    {
        const char *netIfName = otSysGetThreadNetifName();

        // Name the socket after the interface the platform actually got (e.g. a kernel-assigned utun on macOS).
        if (netIfName == nullptr || netIfName[0] == '\0')
        {
            netIfName = mConfig.mInterfaceName;
        }

        error = mCliDaemon.Init(netIfName != nullptr ? netIfName : "");
        SuccessOrDie(error, "Failed to init CLI daemon");
        otCliInit(mInstance, OutputCallback, this);
    }

    OtNetworkProperties::SetInstance(mInstance);

exit:
    SuccessOrDie(error, "Failed to initialize the RCP Host!");
}

#if OTBR_ENABLE_FEATURE_FLAGS
otError RcpHost::ApplyFeatureFlagList(const FeatureFlagList &aFeatureFlagList)
{
    otError error = OT_ERROR_NONE;
    // Save a cached copy of feature flags for debugging purpose.
    mAppliedFeatureFlagListBytes = aFeatureFlagList.SerializeAsString();

#if OTBR_ENABLE_NAT64
    otNat64SetEnabled(mInstance, aFeatureFlagList.enable_nat64());
#endif

    if (aFeatureFlagList.enable_detailed_logging())
    {
        error = SetOtbrAndOtLogLevel(ConvertProtoToOtbrLogLevel(aFeatureFlagList.detailed_logging_level()));
    }
    else
    {
        error = SetOtbrAndOtLogLevel(otbrLogGetDefaultLevel());
    }

#if OTBR_ENABLE_TREL
    otTrelSetEnabled(mInstance, aFeatureFlagList.enable_trel());
#endif
#if OTBR_ENABLE_DNS_UPSTREAM_QUERY
    otDnssdUpstreamQuerySetEnabled(mInstance, aFeatureFlagList.enable_dns_upstream_query());
#endif
#if OTBR_ENABLE_DHCP6_PD
    otBorderRoutingDhcp6PdSetEnabled(mInstance, aFeatureFlagList.enable_dhcp6_pd());
#endif
#if OTBR_ENABLE_LINK_METRICS_TELEMETRY
    otLinkMetricsManagerSetEnabled(mInstance, aFeatureFlagList.enable_link_metrics_manager());
#endif

    return error;
}
#endif

void RcpHost::Deinit(void)
{
    assert(mInstance != nullptr);

    mCliDaemon.Deinit();
    otSysDeinit();
    mInstance = nullptr;

    OtNetworkProperties::SetInstance(nullptr);
    mThreadStateChangedCallbacks.clear();
    mThreadEnabledStateChangedCallbacks.clear();
    mThreadRoleChangedCallbacks.clear();
    mResetHandlers.clear();

    mJoinReceiver              = nullptr;
    mPendingJoinReceiver       = nullptr;
    mLeaveReceiver             = nullptr;
    mSetThreadEnabledReceiver  = nullptr;
    mScheduleMigrationReceiver = nullptr;
    mDetachGracefullyCallbacks.clear();
    mBorderAgentMeshCoPServiceChangedCallback = nullptr;
    mEphemeralKeyStateChangedCallbacks.clear();
}

void RcpHost::HandleStateChanged(otChangedFlags aFlags)
{
    for (auto &stateCallback : mThreadStateChangedCallbacks)
    {
        stateCallback(aFlags);
    }

    mThreadHelper->StateChangedCallback(aFlags);

    if (aFlags & OT_CHANGED_THREAD_ROLE)
    {
        otDeviceRole role = GetDeviceRole();
        for (auto &callback : mThreadRoleChangedCallbacks)
        {
            callback(role);
        }

        if (IsAttached() && mJoinReceiver != nullptr)
        {
            otbrLogInfo("Join succeeded");
            auto joinReceiver = TakeCallback(mJoinReceiver);
            SafeInvoke(joinReceiver, OT_ERROR_NONE, "Join succeeded");
        }
    }
}

void RcpHost::Update(MainloopContext &aMainloop)
{
    if (otTaskletsArePending(mInstance))
    {
        aMainloop.mTimeout = ToTimeval(Microseconds::zero());
    }

    otSysMainloopUpdate(mInstance, &aMainloop);
    mCliDaemon.Update(aMainloop);
}

void RcpHost::Process(const MainloopContext &aMainloop)
{
    otTaskletsProcess(mInstance);

    otSysMainloopProcess(mInstance, &aMainloop);

    mCliDaemon.Process(aMainloop);

    if (IsAutoAttachEnabled() && mThreadHelper->TryResumeNetwork() == OT_ERROR_NONE)
    {
        DisableAutoAttach();
    }
}

bool RcpHost::IsAutoAttachEnabled(void)
{
    return mEnableAutoAttach;
}

void RcpHost::DisableAutoAttach(void)
{
    mEnableAutoAttach = false;
}

void RcpHost::PostTimerTask(Milliseconds aDelay, TaskRunner::Task<void> aTask)
{
    mTaskRunner.Post(std::move(aDelay), std::move(aTask));
}

void RcpHost::RegisterResetHandler(std::function<void(void)> aHandler)
{
    mResetHandlers.emplace_back(std::move(aHandler));
}

void RcpHost::AddThreadStateChangedCallback(ThreadStateChangedCallback aCallback)
{
    mThreadStateChangedCallbacks.emplace_back(std::move(aCallback));
}

void RcpHost::AddThreadEnabledStateChangedCallback(ThreadEnabledStateCallback aCallback)
{
    mThreadEnabledStateChangedCallbacks.push_back(aCallback);
}

void RcpHost::AddThreadRoleChangedCallback(ThreadRoleChangedCallback aCallback)
{
    mThreadRoleChangedCallbacks.push_back(aCallback);
}

#if OTBR_ENABLE_BACKBONE_ROUTER
void RcpHost::SetBackboneRouterEnabled(bool aEnabled)
{
    // TODO: Implement this in RCP mode.
    OTBR_UNUSED_VARIABLE(aEnabled);
}

void RcpHost::SetBackboneRouterMulticastListenerCallback(BackboneRouterMulticastListenerCallback aCallback)
{
    // TODO: Implement this in RCP mode.
    OTBR_UNUSED_VARIABLE(aCallback);
}

void RcpHost::SetBackboneRouterStateChangedCallback(BackboneRouterStateChangedCallback aCallback)
{
    // TODO: Implement this in RCP mode.
    OTBR_UNUSED_VARIABLE(aCallback);
}
#endif

void RcpHost::Reset(void)
{
    // A graceful detach requested on the old instance never completes on the new one, so drop
    // its continuations and abort the operations still waiting on the old instance.
    auto pendingJoinReceiver      = TakeCallback(mPendingJoinReceiver);
    auto joinReceiver             = TakeCallback(mJoinReceiver);
    auto leaveReceiver            = TakeCallback(mLeaveReceiver);
    auto setThreadEnabledReceiver = TakeCallback(mSetThreadEnabledReceiver);
    auto migrationReceiver        = TakeCallback(mScheduleMigrationReceiver);

    mDetachGracefullyCallbacks.clear();

    gPlatResetReason = OT_PLAT_RESET_REASON_SOFTWARE;

    CaptureInstanceSettings();

    otSysDeinit();
    mInstance = nullptr;

    Init();
    for (auto &handler : mResetHandlers)
    {
        handler();
    }
    mEnableAutoAttach = true;

    if (mThreadEnabledState == ThreadEnabledState::kStateDisabling)
    {
        UpdateThreadEnabledState(ThreadEnabledState::kStateDisabled);
    }

    SafeInvoke(pendingJoinReceiver, OT_ERROR_ABORT, "Aborted by reset");
    SafeInvoke(joinReceiver, OT_ERROR_ABORT, "Aborted by reset");
    SafeInvoke(leaveReceiver, OT_ERROR_ABORT, "Aborted by reset");
    SafeInvoke(setThreadEnabledReceiver, OT_ERROR_ABORT, "Aborted by reset");
    SafeInvoke(migrationReceiver, OT_ERROR_ABORT, "Aborted by reset");
}

const char *RcpHost::GetThreadVersion(void)
{
    const char *version;

    switch (otThreadGetVersion())
    {
    case kThreadVersion11:
        version = "1.1.1";
        break;
    case kThreadVersion12:
        version = "1.2.0";
        break;
    case kThreadVersion13:
        version = "1.3.0";
        break;
    case kThreadVersion14:
        version = "1.4.0";
        break;
    default:
        otbrLogEmerg("Unexpected thread version %hu", otThreadGetVersion());
        exit(-1);
    }
    return version;
}

static bool noNeedRejoin(const otOperationalDatasetTlvs &aLhs, const otOperationalDatasetTlvs &aRhs)
{
    bool result = false;

    otOperationalDataset lhsDataset;
    otOperationalDataset rhsDataset;

    SuccessOrExit(otDatasetParseTlvs(&aLhs, &lhsDataset));
    SuccessOrExit(otDatasetParseTlvs(&aRhs, &rhsDataset));

    result =
        (lhsDataset.mChannel == rhsDataset.mChannel) &&
        (memcmp(lhsDataset.mNetworkKey.m8, rhsDataset.mNetworkKey.m8, sizeof(lhsDataset.mNetworkKey)) == 0) &&
        (memcmp(lhsDataset.mExtendedPanId.m8, rhsDataset.mExtendedPanId.m8, sizeof(lhsDataset.mExtendedPanId)) == 0);

exit:
    return result;
}

void RcpHost::Join(const otOperationalDatasetTlvs &aActiveOpDatasetTlvs, const AsyncResultReceiver &aReceiver)
{
    otError                  error = OT_ERROR_NONE;
    std::string              errorMsg;
    bool                     receiveResultHere = true;
    otOperationalDatasetTlvs curDatasetTlvs;

    VerifyOrExit(mInstance != nullptr, error = OT_ERROR_INVALID_STATE, errorMsg = "OT is not initialized");
    VerifyOrExit(mThreadEnabledState != ThreadEnabledState::kStateDisabling, error = OT_ERROR_BUSY,
                 errorMsg = "Thread is disabling");
    VerifyOrExit(mThreadEnabledState == ThreadEnabledState::kStateEnabled, error = OT_ERROR_INVALID_STATE,
                 errorMsg = "Thread is not enabled");

    otbrLogInfo("Start joining...");

    if (mPendingJoinReceiver)
    {
        // A graceful detach for an earlier join is pending and will replace the active dataset, so
        // retarget it instead of comparing against the current dataset.
        SetPendingJoin(aActiveOpDatasetTlvs, aReceiver);
        receiveResultHere = false;
        ExitNow();
    }

    error = otDatasetGetActiveTlvs(mInstance, &curDatasetTlvs);
    if (error == OT_ERROR_NONE)
    {
        if (IsAttached() && noNeedRejoin(aActiveOpDatasetTlvs, curDatasetTlvs))
        {
            // Do not leave and re-join if this device has already joined the same network. This can help elimilate
            // unnecessary connectivity and topology disruption and save the time for re-joining. It's more useful for
            // use cases where Thread networks are dynamically brought up and torn down (e.g. Thread on mobile phones).
            SuccessOrExit(error    = otDatasetSetActiveTlvs(mInstance, &aActiveOpDatasetTlvs),
                          errorMsg = "Failed to set Active Operational Dataset");
            errorMsg = "Already Joined the target network";
            ExitNow();
        }

        if (GetDeviceRole() == OT_DEVICE_ROLE_DETACHED && otDatasetIsValid(&curDatasetTlvs, /* aActive */ true) &&
            otDatasetTlvsCompare(&aActiveOpDatasetTlvs, &curDatasetTlvs))
        {
            // Already attaching to the same network; keep attaching without erasing persistent settings.
            auto joinReceiver = TakeCallback(mJoinReceiver);
            mJoinReceiver     = aReceiver;
            SafeInvoke(joinReceiver, OT_ERROR_ABORT, "Join() is aborted");
            receiveResultHere = false;
            ExitNow();
        }
    }

    if (GetDeviceRole() != OT_DEVICE_ROLE_DISABLED)
    {
        SetPendingJoin(aActiveOpDatasetTlvs, aReceiver);
        ThreadDetachGracefully([this] {
            auto pendingJoinReceiver = TakeCallback(mPendingJoinReceiver);

            SafeInvoke(pendingJoinReceiver, OT_ERROR_NONE);
        });
        receiveResultHere = false;
        ExitNow();
    }

    SuccessOrExit(error    = otDatasetSetActiveTlvs(mInstance, &aActiveOpDatasetTlvs),
                  errorMsg = "Failed to set Active Operational Dataset");

    // TODO(b/273160198): check how we can implement join as a child
    SuccessOrExit(error = otIp6SetEnabled(mInstance, true), errorMsg = "Failed to bring up Thread interface");
    SuccessOrExit(error = otThreadSetEnabled(mInstance, true), errorMsg = "Failed to bring up Thread stack");

    // Abort an ongoing join()
    {
        auto joinReceiver = TakeCallback(mJoinReceiver);
        mJoinReceiver     = aReceiver;
        SafeInvoke(joinReceiver, OT_ERROR_ABORT, "Join() is aborted");
    }
    receiveResultHere = false;

exit:
    if (receiveResultHere)
    {
        mTaskRunner.Post([aReceiver, error, errorMsg](void) { SafeInvoke(aReceiver, error, errorMsg); });
    }
}

void RcpHost::SetPendingJoin(const otOperationalDatasetTlvs &aActiveOpDatasetTlvs, const AsyncResultReceiver &aReceiver)
{
    auto supersededReceiver = TakeCallback(mPendingJoinReceiver);

    mPendingJoinReceiver = [aActiveOpDatasetTlvs, aReceiver, this](otError aError, const std::string &aErrorInfo) {
        if (aError != OT_ERROR_NONE)
        {
            SafeInvoke(aReceiver, aError, aErrorInfo);
            return;
        }

        // A graceful detach ends in Mle::Stop(), so the device role is
        // already disabled here and the erase succeeds; the recursive
        // Join() below then takes the direct path. Best-effort, as before
        // this helper reported its result: the join overwrites the
        // dataset right after, so a failed erase changes nothing.
        IgnoreError(ConditionalErasePersistentInfo(true));
        Join(aActiveOpDatasetTlvs, aReceiver);
    };

    SafeInvoke(supersededReceiver, OT_ERROR_ABORT, "Aborted by a newer join operation");
}

void RcpHost::AbortPendingJoin(const std::string &aErrorInfo)
{
    auto pendingJoinReceiver = TakeCallback(mPendingJoinReceiver);

    SafeInvoke(pendingJoinReceiver, OT_ERROR_ABORT, aErrorInfo);
}

void RcpHost::Leave(bool aEraseDataset, const AsyncResultReceiver &aReceiver)
{
    otError     error = OT_ERROR_NONE;
    std::string errorMsg;
    bool        receiveResultHere = true;

    VerifyOrExit(mInstance != nullptr, error = OT_ERROR_INVALID_STATE, errorMsg = "OT is not initialized");
    VerifyOrExit(mThreadEnabledState != ThreadEnabledState::kStateDisabling, error = OT_ERROR_BUSY,
                 errorMsg = "Thread is disabling");

    // Branch on the actual device role, not mThreadEnabledState: when the
    // stack was started outside SetThreadEnabled() (ubus threadstart, ot-ctl)
    // the state machine still says disabled, and taking the shortcut then
    // makes otInstanceErasePersistentInfo() fail silently -- the caller is
    // told the dataset was erased when nothing happened. The role reflects
    // what the stack is really doing.
    if (GetDeviceRole() == OT_DEVICE_ROLE_DISABLED)
    {
        // Keep the state machine in step with the stack: SetThreadEnabled(true)
        // without an active dataset leaves kStateEnabled while the role stays
        // disabled, and a Leave through this shortcut would preserve the lie.
        if (mThreadEnabledState != ThreadEnabledState::kStateDisabled)
        {
            UpdateThreadEnabledState(ThreadEnabledState::kStateDisabled);
        }
        error = ConditionalErasePersistentInfo(aEraseDataset);
        AbortPendingJoin("Aborted by leave/disable operation");
        VerifyOrExit(error == OT_ERROR_NONE, errorMsg = "Failed to erase persistent info");
        ExitNow();
    }

    UpdateThreadEnabledState(ThreadEnabledState::kStateDisabling);

    mLeaveReceiver = aReceiver;
    ThreadDetachGracefully([aEraseDataset, this] { LeaveAfterDetach(aEraseDataset); });
    receiveResultHere = false;

    // Abort only after this leave is registered, in case the aborted receiver re-enters (e.g. Reset()).
    AbortPendingJoin("Aborted by leave/disable operation");

exit:
    if (receiveResultHere)
    {
        mTaskRunner.Post([aReceiver, error, errorMsg](void) { SafeInvoke(aReceiver, error, errorMsg); });
    }
}

void RcpHost::ScheduleMigration(const otOperationalDatasetTlvs &aOpDatasetTlvs, const AsyncResultReceiver aReceiver)
{
    otError     error = OT_ERROR_NONE;
    std::string errorMsg;
    // Value-initialise: otDatasetSendMgmt*Set() serialises whichever
    // fields mComponents says are present, so leaving this indeterminate puts
    // garbage TLVs on the wire and the leader answers Reject.
    otOperationalDataset     emptyDataset{};
    otOperationalDatasetTlvs activeDatasetTlvs;
    otOperationalDatasetTlvs curPendingOpDatasetTlvs;
    bool                     isPendingDataset;
    bool                     isActiveDataset;
    bool                     hasPendingDataset;
    bool                     affectsConnectivity;

    VerifyOrExit(mInstance != nullptr, error = OT_ERROR_INVALID_STATE, errorMsg = "OT is not initialized");

    isPendingDataset = otDatasetIsValid(&aOpDatasetTlvs, /* aActive */ false);
    isActiveDataset  = !isPendingDataset && otDatasetIsValid(&aOpDatasetTlvs, /* aActive */ true);

    if (isPendingDataset || isActiveDataset)
    {
        activeDatasetTlvs = aOpDatasetTlvs;
        IgnoreError(otDatasetRemoveTlv(&activeDatasetTlvs, OT_MESHCOP_TLV_PENDINGTIMESTAMP));
        IgnoreError(otDatasetRemoveTlv(&activeDatasetTlvs, OT_MESHCOP_TLV_DELAYTIMER));
        isActiveDataset = isActiveDataset && (activeDatasetTlvs.mLength == aOpDatasetTlvs.mLength);
    }

    // TODO: check supported channel mask

    VerifyOrExit(isPendingDataset || isActiveDataset, error = OT_ERROR_INVALID_ARGS,
                 errorMsg = "Operational dataset is not valid");

    VerifyOrExit(mThreadEnabledState != ThreadEnabledState::kStateDisabling, error = OT_ERROR_BUSY,
                 errorMsg = "Thread is disabling");
    VerifyOrExit(mThreadEnabledState == ThreadEnabledState::kStateEnabled, error = OT_ERROR_INVALID_STATE,
                 errorMsg = "Thread is disabled");
    // The device is still attached to the old network while a graceful detach for a join is pending.
    VerifyOrExit(!mPendingJoinReceiver, error = OT_ERROR_BUSY, errorMsg = "Join is pending");

    VerifyOrExit(IsAttached(), error = OT_ERROR_INVALID_STATE, errorMsg = "Device is detached");

    VerifyOrExit(mScheduleMigrationReceiver == nullptr, error = OT_ERROR_BUSY,
                 errorMsg = "Another migration is in progress");

    hasPendingDataset   = (otDatasetGetPendingTlvs(mInstance, &curPendingOpDatasetTlvs) == OT_ERROR_NONE);
    affectsConnectivity = otDatasetAffectsConnectivity(mInstance, &aOpDatasetTlvs);

    if (hasPendingDataset || affectsConnectivity)
    {
        otOperationalDatasetTlvs pendingDatasetTlvs = aOpDatasetTlvs;

        if (isActiveDataset)
        {
            uint32_t delayMs = affectsConnectivity ? kDefaultMigrationDelayMs : kMinMigrationDelayMs;

            SuccessOrExit(error = ThreadHelper::ProcessDatasetForMigration(
                              pendingDatasetTlvs, delayMs, hasPendingDataset ? &curPendingOpDatasetTlvs : nullptr),
                          errorMsg = "Operational dataset is not valid");
        }

        SuccessOrExit(error    = otDatasetSendMgmtPendingSet(mInstance, &emptyDataset, pendingDatasetTlvs.mTlvs,
                                                             static_cast<uint8_t>(pendingDatasetTlvs.mLength),
                                                             SendMgmtSetCallback, this),
                      errorMsg = "Failed to send MGMT_PENDING_SET.req");
    }
    else
    {
        SuccessOrExit(error    = otDatasetSendMgmtActiveSet(mInstance, &emptyDataset, activeDatasetTlvs.mTlvs,
                                                            activeDatasetTlvs.mLength, SendMgmtSetCallback, this),
                      errorMsg = "Failed to send MGMT_ACTIVE_SET.req");
    }

exit:
    if (error != OT_ERROR_NONE)
    {
        mTaskRunner.Post([aReceiver, error, errorMsg](void) { SafeInvoke(aReceiver, error, errorMsg); });
    }
    else
    {
        assert(mScheduleMigrationReceiver == nullptr);
        mScheduleMigrationReceiver = aReceiver;
    }
}

void RcpHost::SendMgmtSetCallback(otError aError, void *aContext)
{
    static_cast<RcpHost *>(aContext)->SendMgmtSetCallback(aError);
}

void RcpHost::SendMgmtSetCallback(otError aError)
{
    auto migrationReceiver = TakeCallback(mScheduleMigrationReceiver);
    SafeInvoke(migrationReceiver, aError, "");
}

void RcpHost::SetThreadEnabled(bool aEnabled, const AsyncResultReceiver aReceiver)
{
    otError     error             = OT_ERROR_NONE;
    std::string errorMsg          = "";
    bool        receiveResultHere = true;

    VerifyOrExit(mInstance != nullptr, error = OT_ERROR_INVALID_STATE, errorMsg = "OT is not initialized");
    VerifyOrExit(mThreadEnabledState != ThreadEnabledState::kStateDisabling, error = OT_ERROR_BUSY,
                 errorMsg = "Thread is disabling");

    if (aEnabled)
    {
        otOperationalDatasetTlvs datasetTlvs;

        if (mThreadEnabledState == ThreadEnabledState::kStateEnabled)
        {
            ExitNow();
        }

        if (otDatasetGetActiveTlvs(mInstance, &datasetTlvs) != OT_ERROR_NOT_FOUND && datasetTlvs.mLength > 0 &&
            otThreadGetDeviceRole(mInstance) == OT_DEVICE_ROLE_DISABLED)
        {
            SuccessOrExit(error = otIp6SetEnabled(mInstance, true));
            SuccessOrExit(error = otThreadSetEnabled(mInstance, true));
        }
        UpdateThreadEnabledState(ThreadEnabledState::kStateEnabled);
    }
    else
    {
        UpdateThreadEnabledState(ThreadEnabledState::kStateDisabling);

        ThreadDetachGracefully([this](void) { DisableThreadAfterDetach(); });
        mSetThreadEnabledReceiver = aReceiver;
        receiveResultHere         = false;

        // Abort only after this disable is registered, in case the aborted receiver re-enters (e.g. Reset()).
        AbortPendingJoin("Aborted by leave/disable operation");
    }

exit:
    if (receiveResultHere)
    {
        mTaskRunner.Post([aReceiver, error, errorMsg](void) { SafeInvoke(aReceiver, error, errorMsg); });
    }
}

void RcpHost::GetChannelMasks(const ChannelMasksReceiver &aReceiver, const AsyncResultReceiver &aErrReceiver)
{
    otError  error = OT_ERROR_NONE;
    uint32_t supportedChannelMask;
    uint32_t preferredChannelMask;

    VerifyOrExit(mInstance != nullptr, error = OT_ERROR_INVALID_STATE);

    supportedChannelMask = otLinkGetSupportedChannelMask(mInstance);
    preferredChannelMask = otPlatRadioGetPreferredChannelMask(mInstance);

exit:
    if (error == OT_ERROR_NONE)
    {
        mTaskRunner.Post([aReceiver, supportedChannelMask, preferredChannelMask](void) {
            aReceiver(supportedChannelMask, preferredChannelMask);
        });
    }
    else
    {
        mTaskRunner.Post([aErrReceiver, error](void) { aErrReceiver(error, "OT is not initialized"); });
    }
}

#if OTBR_ENABLE_POWER_CALIBRATION
void RcpHost::SetChannelMaxPowers(const std::vector<ChannelMaxPower> &aChannelMaxPowers,
                                  const AsyncResultReceiver          &aReceiver)
{
    otError     error = OT_ERROR_NONE;
    std::string errorMsg;

    VerifyOrExit(mInstance != nullptr, error = OT_ERROR_INVALID_STATE, errorMsg = "OT is not initialized");

    for (ChannelMaxPower channelMaxPower : aChannelMaxPowers)
    {
        VerifyOrExit((channelMaxPower.mChannel >= OT_RADIO_2P4GHZ_OQPSK_CHANNEL_MIN) &&
                         (channelMaxPower.mChannel <= OT_RADIO_2P4GHZ_OQPSK_CHANNEL_MAX),
                     error = OT_ERROR_INVALID_ARGS, errorMsg = "The channel is invalid");
    }

    for (ChannelMaxPower channelMaxPower : aChannelMaxPowers)
    {
        otbrLogInfo("Set channel max power: channel=%u, maxPower=%u", static_cast<uint32_t>(channelMaxPower.mChannel),
                    static_cast<uint32_t>(channelMaxPower.mMaxPower));
        SuccessOrExit(error = otPlatRadioSetChannelTargetPower(
                          mInstance, static_cast<uint8_t>(channelMaxPower.mChannel), channelMaxPower.mMaxPower),
                      errorMsg = "Failed to set channel max power");
    }

exit:
    mTaskRunner.Post([aReceiver, error, errorMsg](void) { aReceiver(error, errorMsg); });
}
#endif // OTBR_ENABLE_POWER_CALIBRATION

void RcpHost::ThreadDetachGracefully(const DetachGracefullyCallback &aCallback)
{
    mDetachGracefullyCallbacks.push_back(aCallback);

    // Ignores the OT_ERROR_BUSY error if a detach has already been requested
    OT_UNUSED_VARIABLE(otThreadDetachGracefully(mInstance, ThreadDetachGracefullyCallback, this));
}

void RcpHost::ThreadDetachGracefullyCallback(void *aContext)
{
    static_cast<RcpHost *>(aContext)->ThreadDetachGracefullyCallback();
}

void RcpHost::ThreadDetachGracefullyCallback(void)
{
    std::vector<DetachGracefullyCallback> callbacks;

    callbacks.swap(mDetachGracefullyCallbacks);
    auto joinReceiver      = TakeCallback(mJoinReceiver);
    auto migrationReceiver = TakeCallback(mScheduleMigrationReceiver);

    SafeInvoke(joinReceiver, OT_ERROR_ABORT, "Aborted by leave/disable operation");
    SafeInvoke(migrationReceiver, OT_ERROR_ABORT, "Aborted by leave/disable operation");

    for (auto &callback : callbacks)
    {
        callback();
    }
}

void RcpHost::LeaveAfterDetach(bool aEraseDataset)
{
    otError     error = OT_ERROR_NONE;
    std::string errorMsg;

    // A graceful detach ends in Mle::Stop(): the device role is disabled here, but the
    // Thread interface is still up and MLE's socket still open. Bring the stack down the
    // way SetThreadEnabled(false) does, so a Leave ends in the same state a disable does
    // and kStateDisabled below describes the stack, then erase.
    SuccessOrExit(error = otThreadSetEnabled(mInstance, false), errorMsg = "Failed to disable Thread stack");
    SuccessOrExit(error = otIp6SetEnabled(mInstance, false), errorMsg = "Failed to disable Thread interface");

    UpdateThreadEnabledState(ThreadEnabledState::kStateDisabled);

    SuccessOrExit(error = ConditionalErasePersistentInfo(aEraseDataset), errorMsg = "Failed to erase persistent info");

exit:
    // Leave() moved the state machine to kStateDisabling; leaving it there would answer every
    // later call with OT_ERROR_BUSY.
    if (mThreadEnabledState == ThreadEnabledState::kStateDisabling)
    {
        UpdateThreadEnabledState(ThreadEnabledState::kStateDisabled);
    }

    auto receiver = TakeCallback(mLeaveReceiver);
    SafeInvoke(receiver, error, errorMsg);
}

otError RcpHost::ConditionalErasePersistentInfo(bool aErase)
{
    otError error = OT_ERROR_NONE;

    VerifyOrExit(aErase);
    SuccessOrExit(error = otInstanceErasePersistentInfo(mInstance),
                  otbrLogWarning("Failed to erase persistent info: %s", otThreadErrorToString(error)));

    // The erase bypasses OpenThread's state-change mechanism, so
    // subscribers would go on serving the erased datasets from their
    // caches; report it as the dataset change it is.
    HandleStateChanged(OT_CHANGED_ACTIVE_DATASET | OT_CHANGED_PENDING_DATASET);

exit:
    return error;
}

void RcpHost::DisableThreadAfterDetach(void)
{
    otError     error = OT_ERROR_NONE;
    std::string errorMsg;

    SuccessOrExit(error = otThreadSetEnabled(mInstance, false), errorMsg = "Failed to disable Thread stack");
    SuccessOrExit(error = otIp6SetEnabled(mInstance, false), errorMsg = "Failed to disable Thread interface");

    UpdateThreadEnabledState(ThreadEnabledState::kStateDisabled);

exit:
    auto receiver = TakeCallback(mSetThreadEnabledReceiver);
    SafeInvoke(receiver, error, errorMsg);
}

void RcpHost::SetCountryCode(const std::string &aCountryCode, const AsyncResultReceiver &aReceiver)
{
    static constexpr int kCountryCodeLength = 2;
    otError              error              = OT_ERROR_NONE;
    std::string          errorMsg;
    uint16_t             countryCode;

    VerifyOrExit((aCountryCode.length() == kCountryCodeLength) && isalpha(aCountryCode[0]) && isalpha(aCountryCode[1]),
                 error = OT_ERROR_INVALID_ARGS, errorMsg = "The country code is invalid");

    otbrLogInfo("Set country code: %c%c", aCountryCode[0], aCountryCode[1]);
    VerifyOrExit(mInstance != nullptr, error = OT_ERROR_INVALID_STATE, errorMsg = "OT is not initialized");

    countryCode = static_cast<uint16_t>((aCountryCode[0] << 8) | aCountryCode[1]);
    SuccessOrExit(error = otLinkSetRegion(mInstance, countryCode), errorMsg = "Failed to set the country code");

exit:
    mTaskRunner.Post([aReceiver, error, errorMsg](void) { aReceiver(error, errorMsg); });
}

bool RcpHost::IsAttached(void)
{
    otDeviceRole role = GetDeviceRole();

    return role == OT_DEVICE_ROLE_CHILD || role == OT_DEVICE_ROLE_ROUTER || role == OT_DEVICE_ROLE_LEADER;
}

void RcpHost::UpdateThreadEnabledState(ThreadEnabledState aState)
{
    mThreadEnabledState = aState;

    for (auto &callback : mThreadEnabledStateChangedCallbacks)
    {
        callback(mThreadEnabledState);
    }
}

void RcpHost::HandleMeshCoPServiceChanged(void *aContext)
{
    static_cast<RcpHost *>(aContext)->HandleMeshCoPServiceChanged();
}

void RcpHost::HandleMeshCoPServiceChanged(void)
{
    otBorderAgentMeshCoPServiceTxtData txtData;

    VerifyOrExit(mBorderAgentMeshCoPServiceChangedCallback != nullptr);

    if (otBorderAgentGetMeshCoPServiceTxtData(mInstance, &txtData) != OT_ERROR_NONE)
    {
        otbrLogWarning("Failed to read MeshCoP Service TXT Data");
    }
    else
    {
        mBorderAgentMeshCoPServiceChangedCallback(otBorderAgentIsActive(mInstance), otBorderAgentGetUdpPort(mInstance),
                                                  txtData.mData, txtData.mLength);
    }

exit:
    return;
}

void RcpHost::SetBorderAgentMeshCoPServiceChangedCallback(BorderAgentMeshCoPServiceChangedCallback aCallback)
{
    mBorderAgentMeshCoPServiceChangedCallback = std::move(aCallback);
}

void RcpHost::HandleEpskcStateChanged(void *aContext)
{
    static_cast<RcpHost *>(aContext)->HandleEpskcStateChanged();
}

void RcpHost::HandleEpskcStateChanged(void)
{
    otBorderAgentEphemeralKeyState epskcState = otBorderAgentEphemeralKeyGetState(mInstance);
    uint16_t                       port       = otBorderAgentEphemeralKeyGetUdpPort(mInstance);

    for (auto callback : mEphemeralKeyStateChangedCallbacks)
    {
        callback(epskcState, port);
    }
}

otbrError RcpHost::UdpForward(const uint8_t      *aUdpPayload,
                              uint16_t            aLength,
                              const otIp6Address &aRemoteAddr,
                              uint16_t            aRemotePort,
                              const UdpProxy     &aUdpProxy)
{
    OTBR_UNUSED_VARIABLE(aUdpPayload);
    OTBR_UNUSED_VARIABLE(aLength);
    OTBR_UNUSED_VARIABLE(aRemoteAddr);
    OTBR_UNUSED_VARIABLE(aRemotePort);
    OTBR_UNUSED_VARIABLE(aUdpProxy);

    return OTBR_ERROR_NOT_IMPLEMENTED;
}

void RcpHost::AddEphemeralKeyStateChangedCallback(EphemeralKeyStateChangedCallback aCallback)
{
    mEphemeralKeyStateChangedCallbacks.push_back(aCallback);
}

#if OTBR_ENABLE_BORDER_AGENT && !OTBR_ENABLE_BORDER_AGENT_MESHCOP_SERVICE
void RcpHost::SetBorderAgentVendorTxtData(const std::vector<uint8_t> &aVendorTxtData)
{
    VerifyOrExit(mInstance != nullptr);
    otBorderAgentSetVendorTxtData(mInstance, aVendorTxtData.data(), static_cast<uint16_t>(aVendorTxtData.size()));
    mBorderAgentVendorTxtData      = aVendorTxtData;
    mIsBorderAgentVendorTxtDataSet = true;
exit:
    return;
}

otError RcpHost::SetBorderAgentMeshCoPServiceBaseName(const char *aBaseName)
{
    otError error = OT_ERROR_NONE;

    VerifyOrExit(mInstance != nullptr, error = OT_ERROR_INVALID_STATE);
    SuccessOrExit(error = otBorderAgentSetMeshCoPServiceBaseName(mInstance, aBaseName));
    mBorderAgentMeshCoPServiceBaseName      = aBaseName;
    mIsBorderAgentMeshCoPServiceBaseNameSet = true;
exit:
    return error;
}
#endif

#ifndef OTBR_VENDOR_NAME
otError RcpHost::SetVendorName(const char *aVendorName)
{
    otError error = OT_ERROR_NONE;
    VerifyOrExit(mInstance != nullptr, error = OT_ERROR_INVALID_STATE);
    SuccessOrExit(error = otThreadSetVendorName(mInstance, aVendorName));
    // The core applies a null name as an empty one: cache what it applied.
    mVendorName      = (aVendorName != nullptr) ? aVendorName : "";
    mIsVendorNameSet = true;
exit:
    return error;
}
#endif

#ifndef OTBR_PRODUCT_NAME
otError RcpHost::SetVendorModel(const char *aVendorModel)
{
    otError error = OT_ERROR_NONE;
    VerifyOrExit(mInstance != nullptr, error = OT_ERROR_INVALID_STATE);
    SuccessOrExit(error = otThreadSetVendorModel(mInstance, aVendorModel));
    // The core applies a null model as an empty one: cache what it applied.
    mVendorModel      = (aVendorModel != nullptr) ? aVendorModel : "";
    mIsVendorModelSet = true;
exit:
    return error;
}
#endif

#if OTBR_ENABLE_MDNS_OPENTHREAD
// Returns whether `aName` is the local host name that the mDNS module generates from `aExtAddress`: "ot<extaddr>",
// or that name followed by "-<number>", which is how a generated name is renamed to resolve a name conflict.
static bool IsGeneratedMdnsLocalHostName(const char *aName, const otExtAddress &aExtAddress)
{
    bool        isGenerated   = false;
    std::string generatedName = "ot";

    for (uint8_t byte : aExtAddress.m8)
    {
        char hex[sizeof("00")];

        snprintf(hex, sizeof(hex), "%02x", byte);
        generatedName += hex;
    }

    VerifyOrExit(strncmp(aName, generatedName.c_str(), generatedName.size()) == 0);
    aName += generatedName.size();

    if (*aName != '\0')
    {
        VerifyOrExit(*aName == '-');
        aName++;
        VerifyOrExit(*aName != '\0');

        for (; *aName != '\0'; aName++)
        {
            VerifyOrExit(*aName >= '0' && *aName <= '9');
        }
    }

    isGenerated = true;

exit:
    return isGenerated;
}
#endif

void RcpHost::CaptureInstanceSettings(void)
{
    // The settings below describe how this border router is deployed, not the Thread network it serves. They have
    // no setter in this class to cache them: they are applied to the OpenThread instance directly, e.g. through the
    // CLI or D-Bus. Read them from the instance that `Reset()` is about to replace, so that
    // `ReapplyInstanceSettings()` can apply them to the new one.
#if OTBR_ENABLE_NAT64
    mIsNat64Enabled = otNat64GetTranslatorState(mInstance) != OT_NAT64_STATE_DISABLED;
#endif
#if OTBR_ENABLE_DNS_UPSTREAM_QUERY
    mIsDnsUpstreamQueryEnabled = otDnssdUpstreamQueryIsEnabled(mInstance);
#endif
#if OTBR_ENABLE_DHCP6_PD && OTBR_ENABLE_BORDER_ROUTING
    mIsDhcp6PdEnabled = otBorderRoutingDhcp6PdGetState(mInstance) != OT_BORDER_ROUTING_DHCP6_PD_STATE_DISABLED;
#endif
#if OTBR_ENABLE_TREL
    mIsTrelEnabled = otTrelIsEnabled(mInstance);
#endif
#if OTBR_ENABLE_LINK_METRICS_TELEMETRY
    mIsLinkMetricsManagerEnabled = otLinkMetricsManagerIsEnabled(mInstance);
#endif

#if OTBR_ENABLE_MDNS_OPENTHREAD
    {
        const char         *localHostName = otMdnsGetLocalHostName(mInstance);
        const otExtAddress *extAddress    = otLinkGetExtendedAddress(mInstance);

        mIsMdnsEnabled = otMdnsIsEnabled(mInstance);
#if OTBR_ENABLE_BORDER_ROUTING
        mIsMdnsAutoEnableMode = otMdnsGetAutoEnableMode(mInstance);
#endif

        // The mDNS module generates its default local host name from the extended address, and does so again for
        // the new instance, whose extended address differs after a factory reset. Any other name was set
        // explicitly.
        mIsMdnsLocalHostNameSet = (localHostName != nullptr) && (extAddress != nullptr) &&
                                  !IsGeneratedMdnsLocalHostName(localHostName, *extAddress);
        mMdnsLocalHostName = mIsMdnsLocalHostNameSet ? localHostName : "";
    }
#endif

    mAreInstanceSettingsCaptured = true;
}

void RcpHost::ReapplyInstanceSettings(void)
{
    // `Reset()` replaces the OpenThread instance. Apply the settings made on the previous instance to the new one,
    // so that they survive a reset (e.g. a factory reset requested through REST or D-Bus) instead of reverting to
    // the defaults: the vendor name and model and the MeshCoP service identity cached by the setters above, and
    // the settings read from the previous instance by `CaptureInstanceSettings()`.
#ifndef OTBR_VENDOR_NAME
    if (mIsVendorNameSet)
    {
        ThreadHelper::LogOpenThreadResult("Re-apply vendor name",
                                          otThreadSetVendorName(mInstance, mVendorName.c_str()));
    }
#endif
#ifndef OTBR_PRODUCT_NAME
    if (mIsVendorModelSet)
    {
        ThreadHelper::LogOpenThreadResult("Re-apply vendor model",
                                          otThreadSetVendorModel(mInstance, mVendorModel.c_str()));
    }
#endif
#if OTBR_ENABLE_BORDER_AGENT && !OTBR_ENABLE_BORDER_AGENT_MESHCOP_SERVICE
    if (mIsBorderAgentMeshCoPServiceBaseNameSet)
    {
        ThreadHelper::LogOpenThreadResult(
            "Re-apply Border Agent MeshCoP service base name",
            otBorderAgentSetMeshCoPServiceBaseName(mInstance, mBorderAgentMeshCoPServiceBaseName.c_str()));
    }
    if (mIsBorderAgentVendorTxtDataSet)
    {
        otBorderAgentSetVendorTxtData(mInstance, mBorderAgentVendorTxtData.data(),
                                      static_cast<uint16_t>(mBorderAgentVendorTxtData.size()));
    }
#endif

    VerifyOrExit(mAreInstanceSettingsCaptured);

#if OTBR_ENABLE_NAT64
    otNat64SetEnabled(mInstance, mIsNat64Enabled);
#endif
#if OTBR_ENABLE_DNS_UPSTREAM_QUERY
    otDnssdUpstreamQuerySetEnabled(mInstance, mIsDnsUpstreamQueryEnabled);
#endif
#if OTBR_ENABLE_DHCP6_PD && OTBR_ENABLE_BORDER_ROUTING
    otBorderRoutingDhcp6PdSetEnabled(mInstance, mIsDhcp6PdEnabled);
#endif
#if OTBR_ENABLE_TREL
    otTrelSetEnabled(mInstance, mIsTrelEnabled);
#endif
#if OTBR_ENABLE_LINK_METRICS_TELEMETRY
    otLinkMetricsManagerSetEnabled(mInstance, mIsLinkMetricsManagerEnabled);
#endif

#if OTBR_ENABLE_MDNS_OPENTHREAD
    {
        // The platform has an infrastructure interface only with one of these features.
#if OTBR_ENABLE_BORDER_ROUTING || OTBR_ENABLE_BACKBONE_ROUTER
        uint32_t infraIfIndex = otSysGetInfraNetifIndex();
#else
        uint32_t infraIfIndex = 0;
#endif

        if (mIsMdnsLocalHostNameSet)
        {
            // The local host name can only be set while the mDNS module is disabled, and the new instance may
            // have enabled it already (auto-enable mode).
            if (otMdnsIsEnabled(mInstance))
            {
                ThreadHelper::LogOpenThreadResult("Disable mDNS to re-apply its local host name",
                                                  otMdnsSetEnabled(mInstance, false, infraIfIndex));
            }

            ThreadHelper::LogOpenThreadResult("Re-apply mDNS local host name",
                                              otMdnsSetLocalHostName(mInstance, mMdnsLocalHostName.c_str()));
        }

        if (mIsMdnsAutoEnableMode)
        {
#if OTBR_ENABLE_BORDER_ROUTING
            // The mDNS module follows the infrastructure interface on its own.
            otMdnsSetAutoEnableMode(mInstance, true);
#endif
        }
        else if (!mIsMdnsEnabled || infraIfIndex != 0)
        {
            // An explicit request also takes the mDNS module out of the auto-enable mode.
            ThreadHelper::LogOpenThreadResult("Re-apply mDNS state",
                                              otMdnsSetEnabled(mInstance, mIsMdnsEnabled, infraIfIndex));
        }
        else
        {
            otbrLogWarning("Failed to re-enable mDNS: no infrastructure interface");
        }
    }
#endif

exit:
    return;
}

void RcpHost::SetUdpForwardToHostCallback(UdpForwardToHostCallback aCallback)
{
    OTBR_UNUSED_VARIABLE(aCallback);
}

/*
 * Provide, if required an "otPlatLog()" function
 */
extern "C" void otPlatLog(otLogLevel aLogLevel, otLogRegion aLogRegion, const char *aFormat, ...)
{
    OT_UNUSED_VARIABLE(aLogRegion);

    otbrLogLevel otbrLogLevel = RcpHost::ConvertToOtbrLogLevel(aLogLevel);

    va_list ap;
    va_start(ap, aFormat);
    otbrLogvNoFilter(otbrLogLevel, aFormat, ap);
    va_end(ap);
}

extern "C" void otPlatLogHandleLogLevelChanged(otInstance *aInstance, otLogLevel aLogLevel)
{
    OTBR_UNUSED_VARIABLE(aInstance);

    otbrLogSetLevel(RcpHost::ConvertToOtbrLogLevel(aLogLevel));
    otbrLogInfo("OpenThread log level changed to %d", aLogLevel);
}

extern "C" void otPlatLogHandleLevelChanged(otLogLevel aLogLevel)
{
    otbrLogSetLevel(RcpHost::ConvertToOtbrLogLevel(aLogLevel));
}

otbrError RcpHost::InputCommandLine(const char *aLine)
{
    otbrError error = OTBR_ERROR_NONE;
    char      line[CliDaemon::kCliMaxLineLength];
    size_t    len = strlen(aLine);

    if (len > sizeof(line) - 1)
    {
        errno = ENOMEM;
        ExitNow(error = OTBR_ERROR_ERRNO);
    }

    memcpy(line, aLine, len + 1);
    otCliInputLine(line);

exit:
    return error;
}

} // namespace Host
} // namespace otbr
