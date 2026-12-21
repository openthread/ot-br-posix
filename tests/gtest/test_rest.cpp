/*
 *    Copyright (c) 2025, The OpenThread Authors.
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

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <cJSON.h>

#include <openthread/dataset.h>
#include <openthread/dataset_ftd.h>
#include <openthread/ip6.h>
#include <openthread/link.h>
#include <openthread/mesh_diag.h>
#include <openthread/message.h>
#include <openthread/netdiag.h>
#include <openthread/thread.h>

#include "common/mainloop.hpp"
#include "common/mainloop_manager.hpp"
#include "host/rcp_host.hpp"
#include "rest/actions/energy_scan.hpp"
#include "rest/actions/network_diagnostic.hpp"
#include "rest/actions/reset_diagnostic_counters.hpp"
#include "rest/actions_list.hpp"
#include "rest/network_diag_handler.hpp"
#include "rest/rest_devices_coll.hpp"
#include "rest/rest_diagnostics_coll.hpp"
#include "rest/rest_server_common.hpp"
#include "rest/services.hpp"
#include "utils/hex.hpp"
#include "utils/string_utils.hpp"

#include "fake_platform.hpp"

namespace otbr {
namespace rest {

static void MainloopProcessUntil(otbr::MainloopContext    &aMainloop,
                                 uint32_t                  aTimeoutSec,
                                 std::function<bool(void)> aCondition)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(aTimeoutSec);

    while (!aCondition())
    {
        otbr::MainloopManager::GetInstance().Update(aMainloop);
        otbr::MainloopManager::GetInstance().Process(aMainloop);

        if (std::chrono::steady_clock::now() > deadline)
        {
            break;
        }
    }
}

class RestNetworkDiagTest : public testing::Test
{
protected:
    void SetUp() override
    {
        mHost.reset(new otbr::Host::RcpHost("wpan0", std::vector<const char *>(), /* aBackboneInterfaceName */ "",
                                            /* aDryRun */ false, /* aEnableAutoAttach */ false, /* aDataPath */ "",
                                            /* aDaemonMode */ 0));
        mHost->Init();

        otInstance *instance = ot::FakePlatform::CurrentInstance();
        ASSERT_NE(instance, nullptr);

        otOperationalDataset     dataset;
        otOperationalDatasetTlvs datasetTlvs;
        EXPECT_EQ(otDatasetCreateNewNetwork(instance, &dataset), OT_ERROR_NONE);
        otDatasetConvertToTlvs(&dataset, &datasetTlvs);
        EXPECT_EQ(otDatasetSetActiveTlvs(instance, &datasetTlvs), OT_ERROR_NONE);
        EXPECT_EQ(otIp6SetEnabled(instance, true), OT_ERROR_NONE);
        EXPECT_EQ(otThreadSetEnabled(instance, true), OT_ERROR_NONE);

        MainloopProcessUntil(mMainloop, 2, [this]() { return mHost->GetDeviceRole() == OT_DEVICE_ROLE_LEADER; });
        ASSERT_EQ(mHost->GetDeviceRole(), OT_DEVICE_ROLE_LEADER);

        mServices.reset(new Services());
        mServices->Init(instance);

        RegisterSelfDevice();
    }

    void TearDown() override
    {
        mServices.reset();
        if (mHost)
        {
            mHost->Deinit();
            mHost.reset();
        }
    }

    otInstance *GetInstance() const { return ot::FakePlatform::CurrentInstance(); }

    NetworkDiagHandler &GetDiagHandler() { return mServices->GetNetworkDiagHandler(); }

    auto &GetDiagSet() { return GetDiagHandler().mDiagSet; }

    auto &GetChildTables() { return GetDiagHandler().mChildTables; }

    auto &GetChildIps() { return GetDiagHandler().mChildIps; }

    auto &GetRouterNeighbors() { return GetDiagHandler().mRouterNeighbors; }

    void SetFinishedState()
    {
        GetDiagHandler().mRequestState          = NetworkDiagHandler::RequestState::kDone;
        GetDiagHandler().mDiagQueryRequestState = NetworkDiagHandler::RequestState::kDone;
    }

    void SetWaitingSingleRequestState(Seconds aTimeout, std::chrono::steady_clock::time_point aStartTime)
    {
        GetDiagHandler().mIsDiscoveryRequest     = false;
        GetDiagHandler().mIsMulticastRequest     = false;
        GetDiagHandler().mDiagGetRequestInFlight = true;
        GetDiagHandler().mTimeout                = aStartTime + aTimeout;
        GetDiagHandler().mTimeLastAttempt        = aStartTime;
        GetDiagHandler().mRequestStartTime       = aStartTime;
        GetDiagHandler().mMaxRetries             = 1;
        GetDiagHandler().mRetries                = 1;
        GetDiagHandler().mDiagReqTlvs[0]         = OT_NETWORK_DIAGNOSTIC_TLV_EXT_ADDRESS;
        GetDiagHandler().mDiagReqTlvs[1]         = OT_NETWORK_DIAGNOSTIC_TLV_SHORT_ADDRESS;
        GetDiagHandler().mDiagReqTlvsCount       = 2;
        GetDiagHandler().mRequestState           = NetworkDiagHandler::RequestState::kWaiting;
        GetDiagHandler().mDiagQueryRequestState  = NetworkDiagHandler::RequestState::kDone;
    }

    void SetRequestTimeout(std::chrono::steady_clock::time_point aTimeout) { GetDiagHandler().mTimeout = aTimeout; }

    void SetTimeLastAttempt(std::chrono::steady_clock::time_point aTime) { GetDiagHandler().mTimeLastAttempt = aTime; }

    void SetRequestIp6Address(const otIp6Address &aAddress) { GetDiagHandler().mIp6address = aAddress; }

    using RequestState = NetworkDiagHandler::RequestState;

    RequestState GetRequestState() const { return GetDiagHandler().mRequestState; }

    RequestState GetDiagQueryRequestState() const { return GetDiagHandler().mDiagQueryRequestState; }

    uint8_t GetRetries() const { return GetDiagHandler().mRetries; }

    uint8_t GetMaxRetries() const { return GetDiagHandler().mMaxRetries; }

    bool IsDiagGetRequestInFlight() const { return GetDiagHandler().mDiagGetRequestInFlight; }

    uint16_t GetCoapQueueCount() const
    {
        otBufferInfo info = {};
        otMessageGetBufferInfo(GetInstance(), &info);
        return info.mCoapQueue.mNumMessages;
    }

    void InvokeDiagnosticResponseHandler(otError aError, const otMessage *aMessage, const otMessageInfo *aMessageInfo)
    {
        GetDiagHandler().DiagnosticResponseHandler(aError, aMessage, aMessageInfo);
    }

    void InvokeMeshChildTableResponseHandler(otError aError, const otMeshDiagChildEntry *aChildEntry)
    {
        GetDiagHandler().MeshChildTableResponseHandler(aError, aChildEntry);
    }

    void InvokeMeshChildIp6AddrResponseHandler(otError                    aError,
                                               uint16_t                   aChildRloc16,
                                               otMeshDiagIp6AddrIterator *aIterator)
    {
        GetDiagHandler().MeshChildIp6AddrResponseHandler(aError, aChildRloc16, aIterator);
    }

    void InvokeMeshRouterNeighborsResponseHandler(otError aError, const otMeshDiagRouterNeighborEntry *aNeighborEntry)
    {
        GetDiagHandler().MeshRouterNeighborsResponseHandler(aError, aNeighborEntry);
    }

    static std::string Ip6AddressToString(const otIp6Address &aAddress)
    {
        char buf[OT_IP6_ADDRESS_STRING_SIZE];
        otIp6AddressToString(&aAddress, buf, sizeof(buf));
        return std::string(buf);
    }

    std::string GetSelfMlEidString() const { return Ip6AddressToString(*otThreadGetMeshLocalEid(GetInstance())); }

    std::string GetSelfRlocIp6String() const { return Ip6AddressToString(*otThreadGetRloc(GetInstance())); }

    std::string GetSelfLinkLocalString() const
    {
        return Ip6AddressToString(*otThreadGetLinkLocalIp6Address(GetInstance()));
    }

    std::string MakeMeshLocalIp6String(const char *aIidHex) const
    {
        const otMeshLocalPrefix *mlPrefix = otThreadGetMeshLocalPrefix(GetInstance());
        otIp6Address             addr     = {};

        EXPECT_NE(mlPrefix, nullptr);
        memcpy(addr.mFields.m8, mlPrefix->m8, sizeof(mlPrefix->m8));
        EXPECT_EQ(str_to_m8(&addr.mFields.m8[8], aIidHex, OT_IP6_IID_SIZE), OT_ERROR_NONE);
        return Ip6AddressToString(addr);
    }

    void SeedRetainedSubTables(uint16_t aRloc16)
    {
        GetChildTables()[aRloc16]     = NetworkDiagHandler::RouterChildTable{};
        GetChildIps()[aRloc16]        = NetworkDiagHandler::RouterChildIp6Addrs{};
        GetRouterNeighbors()[aRloc16] = NetworkDiagHandler::RouterNeighbors{};
    }

    std::chrono::steady_clock::time_point GetRequestStartTime() const { return GetDiagHandler().mRequestStartTime; }

    const NetworkDiagHandler &GetDiagHandler() const { return mServices->GetNetworkDiagHandler(); }

    void ProcessDiagHandler() { GetDiagHandler().Process(); }

    void RegisterSelfDevice()
    {
        otInstance         *instance = GetInstance();
        const otExtAddress *extAddr  = otLinkGetExtendedAddress(instance);
        const otIp6Address *mlEid    = otThreadGetMeshLocalEid(instance);
        std::string extAddrStr = StringUtils::ToLowercase(otbr::Utils::Bytes2Hex(extAddr->m8, OT_EXT_ADDRESS_SIZE));
        DeviceInfo  deviceInfo = {};

        deviceInfo.mExtAddress = *extAddr;
        memcpy(&deviceInfo.mMlEidIid, &mlEid->mFields.m8[8], sizeof(deviceInfo.mMlEidIid));

        GetDiagHandler().SetDeviceItemAttributes(extAddrStr, deviceInfo);
    }

    std::string GetSelfExtAddrString() const
    {
        const otExtAddress *extAddr = otLinkGetExtendedAddress(GetInstance());
        return StringUtils::ToLowercase(otbr::Utils::Bytes2Hex(extAddr->m8, OT_EXT_ADDRESS_SIZE));
    }

    std::string GetSelfRlocHexString(bool aWithPrefix = true) const
    {
        uint16_t rloc16 = otThreadGetRloc16(GetInstance());
        char     buf[8];
        snprintf(buf, sizeof(buf), aWithPrefix ? "0x%04x" : "00%04x", rloc16);
        return std::string(buf);
    }

    std::string GetSelfMlEidIidString() const
    {
        const otIp6Address *mlEid = otThreadGetMeshLocalEid(GetInstance());
        return StringUtils::ToLowercase(otbr::Utils::Bytes2Hex(&mlEid->mFields.m8[8], OT_EXT_ADDRESS_SIZE));
    }

    static DiagInfo MakeDiagInfo(uint16_t                              aRloc16,
                                 const otExtAddress                   &aExtAddr,
                                 const otIp6Address                   *aPeerAddr,
                                 const std::vector<otIp6Address>      &aIp6Addrs,
                                 std::chrono::steady_clock::time_point aStartTime)
    {
        DiagInfo         info = {};
        otNetworkDiagTlv tlv  = {};

        info.mStartTime = aStartTime;
        if (aPeerAddr != nullptr)
        {
            info.mPeerAddr = *aPeerAddr;
        }

        tlv.mType             = OT_NETWORK_DIAGNOSTIC_TLV_EXT_ADDRESS;
        tlv.mData.mExtAddress = aExtAddr;
        info.mDiagContent.push_back(tlv);

        tlv               = {};
        tlv.mType         = OT_NETWORK_DIAGNOSTIC_TLV_SHORT_ADDRESS;
        tlv.mData.mAddr16 = aRloc16;
        info.mDiagContent.push_back(tlv);

        if (!aIp6Addrs.empty())
        {
            tlv                           = {};
            tlv.mType                     = OT_NETWORK_DIAGNOSTIC_TLV_IP6_ADDR_LIST;
            tlv.mData.mIp6AddrList.mCount = static_cast<uint8_t>(aIp6Addrs.size());
            for (size_t i = 0; i < aIp6Addrs.size() && i < OT_NETWORK_BASE_TLV_MAX_LENGTH / OT_IP6_ADDRESS_SIZE; ++i)
            {
                tlv.mData.mIp6AddrList.mList[i] = aIp6Addrs[i];
            }
            info.mDiagContent.push_back(tlv);
        }

        return info;
    }

    static cJSON *BuildNetworkDiagnosticActionRequest(const std::string              &aDestination,
                                                      const std::string              &aDestinationType,
                                                      uint32_t                        aTimeoutSec = 5,
                                                      const std::vector<std::string> &aTypes = {"extAddress", "rloc16"})
    {
        cJSON *root       = cJSON_CreateObject();
        cJSON *attributes = cJSON_CreateObject();
        cJSON *types      = cJSON_CreateArray();

        cJSON_AddItemToObject(root, "type", cJSON_CreateString("getNetworkDiagnosticTask"));
        cJSON_AddItemToObject(attributes, "destination", cJSON_CreateString(aDestination.c_str()));
        if (!aDestinationType.empty())
        {
            cJSON_AddItemToObject(attributes, "destinationType", cJSON_CreateString(aDestinationType.c_str()));
        }
        for (const auto &type : aTypes)
        {
            cJSON_AddItemToArray(types, cJSON_CreateString(type.c_str()));
        }
        cJSON_AddItemToObject(attributes, "types", types);
        cJSON_AddItemToObject(attributes, "timeout", cJSON_CreateNumber(aTimeoutSec));
        cJSON_AddItemToObject(root, "attributes", attributes);

        return root;
    }

    static cJSON *BuildResetDiagCountersActionRequest(const std::string &aDestination,
                                                      const std::string &aDestinationType,
                                                      uint32_t           aTimeoutSec = 5)
    {
        cJSON *root       = cJSON_CreateObject();
        cJSON *attributes = cJSON_CreateObject();
        cJSON *types      = cJSON_CreateArray();

        cJSON_AddItemToObject(root, "type", cJSON_CreateString("resetNetworkDiagCounterTask"));
        if (!aDestination.empty())
        {
            cJSON_AddItemToObject(attributes, "destination", cJSON_CreateString(aDestination.c_str()));
        }
        if (!aDestinationType.empty())
        {
            cJSON_AddItemToObject(attributes, "destinationType", cJSON_CreateString(aDestinationType.c_str()));
        }
        cJSON_AddItemToArray(types, cJSON_CreateString("macCounters"));
        cJSON_AddItemToObject(attributes, "types", types);
        cJSON_AddItemToObject(attributes, "timeout", cJSON_CreateNumber(aTimeoutSec));
        cJSON_AddItemToObject(root, "attributes", attributes);

        return root;
    }

    static cJSON *BuildEnergyScanActionRequest(const std::string &aDestination,
                                               const std::string &aDestinationType,
                                               uint32_t           aTimeoutSec = 5)
    {
        cJSON *root        = cJSON_CreateObject();
        cJSON *attributes  = cJSON_CreateObject();
        cJSON *channelMask = cJSON_CreateArray();

        cJSON_AddItemToObject(root, "type", cJSON_CreateString("getEnergyScanTask"));
        cJSON_AddItemToObject(attributes, "destination", cJSON_CreateString(aDestination.c_str()));
        if (!aDestinationType.empty())
        {
            cJSON_AddItemToObject(attributes, "destinationType", cJSON_CreateString(aDestinationType.c_str()));
        }
        cJSON_AddItemToArray(channelMask, cJSON_CreateNumber(11));
        cJSON_AddItemToObject(attributes, "channelMask", channelMask);
        cJSON_AddItemToObject(attributes, "count", cJSON_CreateNumber(1));
        cJSON_AddItemToObject(attributes, "period", cJSON_CreateNumber(32));
        cJSON_AddItemToObject(attributes, "scanDuration", cJSON_CreateNumber(10));
        cJSON_AddItemToObject(attributes, "timeout", cJSON_CreateNumber(aTimeoutSec));
        cJSON_AddItemToObject(root, "attributes", attributes);

        return root;
    }

    otbr::MainloopContext                mMainloop;
    std::unique_ptr<otbr::Host::RcpHost> mHost;
    std::unique_ptr<Services>            mServices;
};

// 1. Completed extended, rloc, and mleid tasks have non-empty result IDs, and each ID retrieves its diagnostic item.
TEST_F(RestNetworkDiagTest, CompletedExtendedRlocAndMleidTasksReturnValidDiagnosticItem)
{
    struct TestCase
    {
        std::string mDestination;
        std::string mDestinationType;
    };

    const std::string expectedExtAddr = GetSelfExtAddrString();
    const std::string expectedRloc    = GetSelfRlocHexString(/* aWithPrefix */ true);

    std::vector<TestCase> cases = {
        {GetSelfExtAddrString(), "extended"},
        {GetSelfRlocHexString(/* aWithPrefix */ true), "rloc"},
        {GetSelfRlocHexString(/* aWithPrefix */ false), "rloc"},
        {GetSelfMlEidIidString(), "mleid"},
    };

    for (const auto &tc : cases)
    {
        cJSON *req = BuildNetworkDiagnosticActionRequest(tc.mDestination, tc.mDestinationType);
        ASSERT_NE(req, nullptr);
        EXPECT_TRUE(mServices->GetActionsList().ValidateRequest(req))
            << "Failed ValidateRequest for type=" << tc.mDestinationType << " dest=" << tc.mDestination;

        std::string actionUuid;
        EXPECT_EQ(mServices->GetActionsList().CreateAction(req, actionUuid), OT_ERROR_NONE);
        cJSON_Delete(req);
        ASSERT_FALSE(actionUuid.empty());

        actions::BasicActions *action = mServices->GetActionsList().GetItem(actionUuid);
        ASSERT_NE(action, nullptr);

        MainloopProcessUntil(mMainloop, 3, [action]() { return !action->IsPendingOrActive(); });
        EXPECT_EQ(action->GetStatus(), actions::kActionStatusCompleted)
            << "Task did not complete for type=" << tc.mDestinationType << " dest=" << tc.mDestination;

        cJSON *actionJson = cJSON_Parse(action->ToJsonApiItem({}).c_str());
        ASSERT_NE(actionJson, nullptr);

        cJSON *attributes = cJSON_GetObjectItemCaseSensitive(actionJson, "attributes");
        ASSERT_NE(attributes, nullptr);
        cJSON *status = cJSON_GetObjectItemCaseSensitive(attributes, "status");
        ASSERT_TRUE(cJSON_IsString(status));
        EXPECT_STREQ(status->valuestring, "completed");

        cJSON *relationships = cJSON_GetObjectItemCaseSensitive(actionJson, "relationships");
        ASSERT_NE(relationships, nullptr) << "Missing relationships for type=" << tc.mDestinationType;
        cJSON *result = cJSON_GetObjectItemCaseSensitive(relationships, "result");
        ASSERT_NE(result, nullptr);
        cJSON *data = cJSON_GetObjectItemCaseSensitive(result, "data");
        ASSERT_NE(data, nullptr);
        cJSON *resultId = cJSON_GetObjectItemCaseSensitive(data, "id");
        ASSERT_TRUE(cJSON_IsString(resultId));
        std::string diagUuid = resultId->valuestring;
        EXPECT_FALSE(diagUuid.empty()) << "Empty result ID for type=" << tc.mDestinationType;
        cJSON_Delete(actionJson);

        BasicDiagnostics *diagItem = mServices->GetDiagnosticsCollection().GetItem(diagUuid);
        ASSERT_NE(diagItem, nullptr) << "Diagnostic item not found for result ID " << diagUuid;

        cJSON *diagJson = cJSON_Parse(diagItem->ToJsonApiItem({}).c_str());
        ASSERT_NE(diagJson, nullptr);
        cJSON *diagAttrs = cJSON_GetObjectItemCaseSensitive(diagJson, "attributes");
        ASSERT_NE(diagAttrs, nullptr);
        cJSON *diagExtAddr = cJSON_GetObjectItemCaseSensitive(diagAttrs, "extAddress");
        ASSERT_TRUE(cJSON_IsString(diagExtAddr));
        EXPECT_EQ(StringUtils::ToLowercase(diagExtAddr->valuestring), expectedExtAddr);
        cJSON_Delete(diagJson);
    }
}

// 2. Invalid destination inputs cannot complete successfully with an unfiltered or empty relationship.
TEST_F(RestNetworkDiagTest, InvalidDestinationInputRejectedAndCannotCompleteUnfiltered)
{
    struct InvalidCase
    {
        std::string mDestination;
        std::string mDestinationType;
        AddressType mAddressType;
    };

    std::vector<InvalidCase> invalidCases = {
        {"0123456789abcde", "extended", kAddressTypeExt},   // Too short (15 chars)
        {"0123456789abcdef0", "extended", kAddressTypeExt}, // Too long (17 chars)
        {"0123456789abcdeg", "extended", kAddressTypeExt},  // Non-hex character
        {"0x123", "rloc", kAddressTypeRloc},                // Too short
        {"0x12345", "rloc", kAddressTypeRloc},              // Too long
        {"011234", "rloc", kAddressTypeRloc},               // Invalid prefix (neither 0x nor 00)
        {"0x123g", "rloc", kAddressTypeRloc},               // Non-hex character
        {"0123456789abcde", "mleid", kAddressTypeMleid},    // Too short
        {"0123456789abcdeg", "mleid", kAddressTypeMleid},   // Non-hex character
    };

    // Seed mDiagSet with a valid finished diagnostic entry to prove that an invalid input
    // cannot accidentally match or dump unfiltered diagnostics.
    const auto          now     = std::chrono::steady_clock::now();
    const otExtAddress *extAddr = otLinkGetExtendedAddress(GetInstance());
    const otIp6Address *mlEid   = otThreadGetMeshLocalEid(GetInstance());
    uint16_t            rloc16  = otThreadGetRloc16(GetInstance());

    SetWaitingSingleRequestState(Seconds(5), now);
    GetDiagSet()[rloc16] = MakeDiagInfo(rloc16, *extAddr, mlEid, {*mlEid}, now);
    SetFinishedState();

    const size_t initialDiagCount = mServices->GetDiagnosticsCollection().Size();

    for (const auto &ic : invalidCases)
    {
        // (a) ValidateRequest must reject invalid destination strings.
        cJSON *req = BuildNetworkDiagnosticActionRequest(ic.mDestination, ic.mDestinationType);
        ASSERT_NE(req, nullptr);
        EXPECT_FALSE(mServices->GetActionsList().ValidateRequest(req))
            << "Expected ValidateRequest to reject dest=" << ic.mDestination << " type=" << ic.mDestinationType;

        // (b) Direct GetDiagnosticsStatus / FillDiagnosticCollection must return OT_ERROR_PARSE,
        // leave resultUuids empty, and not add any unfiltered item to DiagnosticsCollection.
        std::vector<std::string> resultUuids;
        EXPECT_EQ(GetDiagHandler().GetDiagnosticsStatus(ic.mDestination.c_str(), ic.mAddressType, resultUuids),
                  OT_ERROR_PARSE)
            << "Expected OT_ERROR_PARSE for dest=" << ic.mDestination;
        EXPECT_TRUE(resultUuids.empty());
        EXPECT_EQ(mServices->GetDiagnosticsCollection().Size(), initialDiagCount);

        // (c) Even if a NetworkDiagnostic action is constructed directly with the invalid attributes,
        // Update() must immediately fail and never produce a completed action or empty result ID.
        cJSON                     *attributes = cJSON_GetObjectItemCaseSensitive(req, "attributes");
        actions::NetworkDiagnostic action(*attributes, *mServices);
        action.Update();
        EXPECT_EQ(action.GetStatus(), actions::kActionStatusFailed);

        cJSON *actionJson = cJSON_Parse(action.ToJsonApiItem({}).c_str());
        ASSERT_NE(actionJson, nullptr);
        EXPECT_EQ(cJSON_GetObjectItemCaseSensitive(actionJson, "relationships"), nullptr);
        cJSON_Delete(actionJson);

        cJSON_Delete(req);
    }
}

// 3. Multiple candidate responses yield only the fresh response matching the requested destination;
// an earlier matching response must not cause later non-matching responses to be included.
TEST_F(RestNetworkDiagTest, MultipleCandidateResponsesSelectOnlyMatchingDestination)
{
    const auto now = std::chrono::steady_clock::now();

    otExtAddress ext1 = {{0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x01}};
    otExtAddress ext2 = {{0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x02}};
    otExtAddress ext3 = {{0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x03}};

    const otIp6NetworkPrefix *mlPrefix = otThreadGetMeshLocalPrefix(GetInstance());
    ASSERT_NE(mlPrefix, nullptr);

    auto makeMlEid = [mlPrefix](const char *aIidHex) {
        otIp6Address addr = {};
        memcpy(addr.mFields.m8, mlPrefix->m8, sizeof(mlPrefix->m8));
        EXPECT_EQ(str_to_m8(&addr.mFields.m8[8], aIidHex, OT_IP6_IID_SIZE), OT_ERROR_NONE);
        return addr;
    };

    otIp6Address peer1     = makeMlEid("a1a1a1a1a1a10001");
    otIp6Address peer2     = makeMlEid("b2b2b2b2b2b20002");
    otIp6Address peer3     = makeMlEid("c3c3c3c3c3c30003");
    otIp6Address peer3Rloc = makeMlEid("000000fffe000c00");

    auto populateCandidates = [&](const otIp6Address *aCandidate3PeerAddr = nullptr) {
        GetDiagSet().clear();
        SetWaitingSingleRequestState(Seconds(5), now);
        GetDiagSet()[0x0400] = MakeDiagInfo(0x0400, ext1, &peer1, {peer1}, now);
        GetDiagSet()[0x0800] = MakeDiagInfo(0x0800, ext2, &peer2, {peer2}, now);
        // Candidate 3 exercises the IP6_ADDR_LIST TLV fallback for mleid.
        GetDiagSet()[0x0c00] = MakeDiagInfo(0x0c00, ext3, aCandidate3PeerAddr, {peer3Rloc, peer3}, now);
        SetFinishedState();
    };

    auto verifySelectedDiag = [&](const char *aDest, AddressType aType, const std::string &aExpectedExtAddr,
                                  const otIp6Address *aCandidate3PeerAddr = nullptr) {
        populateCandidates(aCandidate3PeerAddr);
        const size_t             beforeSize = mServices->GetDiagnosticsCollection().Size();
        std::vector<std::string> resultUuids;

        EXPECT_EQ(GetDiagHandler().GetDiagnosticsStatus(aDest, aType, resultUuids), OT_ERROR_NONE)
            << "Failed for dest=" << aDest;
        ASSERT_EQ(resultUuids.size(), 1U);
        // Exactly one diagnostic item must be added (later non-matching entries must not also be added).
        EXPECT_EQ(mServices->GetDiagnosticsCollection().Size(), beforeSize + 1);

        BasicDiagnostics *item = mServices->GetDiagnosticsCollection().GetItem(resultUuids[0]);
        ASSERT_NE(item, nullptr);

        cJSON *json = cJSON_Parse(item->ToJsonApiItem({}).c_str());
        ASSERT_NE(json, nullptr);
        cJSON *attrs   = cJSON_GetObjectItemCaseSensitive(json, "attributes");
        cJSON *extItem = cJSON_GetObjectItemCaseSensitive(attrs, "extAddress");
        ASSERT_TRUE(cJSON_IsString(extItem));
        EXPECT_EQ(StringUtils::ToLowercase(extItem->valuestring), aExpectedExtAddr);
        cJSON_Delete(json);
    };

    // Match the first entry (0x0400) so later entries (0x0800, 0x0c00) are iterated after a match:
    verifySelectedDiag("1111111111111101", kAddressTypeExt, "1111111111111101");
    verifySelectedDiag("0x0400", kAddressTypeRloc, "1111111111111101");
    verifySelectedDiag("a1a1a1a1a1a10001", kAddressTypeMleid, "1111111111111101");

    // Match the middle entry (0x0800):
    verifySelectedDiag("2222222222222202", kAddressTypeExt, "2222222222222202");
    verifySelectedDiag("000800", kAddressTypeRloc, "2222222222222202");
    verifySelectedDiag("b2b2b2b2b2b20002", kAddressTypeMleid, "2222222222222202");

    // Match the last entry (0x0c00, including IP6_ADDR_LIST fallback for mleid with empty or RLOC mPeerAddr):
    verifySelectedDiag("3333333333333303", kAddressTypeExt, "3333333333333303");
    verifySelectedDiag("0x0c00", kAddressTypeRloc, "3333333333333303");
    verifySelectedDiag("c3c3c3c3c3c30003", kAddressTypeMleid, "3333333333333303", nullptr);
    verifySelectedDiag("c3c3c3c3c3c30003", kAddressTypeMleid, "3333333333333303", &peer3Rloc);
}

// 4. Retained diagnostics from a previous task are not returned as the result of a new RLOC or MLEID task.
TEST_F(RestNetworkDiagTest, RetainedDiagnosticsFromPreviousTaskNotReturnedForNewTask)
{
    const auto          staleTime = std::chrono::steady_clock::now() - std::chrono::seconds(10);
    const otExtAddress *extAddr   = otLinkGetExtendedAddress(GetInstance());
    const otIp6Address *mlEid     = otThreadGetMeshLocalEid(GetInstance());
    uint16_t            rloc16    = otThreadGetRloc16(GetInstance());

    // Populate retained state from a previous task.
    GetDiagSet()[rloc16] = MakeDiagInfo(rloc16, *extAddr, mlEid, {*mlEid}, staleTime);
    SeedRetainedSubTables(rloc16);

    // Starting a new request must clear retained diagnostic state from the previous task.
    otIp6Address unreachableAddr = {};
    EXPECT_EQ(otIp6AddressFromString("fdde:ad00:beef:0:0:ff:fe00:2000", &unreachableAddr), OT_ERROR_NONE);
    uint8_t typeList[] = {OT_NETWORK_DIAGNOSTIC_TLV_EXT_ADDRESS, OT_NETWORK_DIAGNOSTIC_TLV_SHORT_ADDRESS};

    EXPECT_EQ(GetDiagHandler().StartDiagnosticsRequest(unreachableAddr, typeList, sizeof(typeList), Seconds(1)),
              OT_ERROR_NONE);
    EXPECT_TRUE(GetDiagSet().empty());
    EXPECT_TRUE(GetChildTables().empty());
    EXPECT_TRUE(GetChildIps().empty());
    EXPECT_TRUE(GetRouterNeighbors().empty());

    GetDiagHandler().StopDiagnosticsRequest();

    // Even if a stale entry (mStartTime < mRequestStartTime) is in mDiagSet when a new RLOC or MLEID task finishes,
    // FillDiagnosticCollection must ignore it rather than returning stale diagnostics.
    const auto newRequestStart = std::chrono::steady_clock::now();
    SetWaitingSingleRequestState(Seconds(5), newRequestStart);
    GetDiagSet()[rloc16] = MakeDiagInfo(rloc16, *extAddr, mlEid, {*mlEid}, staleTime);
    SetFinishedState();

    std::vector<std::string> resultUuids;
    EXPECT_EQ(GetDiagHandler().GetDiagnosticsStatus(GetSelfRlocHexString().c_str(), kAddressTypeRloc, resultUuids),
              OT_ERROR_NOT_FOUND);
    EXPECT_TRUE(resultUuids.empty());

    EXPECT_EQ(GetDiagHandler().GetDiagnosticsStatus(GetSelfMlEidIidString().c_str(), kAddressTypeMleid, resultUuids),
              OT_ERROR_NOT_FOUND);
    EXPECT_TRUE(resultUuids.empty());
}

// 5. No-response and no-match cases do not produce a successful completed action with an empty result ID.
TEST_F(RestNetworkDiagTest, NoResponseAndNoMatchFailWithoutEmptyResultId)
{
    const std::string nonMatchingRloc = (otThreadGetRloc16(GetInstance()) == 0x2000) ? "0x2400" : "0x2000";
    const std::string nonMatchingMleid =
        (GetSelfMlEidIidString() == "deadbeefdeadbeef") ? "deadbeefdeadbee0" : "deadbeefdeadbeef";

    // Case A: No-response timeout on a single-target diagnostic request.
    {
        cJSON *req = BuildNetworkDiagnosticActionRequest(nonMatchingRloc, "rloc", /* aTimeoutSec */ 1);
        ASSERT_NE(req, nullptr);
        cJSON *attributes = cJSON_GetObjectItemCaseSensitive(req, "attributes");

        actions::NetworkDiagnostic action(*attributes, *mServices);
        action.Update();
        EXPECT_EQ(action.GetStatus(), actions::kActionStatusActive);

        // Simulate the diagnostic request timing out with no responses in mDiagSet.
        const auto pastStart = std::chrono::steady_clock::now() - std::chrono::seconds(5);
        SetWaitingSingleRequestState(Seconds(1), pastStart);
        GetDiagSet().clear();
        ProcessDiagHandler();

        action.Update();
        EXPECT_EQ(action.GetStatus(), actions::kActionStatusFailed);

        cJSON *actionJson = cJSON_Parse(action.ToJsonApiItem({}).c_str());
        ASSERT_NE(actionJson, nullptr);
        cJSON *jsonAttrs  = cJSON_GetObjectItemCaseSensitive(actionJson, "attributes");
        cJSON *statusItem = cJSON_GetObjectItemCaseSensitive(jsonAttrs, "status");
        ASSERT_TRUE(cJSON_IsString(statusItem));
        EXPECT_STREQ(statusItem->valuestring, "failed");
        EXPECT_EQ(cJSON_GetObjectItemCaseSensitive(actionJson, "relationships"), nullptr);
        cJSON_Delete(actionJson);
        cJSON_Delete(req);
    }

    // Case B: Response received from a non-matching node (no-match case for both rloc and mleid).
    for (const auto &pair :
         std::vector<std::pair<std::string, std::string>>{{nonMatchingRloc, "rloc"}, {nonMatchingMleid, "mleid"}})
    {
        cJSON *req = BuildNetworkDiagnosticActionRequest(pair.first, pair.second, /* aTimeoutSec */ 5);
        ASSERT_NE(req, nullptr);
        cJSON *attributes = cJSON_GetObjectItemCaseSensitive(req, "attributes");

        actions::NetworkDiagnostic action(*attributes, *mServices);
        action.Update();
        EXPECT_EQ(action.GetStatus(), actions::kActionStatusActive);

        // Populate a fresh response from a different node (self node) and mark handler finished.
        const auto          now     = std::chrono::steady_clock::now();
        const otExtAddress *extAddr = otLinkGetExtendedAddress(GetInstance());
        const otIp6Address *mlEid   = otThreadGetMeshLocalEid(GetInstance());
        uint16_t            rloc16  = otThreadGetRloc16(GetInstance());

        GetDiagSet().clear();
        GetDiagSet()[rloc16] = MakeDiagInfo(rloc16, *extAddr, mlEid, {*mlEid}, now);
        SetFinishedState();

        action.Update();
        EXPECT_EQ(action.GetStatus(), actions::kActionStatusFailed)
            << "Expected failed status when no response matches for type=" << pair.second;

        cJSON *actionJson = cJSON_Parse(action.ToJsonApiItem({}).c_str());
        ASSERT_NE(actionJson, nullptr);
        cJSON *jsonAttrs  = cJSON_GetObjectItemCaseSensitive(actionJson, "attributes");
        cJSON *statusItem = cJSON_GetObjectItemCaseSensitive(jsonAttrs, "status");
        ASSERT_TRUE(cJSON_IsString(statusItem));
        EXPECT_STREQ(statusItem->valuestring, "failed");
        EXPECT_EQ(cJSON_GetObjectItemCaseSensitive(actionJson, "relationships"), nullptr);
        cJSON_Delete(actionJson);
        cJSON_Delete(req);
    }
}

// 6. Unicast ipv6 tasks (ML-EID, RLOC, Link-Local) complete with explicit or omitted destinationType
//    and do not require the target device to be present in /api/devices.
TEST_F(RestNetworkDiagTest, CompletedUnicastIpv6TasksReturnValidDiagnosticItem)
{
    struct TestCase
    {
        std::string mDestination;
        std::string mDestinationType;
    };

    const std::string expectedExtAddr = GetSelfExtAddrString();
    const std::string selfMlEid       = GetSelfMlEidString();
    const std::string selfRloc        = GetSelfRlocIp6String();
    const std::string selfLinkLocal   = GetSelfLinkLocalString();

    std::string selfMlEidUpper = selfMlEid;
    for (char &ch : selfMlEidUpper)
    {
        if (ch >= 'a' && ch <= 'f')
        {
            ch = static_cast<char>(ch - 'a' + 'A');
        }
    }

    // Clear devices collection to prove ipv6 destinations do not depend on /api/devices.
    mServices->GetDevicesCollection().DeleteAll();

    std::vector<TestCase> cases = {
        {selfMlEid, "ipv6"}, {selfMlEid, ""},         {selfMlEidUpper, "ipv6"}, {selfRloc, "ipv6"},
        {selfRloc, ""},      {selfLinkLocal, "ipv6"}, {selfLinkLocal, ""},
    };

    for (const auto &tc : cases)
    {
        cJSON *req = BuildNetworkDiagnosticActionRequest(tc.mDestination, tc.mDestinationType);
        ASSERT_NE(req, nullptr);
        EXPECT_TRUE(mServices->GetActionsList().ValidateRequest(req))
            << "Failed ValidateRequest for type=" << tc.mDestinationType << " dest=" << tc.mDestination;

        std::string actionUuid;
        EXPECT_EQ(mServices->GetActionsList().CreateAction(req, actionUuid), OT_ERROR_NONE);
        cJSON_Delete(req);
        ASSERT_FALSE(actionUuid.empty());

        actions::BasicActions *action = mServices->GetActionsList().GetItem(actionUuid);
        ASSERT_NE(action, nullptr);

        MainloopProcessUntil(mMainloop, 3, [action]() { return !action->IsPendingOrActive(); });
        EXPECT_EQ(action->GetStatus(), actions::kActionStatusCompleted)
            << "Task did not complete for type=" << tc.mDestinationType << " dest=" << tc.mDestination;

        cJSON *actionJson = cJSON_Parse(action->ToJsonApiItem({}).c_str());
        ASSERT_NE(actionJson, nullptr);

        cJSON *attributes = cJSON_GetObjectItemCaseSensitive(actionJson, "attributes");
        ASSERT_NE(attributes, nullptr);
        cJSON *status = cJSON_GetObjectItemCaseSensitive(attributes, "status");
        ASSERT_TRUE(cJSON_IsString(status));
        EXPECT_STREQ(status->valuestring, "completed");

        cJSON *destType = cJSON_GetObjectItemCaseSensitive(attributes, "destinationType");
        ASSERT_TRUE(cJSON_IsString(destType));
        EXPECT_STREQ(destType->valuestring, "ipv6");

        cJSON *relationships = cJSON_GetObjectItemCaseSensitive(actionJson, "relationships");
        ASSERT_NE(relationships, nullptr);
        cJSON *result   = cJSON_GetObjectItemCaseSensitive(relationships, "result");
        cJSON *data     = (result != nullptr) ? cJSON_GetObjectItemCaseSensitive(result, "data") : nullptr;
        cJSON *resultId = (data != nullptr) ? cJSON_GetObjectItemCaseSensitive(data, "id") : nullptr;
        ASSERT_TRUE(cJSON_IsString(resultId));
        std::string diagUuid = resultId->valuestring;
        EXPECT_FALSE(diagUuid.empty());
        cJSON_Delete(actionJson);

        BasicDiagnostics *diagItem = mServices->GetDiagnosticsCollection().GetItem(diagUuid);
        ASSERT_NE(diagItem, nullptr);

        cJSON *diagJson = cJSON_Parse(diagItem->ToJsonApiItem({}).c_str());
        ASSERT_NE(diagJson, nullptr);
        cJSON *diagAttrs = cJSON_GetObjectItemCaseSensitive(diagJson, "attributes");
        cJSON *diagExtAddr =
            (diagAttrs != nullptr) ? cJSON_GetObjectItemCaseSensitive(diagAttrs, "extAddress") : nullptr;
        ASSERT_TRUE(cJSON_IsString(diagExtAddr));
        EXPECT_EQ(StringUtils::ToLowercase(diagExtAddr->valuestring), expectedExtAddr);
        cJSON_Delete(diagJson);
    }
}

// 7. ReadDestination and ValidateRequest accept auto-detected unicast IPv6 literals (including 6- and 16-char)
//    and reject malformed, non-TMF/invalid multicast, unspecified, loopback, IPv4-mapped, anycast, and mismatched
//    types.
TEST_F(RestNetworkDiagTest, UnicastIpv6ValidationAndAutoDetection)
{
    // Length 6 and length 16 IPv6 literals containing ':' must auto-detect as ipv6, not rloc or extended.
    for (const std::string &autoIpv6 : std::vector<std::string>{"fd::12", "fd00:0::1234:567", "fe80::1"})
    {
        cJSON *req = BuildNetworkDiagnosticActionRequest(autoIpv6, "");
        ASSERT_NE(req, nullptr);
        EXPECT_TRUE(mServices->GetActionsList().ValidateRequest(req)) << "Expected valid ipv6: " << autoIpv6;

        cJSON                     *attributes = cJSON_GetObjectItemCaseSensitive(req, "attributes");
        actions::NetworkDiagnostic action(*attributes, *mServices);
        cJSON                     *actionJson = cJSON_Parse(action.ToJsonApiItem({}).c_str());
        ASSERT_NE(actionJson, nullptr);
        cJSON *attrs    = cJSON_GetObjectItemCaseSensitive(actionJson, "attributes");
        cJSON *destType = cJSON_GetObjectItemCaseSensitive(attrs, "destinationType");
        ASSERT_TRUE(cJSON_IsString(destType));
        EXPECT_STREQ(destType->valuestring, "ipv6") << "Failed auto-detect for " << autoIpv6;
        cJSON_Delete(actionJson);
        cJSON_Delete(req);
    }

    struct InvalidCase
    {
        std::string mDestination;
        std::string mDestinationType;
        otError     mExpectedStatus;
        bool        mCheckStatus;
    };

    std::vector<InvalidCase> invalidCases = {
        {"", "ipv6", OT_ERROR_PARSE, true},
        {":", "ipv6", OT_ERROR_PARSE, true},
        {"not-an-ip", "ipv6", OT_ERROR_PARSE, true},
        {"fe80::1:", "ipv6", OT_ERROR_PARSE, true},
        {"1:2:3:4:5:6:7:8::", "ipv6", OT_ERROR_PARSE, true},
        {"::1:2:3:4:5:6:7:8", "ipv6", OT_ERROR_PARSE, true},
        {"1:2:3:4::5:6:7:8", "ipv6", OT_ERROR_PARSE, true},
        {"fd00:0:0:0:0:0::192.0.2.1", "ipv6", OT_ERROR_PARSE, true},
        {"fe80::00001", "ipv6", OT_ERROR_PARSE, true},
        {"2001:db8::a::b", "ipv6", OT_ERROR_PARSE, true},
        {"fe80::1/64", "ipv6", OT_ERROR_PARSE, true},
        {"fe80::1%wpan0", "ipv6", OT_ERROR_PARSE, true},
        {"fe80::g", "ipv6", OT_ERROR_PARSE, true},
        {"0123456789abcdef", "ipv6", OT_ERROR_PARSE, true},
        {"0x0400", "ipv6", OT_ERROR_PARSE, true},
        {"192.0.2.1", "ipv6", OT_ERROR_PARSE, true},
        {"ff00::1", "ipv6", OT_ERROR_INVALID_ARGS, true},
        {"ff01::1", "ipv6", OT_ERROR_INVALID_ARGS, true},
        {"ff04::1", "ipv6", OT_ERROR_INVALID_ARGS, true},
        {"ff05::1", "ipv6", OT_ERROR_INVALID_ARGS, true},
        {"ff08::1", "ipv6", OT_ERROR_INVALID_ARGS, true},
        {"ff0e::1", "ipv6", OT_ERROR_INVALID_ARGS, true},
        {"ff0f::1", "ipv6", OT_ERROR_INVALID_ARGS, true},
        {"ff0e::1", "", OT_ERROR_INVALID_ARGS, true},
        {"ff02::", "ipv6", OT_ERROR_INVALID_ARGS, true},
        {"ff03::", "ipv6", OT_ERROR_INVALID_ARGS, true},
        {"ff23::1", "ipv6", OT_ERROR_INVALID_ARGS, true},
        {"ff83::1", "ipv6", OT_ERROR_INVALID_ARGS, true},
        {"ff33:41::1", "ipv6", OT_ERROR_INVALID_ARGS, true},
        {"ff33:40:fdde:ad00:beef::", "ipv6", OT_ERROR_INVALID_ARGS, true},
        {"::", "ipv6", OT_ERROR_PARSE, true},
        {"::", "", OT_ERROR_PARSE, true},
        {"::1", "ipv6", OT_ERROR_PARSE, true},
        {"::1", "", OT_ERROR_PARSE, true},
        {"::ffff:192.0.2.1", "ipv6", OT_ERROR_PARSE, true},
        {"::ffff:192.0.2.1", "", OT_ERROR_PARSE, true},
        {"fe80::", "ipv6", OT_ERROR_PARSE, true},
        {"fdde:ad00:beef::", "ipv6", OT_ERROR_PARSE, true},
        // Explicit non-ipv6 types must continue to reject IPv6 strings (even 6-char and 16-char).
        {"fd00:0::1234:567", "extended", OT_ERROR_NONE, false},
        {"fd00:0::1234:567", "mleid", OT_ERROR_NONE, false},
        {"fd::12", "rloc", OT_ERROR_NONE, false},
        {"fe80::1", "extended", OT_ERROR_NONE, false},
    };

    const auto          now     = std::chrono::steady_clock::now();
    const otExtAddress *extAddr = otLinkGetExtendedAddress(GetInstance());
    const otIp6Address *mlEid   = otThreadGetMeshLocalEid(GetInstance());
    uint16_t            rloc16  = otThreadGetRloc16(GetInstance());

    SetWaitingSingleRequestState(Seconds(5), now);
    GetDiagSet()[rloc16] = MakeDiagInfo(rloc16, *extAddr, mlEid, {*mlEid}, now);
    SetFinishedState();

    const size_t initialDiagCount = mServices->GetDiagnosticsCollection().Size();

    for (const auto &ic : invalidCases)
    {
        cJSON *req = BuildNetworkDiagnosticActionRequest(ic.mDestination, ic.mDestinationType);
        ASSERT_NE(req, nullptr);
        EXPECT_FALSE(mServices->GetActionsList().ValidateRequest(req))
            << "Expected ValidateRequest to reject dest=" << ic.mDestination << " type=" << ic.mDestinationType;
        cJSON_Delete(req);

        if (ic.mCheckStatus)
        {
            std::vector<std::string> resultUuids;
            EXPECT_EQ(GetDiagHandler().GetDiagnosticsStatus(ic.mDestination.c_str(), kAddressTypeIpv6, resultUuids),
                      ic.mExpectedStatus)
                << "Unexpected status for dest=" << ic.mDestination;
            EXPECT_TRUE(resultUuids.empty());
            EXPECT_EQ(mServices->GetDiagnosticsCollection().Size(), initialDiagCount);
        }
    }
}

// 8. Services::LookupAddress enforces TMF-reachable unicast IPv6 scope (Link-Local fe80::/64 and
//    Mesh-Local non-ALOC), rejects OMR/GUA and ALOCs, and returns OT_ERROR_INVALID_STATE when prefix is null.
TEST_F(RestNetworkDiagTest, LookupAddressEnforcesTmfReachableUnicastIpv6Scope)
{
    otIp6Address addr;
    otIp6Address expected;

    // Mesh-Local ML-EID accepted.
    const std::string mlEidStr = GetSelfMlEidString();
    EXPECT_EQ(mServices->LookupAddress(mlEidStr.c_str(), kAddressTypeIpv6, addr), OT_ERROR_NONE);
    EXPECT_TRUE(otIp6IsAddressEqual(&addr, otThreadGetMeshLocalEid(GetInstance())));

    // Mesh-Local RLOC accepted.
    const std::string rlocStr = GetSelfRlocIp6String();
    EXPECT_EQ(mServices->LookupAddress(rlocStr.c_str(), kAddressTypeIpv6, addr), OT_ERROR_NONE);
    EXPECT_TRUE(otIp6IsAddressEqual(&addr, otThreadGetRloc(GetInstance())));

    // Link-Local unicast fe80::/64 accepted.
    const std::string linkLocalStr = GetSelfLinkLocalString();
    EXPECT_EQ(mServices->LookupAddress(linkLocalStr.c_str(), kAddressTypeIpv6, addr), OT_ERROR_NONE);
    EXPECT_TRUE(otIp6IsAddressEqual(&addr, otThreadGetLinkLocalIp6Address(GetInstance())));

    // Link-Local outside fe80::/64 rejected.
    EXPECT_EQ(mServices->LookupAddress("fe80:1::1", kAddressTypeIpv6, addr), OT_ERROR_INVALID_ARGS);
    EXPECT_EQ(mServices->LookupAddress("febf::1", kAddressTypeIpv6, addr), OT_ERROR_INVALID_ARGS);

    // Mesh-Local ALOCs (0xfc00 - 0xfcff) rejected.
    for (const char *alocIid : {"000000fffe00fc00", "000000fffe00fc10", "000000fffe00fc38", "000000fffe00fcff"})
    {
        const std::string alocStr = MakeMeshLocalIp6String(alocIid);
        EXPECT_EQ(mServices->LookupAddress(alocStr.c_str(), kAddressTypeIpv6, addr), OT_ERROR_INVALID_ARGS)
            << "Expected ALOC rejection for " << alocStr;
    }

    // OMR / GUA / non-Mesh-Local ULA rejected.
    const otMeshLocalPrefix *mlPrefix = otThreadGetMeshLocalPrefix(GetInstance());
    ASSERT_NE(mlPrefix, nullptr);
    otIp6Address otherUla = {};
    memcpy(otherUla.mFields.m8, mlPrefix->m8, sizeof(mlPrefix->m8));
    otherUla.mFields.m8[1] ^= 0xff;
    otherUla.mFields.m8[15] = 0x01;
    EXPECT_EQ(mServices->LookupAddress(Ip6AddressToString(otherUla).c_str(), kAddressTypeIpv6, addr),
              OT_ERROR_INVALID_ARGS);
    EXPECT_EQ(mServices->LookupAddress("2001:db8::1", kAddressTypeIpv6, addr), OT_ERROR_INVALID_ARGS);

    // Parse-invalid, multicast, unspecified, loopback, IPv4-mapped return OT_ERROR_PARSE and preserve out-param.
    EXPECT_EQ(otIp6AddressFromString("fe80::1234", &expected), OT_ERROR_NONE);
    addr = expected;
    for (const char *bad : {"ff03::1", "::", "::1", "::ffff:192.0.2.1", "fe80::", "not-an-ip"})
    {
        EXPECT_EQ(mServices->LookupAddress(bad, kAddressTypeIpv6, addr), OT_ERROR_PARSE) << "Input: " << bad;
        EXPECT_TRUE(otIp6IsAddressEqual(&addr, &expected));
    }

    // When otInstance / Mesh-Local prefix is null, Link-Local still succeeds while non-Link-Local returns
    // INVALID_STATE.
    Services nullServices;
    nullServices.Init(nullptr);
    EXPECT_EQ(nullServices.LookupAddress("fe80::1", kAddressTypeIpv6, addr), OT_ERROR_NONE);
    EXPECT_EQ(nullServices.LookupAddress(mlEidStr.c_str(), kAddressTypeIpv6, addr), OT_ERROR_INVALID_STATE);
    EXPECT_EQ(nullServices.LookupAddress("2001:db8::1", kAddressTypeIpv6, addr), OT_ERROR_INVALID_STATE);
}

// 9. NetworkDiagHandler enforces full 128-bit peer correlation, IP6_ADDR_LIST / RLOC fallbacks,
//    multi-candidate selection, and stale/no-match failures for kAddressTypeIpv6.
TEST_F(RestNetworkDiagTest, NetworkDiagHandlerIpv6CorrelationAndFallback)
{
    const auto now = std::chrono::steady_clock::now();

    const otMeshLocalPrefix *mlPrefix = otThreadGetMeshLocalPrefix(GetInstance());
    ASSERT_NE(mlPrefix, nullptr);

    auto makeAddr = [](const uint8_t aPrefix[8], const char *aIidHex) {
        otIp6Address addr = {};
        memcpy(addr.mFields.m8, aPrefix, 8);
        EXPECT_EQ(str_to_m8(&addr.mFields.m8[8], aIidHex, OT_IP6_IID_SIZE), OT_ERROR_NONE);
        return addr;
    };

    const uint8_t linkLocalPrefix[8] = {0xfe, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

    // Part A: DiagnosticResponseHandler must require a full 128-bit match (not just lower 64-bit IID).
    {
        const otIp6Address mlTarget = makeAddr(mlPrefix->m8, "a1a1a1a1a1a10001");
        const otIp6Address llSameId = makeAddr(linkLocalPrefix, "a1a1a1a1a1a10001");

        // Build a minimal diagnostic payload with EXT_ADDRESS (TLV 0) and SHORT_ADDRESS (TLV 1).
        const uint8_t payload[] = {
            OT_NETWORK_DIAGNOSTIC_TLV_EXT_ADDRESS,   8, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x01,
            OT_NETWORK_DIAGNOSTIC_TLV_SHORT_ADDRESS, 2, 0x04, 0x00,
        };
        otMessage *msg = otIp6NewMessage(GetInstance(), nullptr);
        ASSERT_NE(msg, nullptr);
        ASSERT_EQ(otMessageAppend(msg, payload, sizeof(payload)), OT_ERROR_NONE);

        GetDiagSet().clear();
        SetWaitingSingleRequestState(Seconds(5), now);
        SetRequestIp6Address(mlTarget);

        otMessageInfo msgInfo = {};
        msgInfo.mPeerAddr     = llSameId;
        InvokeDiagnosticResponseHandler(OT_ERROR_NONE, msg, &msgInfo);
        EXPECT_TRUE(GetDiagSet().empty());

        msgInfo.mPeerAddr = mlTarget;
        InvokeDiagnosticResponseHandler(OT_ERROR_NONE, msg, &msgInfo);
        ASSERT_EQ(GetDiagSet().size(), 1U);
        EXPECT_TRUE(otIp6IsAddressEqual(&GetDiagSet()[0x0400].mPeerAddr, &mlTarget));

        otMessageFree(msg);
        GetDiagHandler().StopDiagnosticsRequest();
    }

    // Part B: FillDiagnosticCollection multi-candidate selection, IP6_ADDR_LIST fallback, RLOC fallback,
    // and Link-Local vs Mesh-Local IID isolation.
    {
        otExtAddress ext1 = {{0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x01}};
        otExtAddress ext2 = {{0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x02}};
        otExtAddress ext3 = {{0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x03}};

        otIp6Address peer1Ml   = makeAddr(mlPrefix->m8, "a1a1a1a1a1a10001");
        otIp6Address peer1Ll   = makeAddr(linkLocalPrefix, "a1a1a1a1a1a10001");
        otIp6Address peer2Ll   = makeAddr(linkLocalPrefix, "b2b2b2b2b2b20002");
        otIp6Address peer2Rloc = makeAddr(mlPrefix->m8, "000000fffe000800");
        otIp6Address peer3Ml   = makeAddr(mlPrefix->m8, "c3c3c3c3c3c30003");
        otIp6Address peer3Rloc = makeAddr(mlPrefix->m8, "000000fffe000c00");

        auto populate = [&]() {
            GetDiagSet().clear();
            SetWaitingSingleRequestState(Seconds(5), now);
            // Candidate 1: exact mPeerAddr match on peer1Ml (does NOT own peer1Ll).
            GetDiagSet()[0x0400] = MakeDiagInfo(0x0400, ext1, &peer1Ml, {peer1Ml}, now);
            // Candidate 2: empty mPeerAddr and NO IP6_ADDR_LIST -> tests Mesh-Local RLOC TLV fallback.
            GetDiagSet()[0x0800] = MakeDiagInfo(0x0800, ext2, nullptr, {}, now);
            // Candidate 3: mPeerAddr is RLOC, IP6_ADDR_LIST contains peer3Ml and peer2Ll -> tests IP6_ADDR_LIST
            // fallback.
            GetDiagSet()[0x0c00] = MakeDiagInfo(0x0c00, ext3, &peer3Rloc, {peer3Rloc, peer3Ml, peer2Ll}, now);
            SetFinishedState();
        };

        auto verifySelected = [&](const otIp6Address &aTarget, const std::string &aExpectedExtAddr) {
            populate();
            const size_t             beforeSize = mServices->GetDiagnosticsCollection().Size();
            std::vector<std::string> resultUuids;
            EXPECT_EQ(GetDiagHandler().GetDiagnosticsStatus(Ip6AddressToString(aTarget).c_str(), kAddressTypeIpv6,
                                                            resultUuids),
                      OT_ERROR_NONE);
            ASSERT_EQ(resultUuids.size(), 1U);
            EXPECT_EQ(mServices->GetDiagnosticsCollection().Size(), beforeSize + 1);

            BasicDiagnostics *item = mServices->GetDiagnosticsCollection().GetItem(resultUuids[0]);
            ASSERT_NE(item, nullptr);
            cJSON *json = cJSON_Parse(item->ToJsonApiItem({}).c_str());
            ASSERT_NE(json, nullptr);
            cJSON *attrs   = cJSON_GetObjectItemCaseSensitive(json, "attributes");
            cJSON *extItem = cJSON_GetObjectItemCaseSensitive(attrs, "extAddress");
            ASSERT_TRUE(cJSON_IsString(extItem));
            EXPECT_EQ(StringUtils::ToLowercase(extItem->valuestring), aExpectedExtAddr);
            cJSON_Delete(json);
        };

        // Direct 128-bit mPeerAddr matches.
        verifySelected(peer1Ml, "1111111111111101");
        verifySelected(peer3Rloc, "3333333333333303");

        // IP6_ADDR_LIST fallback matches (ML-EID and Link-Local).
        verifySelected(peer3Ml, "3333333333333303");
        verifySelected(peer2Ll, "3333333333333303");

        // Mesh-Local RLOC fallback match when mPeerAddr is empty and IP6_ADDR_LIST is omitted.
        verifySelected(peer2Rloc, "2222222222222202");

        // Link-Local address sharing IID with Candidate 1's ML-EID must NOT match Candidate 1.
        populate();
        std::vector<std::string> resultUuids;
        EXPECT_EQ(
            GetDiagHandler().GetDiagnosticsStatus(Ip6AddressToString(peer1Ll).c_str(), kAddressTypeIpv6, resultUuids),
            OT_ERROR_NOT_FOUND);
        EXPECT_TRUE(resultUuids.empty());

        // Stale entry (mStartTime < mRequestStartTime) must be ignored for kAddressTypeIpv6.
        const auto staleTime = now - std::chrono::seconds(10);
        GetDiagSet().clear();
        SetWaitingSingleRequestState(Seconds(5), now);
        GetDiagSet()[0x0400] = MakeDiagInfo(0x0400, ext1, &peer1Ml, {peer1Ml}, staleTime);
        SetFinishedState();
        EXPECT_EQ(
            GetDiagHandler().GetDiagnosticsStatus(Ip6AddressToString(peer1Ml).c_str(), kAddressTypeIpv6, resultUuids),
            OT_ERROR_NOT_FOUND);
        EXPECT_TRUE(resultUuids.empty());
    }
}

// 10. Non-TMF unicast IPv6 destinations (OMR/GUA, ALOC) fail cleanly across NetworkDiagnostic,
//     ResetDiagnosticCounters, and EnergyScan actions rather than remaining pending.
TEST_F(RestNetworkDiagTest, AllDestinationActionsHandleIpv6AndFailOnInvalidScope)
{
    const std::string selfMlEid  = GetSelfMlEidString();
    const std::string leaderAloc = MakeMeshLocalIp6String("000000fffe00fc00");
    const std::string omrAddr    = "2001:db8::1";

    // ResetDiagnosticCounters succeeds with explicit and implicit unicast ipv6 and serializes destinationType.
    for (const std::string &destType : std::vector<std::string>{"ipv6", ""})
    {
        cJSON *req = BuildResetDiagCountersActionRequest(selfMlEid, destType);
        ASSERT_NE(req, nullptr);
        EXPECT_TRUE(mServices->GetActionsList().ValidateRequest(req));

        cJSON                           *attributes = cJSON_GetObjectItemCaseSensitive(req, "attributes");
        actions::ResetDiagnosticCounters action(*attributes, *mServices);
        action.Update();
        EXPECT_EQ(action.GetStatus(), actions::kActionStatusCompleted);

        cJSON *actionJson = cJSON_Parse(action.ToJsonApiItem({}).c_str());
        ASSERT_NE(actionJson, nullptr);
        cJSON *attrs = cJSON_GetObjectItemCaseSensitive(actionJson, "attributes");
        cJSON *dt    = cJSON_GetObjectItemCaseSensitive(attrs, "destinationType");
        ASSERT_TRUE(cJSON_IsString(dt));
        EXPECT_STREQ(dt->valuestring, "ipv6");
        cJSON_Delete(actionJson);
        cJSON_Delete(req);
    }

    // EnergyScan validates and serializes destinationType: "ipv6" for explicit and omitted destinationType.
    for (const std::string &destType : std::vector<std::string>{"ipv6", ""})
    {
        cJSON *req = BuildEnergyScanActionRequest(selfMlEid, destType);
        ASSERT_NE(req, nullptr);
        EXPECT_TRUE(mServices->GetActionsList().ValidateRequest(req));

        cJSON              *attributes = cJSON_GetObjectItemCaseSensitive(req, "attributes");
        actions::EnergyScan action(*attributes, *mServices);
        cJSON              *actionJson = cJSON_Parse(action.ToJsonApiItem({}).c_str());
        ASSERT_NE(actionJson, nullptr);
        cJSON *attrs = cJSON_GetObjectItemCaseSensitive(actionJson, "attributes");
        cJSON *dt    = cJSON_GetObjectItemCaseSensitive(attrs, "destinationType");
        ASSERT_TRUE(cJSON_IsString(dt));
        EXPECT_STREQ(dt->valuestring, "ipv6");
        cJSON_Delete(actionJson);
        cJSON_Delete(req);
    }

    // All three action types must immediately transition to failed (not stay pending) on non-TMF IPv6 or ALOC.
    for (const std::string &badScopeAddr : std::vector<std::string>{omrAddr, leaderAloc})
    {
        {
            cJSON *req = BuildNetworkDiagnosticActionRequest(badScopeAddr, "ipv6");
            ASSERT_NE(req, nullptr);
            EXPECT_TRUE(mServices->GetActionsList().ValidateRequest(req));
            cJSON                     *attributes = cJSON_GetObjectItemCaseSensitive(req, "attributes");
            actions::NetworkDiagnostic action(*attributes, *mServices);
            action.Update();
            EXPECT_EQ(action.GetStatus(), actions::kActionStatusFailed) << "NetworkDiagnostic addr=" << badScopeAddr;
            cJSON_Delete(req);
        }
        {
            cJSON *req = BuildResetDiagCountersActionRequest(badScopeAddr, "ipv6");
            ASSERT_NE(req, nullptr);
            EXPECT_TRUE(mServices->GetActionsList().ValidateRequest(req));
            cJSON                           *attributes = cJSON_GetObjectItemCaseSensitive(req, "attributes");
            actions::ResetDiagnosticCounters action(*attributes, *mServices);
            action.Update();
            EXPECT_EQ(action.GetStatus(), actions::kActionStatusFailed)
                << "ResetDiagnosticCounters addr=" << badScopeAddr;
            cJSON_Delete(req);
        }
        {
            cJSON *req = BuildEnergyScanActionRequest(badScopeAddr, "ipv6");
            ASSERT_NE(req, nullptr);
            EXPECT_TRUE(mServices->GetActionsList().ValidateRequest(req));
            cJSON              *attributes = cJSON_GetObjectItemCaseSensitive(req, "attributes");
            actions::EnergyScan action(*attributes, *mServices);
            action.Update();
            EXPECT_EQ(action.GetStatus(), actions::kActionStatusFailed) << "EnergyScan addr=" << badScopeAddr;
            cJSON_Delete(req);
        }
    }
}

// 11. Multicast IPv6 validation, scope filtering, action gating, and MeshDiag query TLV rejection.
TEST_F(RestNetworkDiagTest, MulticastIpv6ValidationAndLookupScope)
{
    const std::string realmLocalAllNodes =
        Ip6AddressToString(*otThreadGetRealmLocalAllThreadNodesMulticastAddress(GetInstance()));
    const std::string linkLocalAllNodes =
        Ip6AddressToString(*otThreadGetLinkLocalAllThreadNodesMulticastAddress(GetInstance()));

    const std::vector<std::string> validMulticast = {
        "ff02::1", "ff02::2", "ff03::1", "ff03::2", "ff03::fc", "FF03::1", linkLocalAllNodes, realmLocalAllNodes,
    };
    const std::vector<std::string> invalidMulticast = {
        "ff00::1",
        "ff01::1",
        "ff04::1",
        "ff05::1",
        "ff08::1",
        "ff0e::1",
        "ff0f::1",
        "ff02::",
        "ff03::",
        "ff23::1",
        "ff43::1",
        "ff53::1",
        "ff72::1",
        "ff73::1",
        "ff83::1",
        "ff33:41::1",
        "ff33:0140:fdde:ad00:beef::1",
        "ff33:40:fdde:ad00:beef::",
    };

    otIp6Address addr;
    otIp6Address expected;
    ASSERT_EQ(otIp6AddressFromString("fe80::1234", &expected), OT_ERROR_NONE);

    Services nullServices;
    nullServices.Init(nullptr);

    for (const std::string &mcast : validMulticast)
    {
        for (const std::string &destType : std::vector<std::string>{"ipv6", ""})
        {
            // getNetworkDiagnosticTask and resetNetworkDiagCounterTask accept valid TMF multicast.
            cJSON *diagReq = BuildNetworkDiagnosticActionRequest(mcast, destType);
            ASSERT_NE(diagReq, nullptr);
            EXPECT_TRUE(mServices->GetActionsList().ValidateRequest(diagReq))
                << "Expected valid diag multicast: " << mcast << " type=" << destType;
            cJSON_Delete(diagReq);

            cJSON *resetReq = BuildResetDiagCountersActionRequest(mcast, destType);
            ASSERT_NE(resetReq, nullptr);
            EXPECT_TRUE(mServices->GetActionsList().ValidateRequest(resetReq))
                << "Expected valid reset multicast: " << mcast << " type=" << destType;
            cJSON_Delete(resetReq);

            // getEnergyScanTask remains unicast-only and rejects multicast.
            cJSON *scanReq = BuildEnergyScanActionRequest(mcast, destType);
            ASSERT_NE(scanReq, nullptr);
            EXPECT_FALSE(mServices->GetActionsList().ValidateRequest(scanReq))
                << "Expected EnergyScan to reject multicast: " << mcast << " type=" << destType;
            cJSON_Delete(scanReq);
        }

        // LookupAddress accepts TMF multicast when allowed (including with null otInstance) and rejects when not.
        otIp6Address parsed;
        ASSERT_EQ(otIp6AddressFromString(mcast.c_str(), &parsed), OT_ERROR_NONE);
        EXPECT_EQ(mServices->LookupAddress(mcast.c_str(), kAddressTypeIpv6, addr, /* aAllowMulticast */ true),
                  OT_ERROR_NONE);
        EXPECT_TRUE(otIp6IsAddressEqual(&addr, &parsed));
        EXPECT_EQ(nullServices.LookupAddress(mcast.c_str(), kAddressTypeIpv6, addr, /* aAllowMulticast */ true),
                  OT_ERROR_NONE);
        EXPECT_TRUE(otIp6IsAddressEqual(&addr, &parsed));

        addr = expected;
        EXPECT_EQ(mServices->LookupAddress(mcast.c_str(), kAddressTypeIpv6, addr, /* aAllowMulticast */ false),
                  OT_ERROR_PARSE);
        EXPECT_TRUE(otIp6IsAddressEqual(&addr, &expected));
    }

    for (const std::string &badMcast : invalidMulticast)
    {
        cJSON *diagReq = BuildNetworkDiagnosticActionRequest(badMcast, "ipv6");
        EXPECT_FALSE(mServices->GetActionsList().ValidateRequest(diagReq)) << "badMcast=" << badMcast;
        cJSON_Delete(diagReq);

        cJSON *resetReq = BuildResetDiagCountersActionRequest(badMcast, "ipv6");
        EXPECT_FALSE(mServices->GetActionsList().ValidateRequest(resetReq)) << "badMcast=" << badMcast;
        cJSON_Delete(resetReq);

        cJSON *scanReq = BuildEnergyScanActionRequest(badMcast, "ipv6");
        EXPECT_FALSE(mServices->GetActionsList().ValidateRequest(scanReq)) << "badMcast=" << badMcast;
        cJSON_Delete(scanReq);

        addr = expected;
        EXPECT_EQ(mServices->LookupAddress(badMcast.c_str(), kAddressTypeIpv6, addr, /* aAllowMulticast */ true),
                  OT_ERROR_INVALID_ARGS)
            << "badMcast=" << badMcast;
        EXPECT_TRUE(otIp6IsAddressEqual(&addr, &expected));
    }

    // MeshDiag query pseudo-TLVs are rejected for multicast getNetworkDiagnosticTask but still allowed for unicast.
    const std::string selfMlEid = GetSelfMlEidString();
    for (const std::string &queryTlv : std::vector<std::string>{"children", "childIpv6Addresses", "routerNeighbors"})
    {
        cJSON *mcastReq = BuildNetworkDiagnosticActionRequest("ff03::1", "ipv6", 2, {"extAddress", queryTlv});
        EXPECT_FALSE(mServices->GetActionsList().ValidateRequest(mcastReq)) << "queryTlv=" << queryTlv;
        cJSON_Delete(mcastReq);

        cJSON *unicastReq = BuildNetworkDiagnosticActionRequest(selfMlEid, "ipv6", 2, {"extAddress", queryTlv});
        EXPECT_TRUE(mServices->GetActionsList().ValidateRequest(unicastReq)) << "queryTlv=" << queryTlv;
        cJSON_Delete(unicastReq);
    }

    // Defense-in-depth: StartDiagnosticsRequest rejects MeshDiag query TLVs and non-TMF scopes on multicast.
    otIp6Address mcastAddr;
    ASSERT_EQ(otIp6AddressFromString("ff03::1", &mcastAddr), OT_ERROR_NONE);
    uint8_t queryTlvs[] = {OT_NETWORK_DIAGNOSTIC_TLV_EXT_ADDRESS, OT_NETWORK_DIAGNOSTIC_TLV_CHILD};
    EXPECT_EQ(GetDiagHandler().StartDiagnosticsRequest(mcastAddr, queryTlvs, sizeof(queryTlvs), Seconds(1)),
              OT_ERROR_INVALID_ARGS);

    otIp6Address globalMcast;
    ASSERT_EQ(otIp6AddressFromString("ff0e::1", &globalMcast), OT_ERROR_NONE);
    uint8_t normalTlvs[] = {OT_NETWORK_DIAGNOSTIC_TLV_EXT_ADDRESS, OT_NETWORK_DIAGNOSTIC_TLV_SHORT_ADDRESS};
    EXPECT_EQ(GetDiagHandler().StartDiagnosticsRequest(globalMcast, normalTlvs, sizeof(normalTlvs), Seconds(1)),
              OT_ERROR_INVALID_ARGS);
}

// 12. End-to-end multicast getNetworkDiagnosticTask (including zero-response group) and resetNetworkDiagCounterTask.
TEST_F(RestNetworkDiagTest, MulticastDiagnosticAndResetActionsCompleteWithToManyResults)
{
    const std::string expectedExtAddr = GetSelfExtAddrString();
    const std::string realmLocalAllNodes =
        Ip6AddressToString(*otThreadGetRealmLocalAllThreadNodesMulticastAddress(GetInstance()));

    // Clear devices collection to prove multicast ipv6 destinations do not depend on /api/devices.
    mServices->GetDevicesCollection().DeleteAll();

    struct MulticastCase
    {
        std::string mDestination;
        std::string mDestinationType;
        size_t      mExpectedResults;
    };

    const std::vector<MulticastCase> cases = {
        {"ff03::1", "ipv6", 1},          {"ff03::2", "", 1},        {"ff02::1", "", 1},
        {realmLocalAllNodes, "ipv6", 1}, {"ff03::1234", "ipv6", 0},
    };

    for (const auto &tc : cases)
    {
        cJSON *req = BuildNetworkDiagnosticActionRequest(tc.mDestination, tc.mDestinationType, /* aTimeoutSec */ 1);
        ASSERT_NE(req, nullptr);
        ASSERT_TRUE(mServices->GetActionsList().ValidateRequest(req));

        std::string actionUuid;
        ASSERT_EQ(mServices->GetActionsList().CreateAction(req, actionUuid), OT_ERROR_NONE);
        cJSON_Delete(req);

        actions::BasicActions *action = mServices->GetActionsList().GetItem(actionUuid);
        ASSERT_NE(action, nullptr);

        MainloopProcessUntil(mMainloop, 3, [action]() { return !action->IsPendingOrActive(); });
        EXPECT_EQ(action->GetStatus(), actions::kActionStatusCompleted) << "dest=" << tc.mDestination;

        cJSON *actionJson = cJSON_Parse(action->ToJsonApiItem({}).c_str());
        ASSERT_NE(actionJson, nullptr);

        cJSON *attrs    = cJSON_GetObjectItemCaseSensitive(actionJson, "attributes");
        cJSON *status   = (attrs != nullptr) ? cJSON_GetObjectItemCaseSensitive(attrs, "status") : nullptr;
        cJSON *destType = (attrs != nullptr) ? cJSON_GetObjectItemCaseSensitive(attrs, "destinationType") : nullptr;
        ASSERT_TRUE(cJSON_IsString(status));
        EXPECT_STREQ(status->valuestring, "completed");
        ASSERT_TRUE(cJSON_IsString(destType));
        EXPECT_STREQ(destType->valuestring, "ipv6");

        cJSON *relationships = cJSON_GetObjectItemCaseSensitive(actionJson, "relationships");
        ASSERT_NE(relationships, nullptr);
        cJSON *result = cJSON_GetObjectItemCaseSensitive(relationships, "result");
        ASSERT_NE(result, nullptr);
        cJSON *data = cJSON_GetObjectItemCaseSensitive(result, "data");
        ASSERT_TRUE(cJSON_IsArray(data)) << "Expected to-many array for multicast dest=" << tc.mDestination;
        ASSERT_EQ(static_cast<size_t>(cJSON_GetArraySize(data)), tc.mExpectedResults);

        if (tc.mExpectedResults == 1)
        {
            cJSON *entry  = cJSON_GetArrayItem(data, 0);
            cJSON *type   = cJSON_GetObjectItemCaseSensitive(entry, "type");
            cJSON *itemId = cJSON_GetObjectItemCaseSensitive(entry, "id");
            ASSERT_TRUE(cJSON_IsString(type));
            EXPECT_STREQ(type->valuestring, "diagnostics");
            ASSERT_TRUE(cJSON_IsString(itemId));

            BasicDiagnostics *diagItem = mServices->GetDiagnosticsCollection().GetItem(itemId->valuestring);
            ASSERT_NE(diagItem, nullptr);
            cJSON *diagJson    = cJSON_Parse(diagItem->ToJsonApiItem({}).c_str());
            cJSON *diagAttrs   = cJSON_GetObjectItemCaseSensitive(diagJson, "attributes");
            cJSON *diagExtAddr = cJSON_GetObjectItemCaseSensitive(diagAttrs, "extAddress");
            ASSERT_TRUE(cJSON_IsString(diagExtAddr));
            EXPECT_EQ(StringUtils::ToLowercase(diagExtAddr->valuestring), expectedExtAddr);
            cJSON_Delete(diagJson);
        }

        cJSON_Delete(actionJson);
    }

    // ResetDiagnosticCounters completes with explicit and omitted destinationType for multicast IPv6.
    for (const auto &tc :
         std::vector<std::pair<std::string, std::string>>{{"ff03::1", "ipv6"}, {"ff03::2", ""}, {"ff02::1", "ipv6"}})
    {
        cJSON *req = BuildResetDiagCountersActionRequest(tc.first, tc.second);
        ASSERT_NE(req, nullptr);
        ASSERT_TRUE(mServices->GetActionsList().ValidateRequest(req));

        cJSON                           *attributes = cJSON_GetObjectItemCaseSensitive(req, "attributes");
        actions::ResetDiagnosticCounters action(*attributes, *mServices);
        action.Update();
        EXPECT_EQ(action.GetStatus(), actions::kActionStatusCompleted) << "dest=" << tc.first;

        cJSON *actionJson = cJSON_Parse(action.ToJsonApiItem({}).c_str());
        ASSERT_NE(actionJson, nullptr);
        cJSON *attrs = cJSON_GetObjectItemCaseSensitive(actionJson, "attributes");
        cJSON *dt    = cJSON_GetObjectItemCaseSensitive(attrs, "destinationType");
        ASSERT_TRUE(cJSON_IsString(dt));
        EXPECT_STREQ(dt->valuestring, "ipv6");
        cJSON_Delete(actionJson);
        cJSON_Delete(req);
    }
}

// 13. Multicast NetworkDiagHandler collects multiple responders in deterministic order, waits until timeout,
//     ignores stale entries, and enforces unicast/multicast mode isolation.
TEST_F(RestNetworkDiagTest, MulticastHandlerCollectsMultipleRespondersAndEnforcesMode)
{
    const otMeshLocalPrefix *mlPrefix = otThreadGetMeshLocalPrefix(GetInstance());
    ASSERT_NE(mlPrefix, nullptr);

    auto makeRlocAddr = [mlPrefix](uint16_t aRloc16) {
        otIp6Address addr = {};
        memcpy(addr.mFields.m8, mlPrefix->m8, sizeof(mlPrefix->m8));
        addr.mFields.m8[11] = 0xff;
        addr.mFields.m8[12] = 0xfe;
        addr.mFields.m8[14] = static_cast<uint8_t>(aRloc16 >> 8);
        addr.mFields.m8[15] = static_cast<uint8_t>(aRloc16 & 0xff);
        return addr;
    };

    auto makeDiagMessage = [&](uint16_t aRloc16, const otExtAddress &aExtAddr) {
        uint8_t payload[14] = {
            OT_NETWORK_DIAGNOSTIC_TLV_EXT_ADDRESS,
            8,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            OT_NETWORK_DIAGNOSTIC_TLV_SHORT_ADDRESS,
            2,
            static_cast<uint8_t>(aRloc16 >> 8),
            static_cast<uint8_t>(aRloc16 & 0xff),
        };
        memcpy(&payload[2], aExtAddr.m8, OT_EXT_ADDRESS_SIZE);
        otMessage *msg = otIp6NewMessage(GetInstance(), nullptr);
        EXPECT_NE(msg, nullptr);
        EXPECT_EQ(otMessageAppend(msg, payload, sizeof(payload)), OT_ERROR_NONE);
        return msg;
    };

    cJSON *req = BuildNetworkDiagnosticActionRequest("ff03::1", "ipv6", /* aTimeoutSec */ 5);
    ASSERT_NE(req, nullptr);
    cJSON                     *attributes = cJSON_GetObjectItemCaseSensitive(req, "attributes");
    actions::NetworkDiagnostic action(*attributes, *mServices);

    action.Update();
    ASSERT_EQ(action.GetStatus(), actions::kActionStatusActive);

    // Clear loopback self entry so we test deterministic multi-responder ingestion cleanly.
    GetDiagSet().clear();

    const otExtAddress ext1 = {{0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x01}};
    const otExtAddress ext2 = {{0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x02}};
    const otExtAddress ext3 = {{0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x03}};
    const otExtAddress ext4 = {{0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x04}};

    // Deliver responses out of RLOC16 order from distinct unicast peer addresses.
    for (const auto &responder :
         std::vector<std::pair<uint16_t, otExtAddress>>{{0x0c00, ext3}, {0x0400, ext1}, {0x0800, ext2}})
    {
        otMessage    *msg     = makeDiagMessage(responder.first, responder.second);
        otMessageInfo msgInfo = {};
        msgInfo.mPeerAddr     = makeRlocAddr(responder.first);
        InvokeDiagnosticResponseHandler(OT_ERROR_NONE, msg, &msgInfo);
        otMessageFree(msg);
    }

    // Verify Services::Update clamps mainloop timeout to the active diagnostic deadline.
    {
        MainloopContext ctx = {};
        ctx.mTimeout.tv_sec = 60;
        mServices->Update(ctx);
        EXPECT_LE(ctx.mTimeout.tv_sec, 5);
    }

    // Multicast collection must not populate MeshDiag query maps and must stay active until timeout.
    EXPECT_TRUE(GetChildTables().empty());
    EXPECT_TRUE(GetChildIps().empty());
    EXPECT_TRUE(GetRouterNeighbors().empty());

    ProcessDiagHandler();
    action.Update();
    EXPECT_EQ(action.GetStatus(), actions::kActionStatusActive);

    // Inject a stale entry (mStartTime < mRequestStartTime) and verify it is excluded.
    const auto   staleTime = GetRequestStartTime() - std::chrono::seconds(10);
    otIp6Address stalePeer = makeRlocAddr(0x1000);
    GetDiagSet()[0x1000]   = MakeDiagInfo(0x1000, ext4, &stalePeer, {stalePeer}, staleTime);

    // Expire the collection deadline and verify completion with all 3 fresh items sorted by RLOC16.
    SetRequestTimeout(std::chrono::steady_clock::now() - std::chrono::seconds(1));
    ProcessDiagHandler();

    // Mode and group mismatch checks: unicast or a different multicast group must not read back an ff03::1 request.
    std::vector<std::string> mismatchUuids;
    EXPECT_EQ(GetDiagHandler().GetDiagnosticsStatus(GetSelfMlEidString().c_str(), kAddressTypeIpv6, mismatchUuids),
              OT_ERROR_INVALID_ARGS);
    EXPECT_TRUE(mismatchUuids.empty());
    EXPECT_EQ(GetDiagHandler().GetDiagnosticsStatus("ff02::1", kAddressTypeIpv6, mismatchUuids), OT_ERROR_INVALID_ARGS);
    EXPECT_TRUE(mismatchUuids.empty());

    action.Update();
    ASSERT_EQ(action.GetStatus(), actions::kActionStatusCompleted);

    cJSON *actionJson = cJSON_Parse(action.ToJsonApiItem({}).c_str());
    ASSERT_NE(actionJson, nullptr);
    cJSON *relationships = cJSON_GetObjectItemCaseSensitive(actionJson, "relationships");
    cJSON *result = (relationships != nullptr) ? cJSON_GetObjectItemCaseSensitive(relationships, "result") : nullptr;
    cJSON *data   = (result != nullptr) ? cJSON_GetObjectItemCaseSensitive(result, "data") : nullptr;
    ASSERT_TRUE(cJSON_IsArray(data));
    ASSERT_EQ(cJSON_GetArraySize(data), 3);

    const std::vector<std::string> expectedOrder = {"1111111111111101", "2222222222222202", "3333333333333303"};
    for (int i = 0; i < 3; ++i)
    {
        cJSON *entry  = cJSON_GetArrayItem(data, i);
        cJSON *itemId = cJSON_GetObjectItemCaseSensitive(entry, "id");
        ASSERT_TRUE(cJSON_IsString(itemId));
        BasicDiagnostics *diagItem = mServices->GetDiagnosticsCollection().GetItem(itemId->valuestring);
        ASSERT_NE(diagItem, nullptr);

        cJSON *diagJson    = cJSON_Parse(diagItem->ToJsonApiItem({}).c_str());
        cJSON *diagAttrs   = cJSON_GetObjectItemCaseSensitive(diagJson, "attributes");
        cJSON *diagExtAddr = cJSON_GetObjectItemCaseSensitive(diagAttrs, "extAddress");
        ASSERT_TRUE(cJSON_IsString(diagExtAddr));
        EXPECT_EQ(StringUtils::ToLowercase(diagExtAddr->valuestring), expectedOrder[static_cast<size_t>(i)]);
        cJSON_Delete(diagJson);
    }

    cJSON_Delete(actionJson);
    cJSON_Delete(req);

    // Reverse mode mismatch check: multicast destination string must not read back a unicast request.
    const auto now = std::chrono::steady_clock::now();
    GetDiagSet().clear();
    SetWaitingSingleRequestState(Seconds(5), now);
    otIp6Address peer1   = makeRlocAddr(0x0400);
    GetDiagSet()[0x0400] = MakeDiagInfo(0x0400, ext1, &peer1, {peer1}, now);
    SetFinishedState();
    EXPECT_EQ(GetDiagHandler().GetDiagnosticsStatus("ff03::1", kAddressTypeIpv6, mismatchUuids), OT_ERROR_INVALID_ARGS);
    EXPECT_TRUE(mismatchUuids.empty());
    GetDiagHandler().StopDiagnosticsRequest();

    // Queued multicast action whose timeout already elapsed while pending must stop instead of completing with [].
    {
        cJSON      *zeroReq = BuildNetworkDiagnosticActionRequest("ff03::1", "ipv6", /* aTimeoutSec */ 0);
        std::string zeroId;
        ASSERT_EQ(mServices->GetActionsList().CreateAction(zeroReq, zeroId), OT_ERROR_NONE);
        cJSON_Delete(zeroReq);

        actions::BasicActions *zeroAction = mServices->GetActionsList().GetItem(zeroId);
        ASSERT_NE(zeroAction, nullptr);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        mServices->GetActionsList().UpdateAllActions();
        EXPECT_EQ(zeroAction->GetStatus(), actions::kActionStatusStopped);

        cJSON *zeroJson = cJSON_Parse(zeroAction->ToJsonApiItem({}).c_str());
        ASSERT_NE(zeroJson, nullptr);
        EXPECT_EQ(cJSON_GetObjectItemCaseSensitive(zeroJson, "relationships"), nullptr);
        cJSON_Delete(zeroJson);
    }

    // Active multicast action whose IsBeyondTimeout() fires before NetworkDiagHandler::Process() still completes.
    {
        cJSON *raceReq = BuildNetworkDiagnosticActionRequest("ff03::1", "ipv6", /* aTimeoutSec */ 1);
        ASSERT_NE(raceReq, nullptr);
        cJSON                     *raceAttrs = cJSON_GetObjectItemCaseSensitive(raceReq, "attributes");
        actions::NetworkDiagnostic raceAction(*raceAttrs, *mServices);

        raceAction.Update();
        ASSERT_EQ(raceAction.GetStatus(), actions::kActionStatusActive);

        while (!raceAction.IsBeyondTimeout())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }

        // Call OnTimeout() directly without a preceding ProcessDiagHandler() to exercise the timeout-race guard.
        raceAction.OnTimeout();
        EXPECT_EQ(raceAction.GetStatus(), actions::kActionStatusCompleted);
        cJSON_Delete(raceReq);
    }

    // Multi-part DIAG_GET.ans continuations without SHORT_ADDRESS merge into the same responder entry
    // (via RLOC peer recovery for Realm-Local multicast and Answer 0 mPeerAddr matching for Link-Local multicast).
    {
        auto makeVersionMessage = [&](uint16_t aVersion) {
            uint8_t payload[4] = {
                OT_NETWORK_DIAGNOSTIC_TLV_VERSION,
                2,
                static_cast<uint8_t>(aVersion >> 8),
                static_cast<uint8_t>(aVersion & 0xff),
            };
            otMessage *msg = otIp6NewMessage(GetInstance(), nullptr);
            EXPECT_NE(msg, nullptr);
            EXPECT_EQ(otMessageAppend(msg, payload, sizeof(payload)), OT_ERROR_NONE);
            return msg;
        };

        cJSON *mpReq = BuildNetworkDiagnosticActionRequest("ff03::1", "ipv6", /* aTimeoutSec */ 5, {"threadVersion"});
        ASSERT_NE(mpReq, nullptr);
        cJSON                     *mpAttrs = cJSON_GetObjectItemCaseSensitive(mpReq, "attributes");
        actions::NetworkDiagnostic mpAction(*mpAttrs, *mServices);

        mpAction.Update();
        ASSERT_EQ(mpAction.GetStatus(), actions::kActionStatusActive);
        GetDiagSet().clear();

        // Responder 1 (RLOC 0x0400): continuation arrives before Answer 0 -> correlated by RLOC peer address.
        otMessageInfo rlocInfo = {};
        rlocInfo.mPeerAddr     = makeRlocAddr(0x0400);
        otMessage *verMsg1     = makeVersionMessage(4);
        otMessage *baseMsg1    = makeDiagMessage(0x0400, ext1);
        InvokeDiagnosticResponseHandler(OT_ERROR_NONE, verMsg1, &rlocInfo);
        InvokeDiagnosticResponseHandler(OT_ERROR_NONE, baseMsg1, &rlocInfo);
        otMessageFree(verMsg1);
        otMessageFree(baseMsg1);

        // Responder 2 (RLOC 0x0800): Link-Local peer -> Answer 0 records mPeerAddr, Answer 1 matches mPeerAddr.
        otMessageInfo llInfo = {};
        ASSERT_EQ(otIp6AddressFromString("fe80::2", &llInfo.mPeerAddr), OT_ERROR_NONE);
        otMessage *baseMsg2 = makeDiagMessage(0x0800, ext2);
        otMessage *verMsg2  = makeVersionMessage(5);
        InvokeDiagnosticResponseHandler(OT_ERROR_NONE, baseMsg2, &llInfo);
        InvokeDiagnosticResponseHandler(OT_ERROR_NONE, verMsg2, &llInfo);
        otMessageFree(baseMsg2);
        otMessageFree(verMsg2);

        SetRequestTimeout(std::chrono::steady_clock::now() - std::chrono::seconds(1));
        ProcessDiagHandler();
        mpAction.Update();
        ASSERT_EQ(mpAction.GetStatus(), actions::kActionStatusCompleted);

        cJSON *mpJson = cJSON_Parse(mpAction.ToJsonApiItem({}).c_str());
        ASSERT_NE(mpJson, nullptr);
        cJSON *mpRel    = cJSON_GetObjectItemCaseSensitive(mpJson, "relationships");
        cJSON *mpResult = (mpRel != nullptr) ? cJSON_GetObjectItemCaseSensitive(mpRel, "result") : nullptr;
        cJSON *mpData   = (mpResult != nullptr) ? cJSON_GetObjectItemCaseSensitive(mpResult, "data") : nullptr;
        ASSERT_TRUE(cJSON_IsArray(mpData));
        ASSERT_EQ(cJSON_GetArraySize(mpData), 2);

        const std::vector<std::pair<std::string, int>> expectedMultiPart = {
            {"1111111111111101", 4},
            {"2222222222222202", 5},
        };
        for (int i = 0; i < 2; ++i)
        {
            cJSON *entry  = cJSON_GetArrayItem(mpData, i);
            cJSON *itemId = cJSON_GetObjectItemCaseSensitive(entry, "id");
            ASSERT_TRUE(cJSON_IsString(itemId));
            BasicDiagnostics *diagItem = mServices->GetDiagnosticsCollection().GetItem(itemId->valuestring);
            ASSERT_NE(diagItem, nullptr);

            cJSON *diagJson = cJSON_Parse(diagItem->ToJsonApiItem({}).c_str());
            cJSON *attrs    = cJSON_GetObjectItemCaseSensitive(diagJson, "attributes");
            cJSON *extItem  = cJSON_GetObjectItemCaseSensitive(attrs, "extAddress");
            cJSON *verItem  = cJSON_GetObjectItemCaseSensitive(attrs, "threadVersion");
            ASSERT_TRUE(cJSON_IsString(extItem));
            ASSERT_TRUE(cJSON_IsNumber(verItem));
            EXPECT_EQ(StringUtils::ToLowercase(extItem->valuestring), expectedMultiPart[static_cast<size_t>(i)].first);
            EXPECT_EQ(verItem->valueint, expectedMultiPart[static_cast<size_t>(i)].second);
            cJSON_Delete(diagJson);
        }

        cJSON_Delete(mpJson);
        cJSON_Delete(mpReq);
    }
}

// 14. Unicast getNetworkDiagnosticTask sends only 1 DIAG_GET.req (no immediate retry on tick 0) and completes
//     immediately when DIAG_GET.rsp legitimately omits unsupported/optional TLVs, unblocking queued peers.
TEST_F(RestNetworkDiagTest, UnicastDiagCompletesImmediatelyWhenOptionalTlvsOmitted)
{
    const uint16_t     peerRloc16 = otThreadGetRloc16(GetInstance()) ^ 0x0400;
    const otExtAddress peerExt    = {{0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff, 0x00, 0x11}};

    otIp6Address peerRlocAddr   = *otThreadGetRloc(GetInstance());
    peerRlocAddr.mFields.m16[7] = htons(peerRloc16);

    char peerRlocHex[8];
    snprintf(peerRlocHex, sizeof(peerRlocHex), "0x%04x", peerRloc16);

    const std::vector<std::string> requestedTypes = {
        "extAddress", "rloc16",      "route",           "childTable",    "connectivity",
        "vendorName", "vendorModel", "vendorSwVersion", "lDevIdSubject", "iDevIdCert",
    };

    cJSON *req1 = BuildNetworkDiagnosticActionRequest(peerRlocHex, "rloc", /* aTimeoutSec */ 10, requestedTypes);
    cJSON *req2 = BuildNetworkDiagnosticActionRequest(GetSelfRlocHexString(), "rloc", /* aTimeoutSec */ 10,
                                                      {"extAddress", "rloc16"});
    ASSERT_NE(req1, nullptr);
    ASSERT_NE(req2, nullptr);

    const uint16_t coapBefore = GetCoapQueueCount();

    std::string actionId1;
    std::string actionId2;
    ASSERT_EQ(mServices->GetActionsList().CreateAction(req1, actionId1), OT_ERROR_NONE);
    cJSON_Delete(req1);

    actions::BasicActions *action1 = mServices->GetActionsList().GetItem(actionId1);
    ASSERT_NE(action1, nullptr);

    // Start action1 first so action2 deterministically queues behind it regardless of UUID hash order.
    mServices->GetActionsList().UpdateAllActions();
    ASSERT_EQ(action1->GetStatus(), actions::kActionStatusActive);

    ASSERT_EQ(mServices->GetActionsList().CreateAction(req2, actionId2), OT_ERROR_NONE);
    cJSON_Delete(req2);

    actions::BasicActions *action2 = mServices->GetActionsList().GetItem(actionId2);
    ASSERT_NE(action2, nullptr);

    mServices->GetActionsList().UpdateAllActions();
    ASSERT_EQ(action1->GetStatus(), actions::kActionStatusActive);
    ASSERT_EQ(action2->GetStatus(), actions::kActionStatusPending);
    EXPECT_EQ(GetCoapQueueCount(), coapBefore + 1);
    EXPECT_EQ(GetRetries(), 0U);
    EXPECT_TRUE(IsDiagGetRequestInFlight());

    // Immediate Process() call and even a call after >500ms must not send duplicate retries while confirmable
    // DIAG_GET.req is still in flight.
    ProcessDiagHandler();
    EXPECT_EQ(GetCoapQueueCount(), coapBefore + 1);
    EXPECT_EQ(GetRetries(), 0U);
    EXPECT_TRUE(IsDiagGetRequestInFlight());

    SetTimeLastAttempt(std::chrono::steady_clock::now() - std::chrono::milliseconds(500));
    ProcessDiagHandler();
    EXPECT_EQ(GetCoapQueueCount(), coapBefore + 1);
    EXPECT_EQ(GetRetries(), 0U);
    EXPECT_TRUE(IsDiagGetRequestInFlight());

    {
        MainloopContext ctx = {};
        ctx.mTimeout.tv_sec = 60;
        mServices->Update(ctx);
        EXPECT_GT(ctx.mTimeout.tv_sec, 5);
        EXPECT_LE(ctx.mTimeout.tv_sec, 10);
    }

    // Peer responds with only EXT_ADDRESS, SHORT_ADDRESS, CONNECTIVITY, ROUTE, and CHILD_TABLE (omitting vendor* and
    // CCM TLVs).
    const uint8_t payload[] = {
        OT_NETWORK_DIAGNOSTIC_TLV_EXT_ADDRESS,
        8,
        peerExt.m8[0],
        peerExt.m8[1],
        peerExt.m8[2],
        peerExt.m8[3],
        peerExt.m8[4],
        peerExt.m8[5],
        peerExt.m8[6],
        peerExt.m8[7],
        OT_NETWORK_DIAGNOSTIC_TLV_SHORT_ADDRESS,
        2,
        static_cast<uint8_t>(peerRloc16 >> 8),
        static_cast<uint8_t>(peerRloc16 & 0xff),
        OT_NETWORK_DIAGNOSTIC_TLV_CONNECTIVITY,
        10,
        0,
        1,
        0,
        0,
        1,
        1,
        2,
        0x05,
        0x00,
        1,
        OT_NETWORK_DIAGNOSTIC_TLV_ROUTE,
        10,
        1,
        0x80,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0x00,
        OT_NETWORK_DIAGNOSTIC_TLV_CHILD_TABLE,
        0,
    };
    otMessage *msg = otIp6NewMessage(GetInstance(), nullptr);
    ASSERT_NE(msg, nullptr);
    ASSERT_EQ(otMessageAppend(msg, payload, sizeof(payload)), OT_ERROR_NONE);

    otMessageInfo msgInfo = {};
    msgInfo.mPeerAddr     = peerRlocAddr;
    InvokeDiagnosticResponseHandler(OT_ERROR_NONE, msg, &msgInfo);
    otMessageFree(msg);

    EXPECT_FALSE(IsDiagGetRequestInFlight());

    // Mainloop Update() should request immediate wakeup now that DIAG_GET.rsp has arrived.
    {
        MainloopContext ctx = {};
        ctx.mTimeout.tv_sec = 60;
        mServices->Update(ctx);
        EXPECT_EQ(ctx.mTimeout.tv_sec, 0);
        EXPECT_EQ(ctx.mTimeout.tv_usec, 0);
    }

    // Process() completes action1 immediately without waiting for the 10-second timeout.
    ProcessDiagHandler();
    EXPECT_EQ(GetRequestState(), RequestState::kDone);
    EXPECT_EQ(GetCoapQueueCount(), coapBefore + 1);

    mServices->GetActionsList().UpdateAllActions();
    ASSERT_EQ(action1->GetStatus(), actions::kActionStatusCompleted);

    cJSON *actionJson = cJSON_Parse(action1->ToJsonApiItem({}).c_str());
    ASSERT_NE(actionJson, nullptr);
    cJSON *rel      = cJSON_GetObjectItemCaseSensitive(actionJson, "relationships");
    cJSON *result   = (rel != nullptr) ? cJSON_GetObjectItemCaseSensitive(rel, "result") : nullptr;
    cJSON *data     = (result != nullptr) ? cJSON_GetObjectItemCaseSensitive(result, "data") : nullptr;
    cJSON *resultId = (data != nullptr) ? cJSON_GetObjectItemCaseSensitive(data, "id") : nullptr;
    ASSERT_TRUE(cJSON_IsString(resultId));

    BasicDiagnostics *diagItem = mServices->GetDiagnosticsCollection().GetItem(resultId->valuestring);
    ASSERT_NE(diagItem, nullptr);
    cJSON *diagJson = cJSON_Parse(diagItem->ToJsonApiItem({}).c_str());
    ASSERT_NE(diagJson, nullptr);
    cJSON *attrs = cJSON_GetObjectItemCaseSensitive(diagJson, "attributes");
    ASSERT_NE(attrs, nullptr);
    EXPECT_NE(cJSON_GetObjectItemCaseSensitive(attrs, "extAddress"), nullptr);
    EXPECT_NE(cJSON_GetObjectItemCaseSensitive(attrs, "connectivity"), nullptr);
    EXPECT_NE(cJSON_GetObjectItemCaseSensitive(attrs, "route"), nullptr);
    EXPECT_NE(cJSON_GetObjectItemCaseSensitive(attrs, "childTable"), nullptr);
    EXPECT_EQ(cJSON_GetObjectItemCaseSensitive(attrs, "vendorName"), nullptr);
    EXPECT_EQ(cJSON_GetObjectItemCaseSensitive(attrs, "vendorModel"), nullptr);
    EXPECT_EQ(cJSON_GetObjectItemCaseSensitive(attrs, "vendorSwVersion"), nullptr);
    cJSON_Delete(diagJson);
    cJSON_Delete(actionJson);

    MainloopProcessUntil(mMainloop, 3, [action2]() { return !action2->IsPendingOrActive(); });
    EXPECT_EQ(action2->GetStatus(), actions::kActionStatusCompleted);
}

// 15. Unicast getNetworkDiagnosticTask with MeshDiag query TLVs waits for a delayed DIAG_GET.rsp (>300ms) before
//     starting MeshDiag queries and returns populated routerNeighbors, children, and childIpv6Addresses.
TEST_F(RestNetworkDiagTest, UnicastDiagWithMeshDiagQueriesWaitsForDelayedResponse)
{
    const uint16_t      selfRloc16 = otThreadGetRloc16(GetInstance());
    const otExtAddress *selfExt    = otLinkGetExtendedAddress(GetInstance());
    const otIp6Address *selfMlEid  = otThreadGetMeshLocalEid(GetInstance());

    const std::vector<std::string> requestedTypes = {
        "extAddress", "rloc16", "children", "childIpv6Addresses", "routerNeighbors",
    };

    cJSON *req =
        BuildNetworkDiagnosticActionRequest(GetSelfMlEidString(), "ipv6", /* aTimeoutSec */ 10, requestedTypes);
    ASSERT_NE(req, nullptr);
    cJSON                     *attributes = cJSON_GetObjectItemCaseSensitive(req, "attributes");
    actions::NetworkDiagnostic action(*attributes, *mServices);

    action.Update();
    ASSERT_EQ(action.GetStatus(), actions::kActionStatusActive);
    EXPECT_EQ(GetRequestState(), RequestState::kWaiting);
    EXPECT_EQ(GetDiagQueryRequestState(), RequestState::kWaiting);
    EXPECT_EQ(GetRetries(), 0U);
    EXPECT_TRUE(IsDiagGetRequestInFlight());

    // Simulate >300ms passing across multiple Process() ticks while a large fragmented DIAG_GET.rsp is still in flight.
    for (int delayMs : {150, 300, 500, 1000})
    {
        SetTimeLastAttempt(std::chrono::steady_clock::now() - std::chrono::milliseconds(delayMs));
        ProcessDiagHandler();
        EXPECT_EQ(GetRequestState(), RequestState::kWaiting);
        EXPECT_EQ(GetDiagQueryRequestState(), RequestState::kWaiting);
        EXPECT_EQ(GetRetries(), 0U);
        EXPECT_TRUE(GetChildTables().empty());
        EXPECT_TRUE(GetChildIps().empty());
        EXPECT_TRUE(GetRouterNeighbors().empty());
    }

    // Deliver the delayed DIAG_GET.rsp for self router.
    uint8_t payload[14] = {
        OT_NETWORK_DIAGNOSTIC_TLV_EXT_ADDRESS,
        8,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        OT_NETWORK_DIAGNOSTIC_TLV_SHORT_ADDRESS,
        2,
        static_cast<uint8_t>(selfRloc16 >> 8),
        static_cast<uint8_t>(selfRloc16 & 0xff),
    };
    memcpy(&payload[2], selfExt->m8, OT_EXT_ADDRESS_SIZE);

    otMessage *msg = otIp6NewMessage(GetInstance(), nullptr);
    ASSERT_NE(msg, nullptr);
    ASSERT_EQ(otMessageAppend(msg, payload, sizeof(payload)), OT_ERROR_NONE);

    otMessageInfo msgInfo = {};
    msgInfo.mPeerAddr     = *selfMlEid;
    InvokeDiagnosticResponseHandler(OT_ERROR_NONE, msg, &msgInfo);
    otMessageFree(msg);

    ASSERT_EQ(GetChildTables().count(selfRloc16), 1U);
    ASSERT_EQ(GetChildIps().count(selfRloc16), 1U);
    ASSERT_EQ(GetRouterNeighbors().count(selfRloc16), 1U);

    ProcessDiagHandler();
    EXPECT_EQ(GetRequestState(), RequestState::kPending);
    EXPECT_EQ(GetDiagQueryRequestState(), RequestState::kPending);
    EXPECT_EQ(GetChildTables()[selfRloc16].mState, RequestState::kPending);

    otMeshDiagChildEntry childEntry = {};
    childEntry.mRloc16              = static_cast<uint16_t>(selfRloc16 + 1);
    childEntry.mExtAddress          = {{0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80}};
    childEntry.mRxOnWhenIdle        = true;
    otMeshDiagCancel(GetInstance());
    InvokeMeshChildTableResponseHandler(OT_ERROR_PENDING, &childEntry);
    InvokeMeshChildTableResponseHandler(OT_ERROR_NONE, nullptr);

    ProcessDiagHandler();
    EXPECT_EQ(GetDiagQueryRequestState(), RequestState::kPending);
    EXPECT_EQ(GetChildIps()[selfRloc16].mState, RequestState::kPending);

    DeviceIp6Addrs childIps = {};
    childIps.mRloc16        = childEntry.mRloc16;
    otIp6Address childAddr  = {};
    ASSERT_EQ(otIp6AddressFromString("fdde:ad00:beef::1234", &childAddr), OT_ERROR_NONE);
    childIps.mIp6Addrs.push_back(childAddr);
    GetChildIps()[selfRloc16].mChildren.push_back(childIps);
    otMeshDiagCancel(GetInstance());
    InvokeMeshChildIp6AddrResponseHandler(OT_ERROR_NONE, 0xfffe, nullptr);

    ProcessDiagHandler();
    EXPECT_EQ(GetDiagQueryRequestState(), RequestState::kPending);
    EXPECT_EQ(GetRouterNeighbors()[selfRloc16].mState, RequestState::kPending);

    otMeshDiagRouterNeighborEntry neighborEntry = {};
    neighborEntry.mRloc16                       = selfRloc16 ^ 0x0400;
    neighborEntry.mExtAddress                   = {{0x90, 0xa0, 0xb0, 0xc0, 0xd0, 0xe0, 0xf0, 0x01}};
    otMeshDiagCancel(GetInstance());
    InvokeMeshRouterNeighborsResponseHandler(OT_ERROR_PENDING, &neighborEntry);
    InvokeMeshRouterNeighborsResponseHandler(OT_ERROR_NONE, nullptr);

    ProcessDiagHandler();
    EXPECT_EQ(GetRequestState(), RequestState::kDone);
    EXPECT_EQ(GetDiagQueryRequestState(), RequestState::kDone);

    action.Update();
    ASSERT_EQ(action.GetStatus(), actions::kActionStatusCompleted);

    cJSON *actionJson = cJSON_Parse(action.ToJsonApiItem({}).c_str());
    ASSERT_NE(actionJson, nullptr);
    cJSON *rel      = cJSON_GetObjectItemCaseSensitive(actionJson, "relationships");
    cJSON *result   = (rel != nullptr) ? cJSON_GetObjectItemCaseSensitive(rel, "result") : nullptr;
    cJSON *data     = (result != nullptr) ? cJSON_GetObjectItemCaseSensitive(result, "data") : nullptr;
    cJSON *resultId = (data != nullptr) ? cJSON_GetObjectItemCaseSensitive(data, "id") : nullptr;
    ASSERT_TRUE(cJSON_IsString(resultId));

    BasicDiagnostics *diagItem = mServices->GetDiagnosticsCollection().GetItem(resultId->valuestring);
    ASSERT_NE(diagItem, nullptr);
    cJSON *diagJson = cJSON_Parse(diagItem->ToJsonApiItem({}).c_str());
    ASSERT_NE(diagJson, nullptr);
    cJSON *attrs = cJSON_GetObjectItemCaseSensitive(diagJson, "attributes");
    ASSERT_NE(attrs, nullptr);

    cJSON *children        = cJSON_GetObjectItemCaseSensitive(attrs, "children");
    cJSON *childIpv6Addrs  = cJSON_GetObjectItemCaseSensitive(attrs, "childIpv6Addresses");
    cJSON *routerNeighbors = cJSON_GetObjectItemCaseSensitive(attrs, "routerNeighbors");
    ASSERT_TRUE(cJSON_IsArray(children));
    ASSERT_TRUE(cJSON_IsArray(childIpv6Addrs));
    ASSERT_TRUE(cJSON_IsArray(routerNeighbors));
    EXPECT_EQ(cJSON_GetArraySize(children), 1);
    EXPECT_EQ(cJSON_GetArraySize(childIpv6Addrs), 1);
    EXPECT_EQ(cJSON_GetArraySize(routerNeighbors), 1);

    cJSON_Delete(diagJson);
    cJSON_Delete(actionJson);
    cJSON_Delete(req);
}

// 16. Unicast DIAG_GET.req retries after CoAP OT_ERROR_RESPONSE_TIMEOUT (and ignores non-matching error peers),
//     succeeds on retry, and transitions cleanly to kFailed on deadline expiration without running empty MeshDiag.
TEST_F(RestNetworkDiagTest, UnicastDiagCoapTimeoutRetriesAndNoResponseFailsCleanly)
{
    const uint16_t     peerRloc16  = otThreadGetRloc16(GetInstance()) ^ 0x0400;
    const uint16_t     otherRloc16 = otThreadGetRloc16(GetInstance()) ^ 0x0800;
    const otExtAddress peerExt     = {{0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28}};

    otIp6Address peerRlocAddr   = *otThreadGetRloc(GetInstance());
    peerRlocAddr.mFields.m16[7] = htons(peerRloc16);

    otIp6Address otherRlocAddr   = *otThreadGetRloc(GetInstance());
    otherRlocAddr.mFields.m16[7] = htons(otherRloc16);

    char peerRlocHex[8];
    snprintf(peerRlocHex, sizeof(peerRlocHex), "0x%04x", peerRloc16);

    // Part A: CoAP times out once, retry sends a second DIAG_GET.req, and peer succeeds on the retry.
    {
        cJSON *req = BuildNetworkDiagnosticActionRequest(peerRlocHex, "rloc", /* aTimeoutSec */ 5,
                                                         {"extAddress", "rloc16", "routerNeighbors"});
        ASSERT_NE(req, nullptr);
        cJSON                     *attributes = cJSON_GetObjectItemCaseSensitive(req, "attributes");
        actions::NetworkDiagnostic action(*attributes, *mServices);

        const uint16_t coapBefore = GetCoapQueueCount();
        action.Update();
        ASSERT_EQ(action.GetStatus(), actions::kActionStatusActive);
        EXPECT_EQ(GetCoapQueueCount(), coapBefore + 1);
        EXPECT_EQ(GetRetries(), 0U);
        EXPECT_TRUE(IsDiagGetRequestInFlight());

        // Error from an unrelated peer must not clear the in-flight flag or trigger a retry.
        otMessageInfo otherInfo = {};
        otherInfo.mPeerAddr     = otherRlocAddr;
        InvokeDiagnosticResponseHandler(OT_ERROR_FAILED, nullptr, &otherInfo);
        EXPECT_TRUE(IsDiagGetRequestInFlight());
        SetTimeLastAttempt(std::chrono::steady_clock::now() - std::chrono::milliseconds(500));
        ProcessDiagHandler();
        EXPECT_EQ(GetRetries(), 0U);
        EXPECT_EQ(GetCoapQueueCount(), coapBefore + 1);

        // CoAP timeout clears the in-flight flag, refreshes mTimeLastAttempt for backoff, and sends 1 retry after
        // backoff elapses.
        InvokeDiagnosticResponseHandler(OT_ERROR_RESPONSE_TIMEOUT, nullptr, nullptr);
        EXPECT_FALSE(IsDiagGetRequestInFlight());

        {
            MainloopContext ctx = {};
            ctx.mTimeout.tv_sec = 60;
            mServices->Update(ctx);
            EXPECT_EQ(ctx.mTimeout.tv_sec, 0);
            EXPECT_GT(ctx.mTimeout.tv_usec, 0);
            EXPECT_LE(ctx.mTimeout.tv_usec, 100000);
        }

        // Before backoff elapses, no retry is sent yet.
        ProcessDiagHandler();
        EXPECT_EQ(GetRetries(), 0U);
        EXPECT_EQ(GetCoapQueueCount(), coapBefore + 1);

        // Spurious error while no request is in flight must not reset backoff.
        SetTimeLastAttempt(std::chrono::steady_clock::now() - std::chrono::milliseconds(200));
        InvokeDiagnosticResponseHandler(OT_ERROR_RESPONSE_TIMEOUT, nullptr, nullptr);

        // Once backoff elapses, retry 1 is sent.
        ProcessDiagHandler();
        EXPECT_EQ(GetRetries(), 1U);
        EXPECT_TRUE(IsDiagGetRequestInFlight());
        EXPECT_EQ(GetCoapQueueCount(), coapBefore + 2);
        EXPECT_EQ(GetRequestState(), RequestState::kWaiting);
        EXPECT_EQ(GetDiagQueryRequestState(), RequestState::kWaiting);

        // Peer responds on retry 1 with its matching RLOC16 and EXT_ADDRESS.
        uint8_t payload[14] = {
            OT_NETWORK_DIAGNOSTIC_TLV_EXT_ADDRESS,
            8,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            OT_NETWORK_DIAGNOSTIC_TLV_SHORT_ADDRESS,
            2,
            static_cast<uint8_t>(peerRloc16 >> 8),
            static_cast<uint8_t>(peerRloc16 & 0xff),
        };
        memcpy(&payload[2], peerExt.m8, OT_EXT_ADDRESS_SIZE);

        otMessage *msg = otIp6NewMessage(GetInstance(), nullptr);
        ASSERT_NE(msg, nullptr);
        ASSERT_EQ(otMessageAppend(msg, payload, sizeof(payload)), OT_ERROR_NONE);

        otMessageInfo msgInfo = {};
        msgInfo.mPeerAddr     = peerRlocAddr;
        InvokeDiagnosticResponseHandler(OT_ERROR_NONE, msg, &msgInfo);
        otMessageFree(msg);

        ProcessDiagHandler();
        EXPECT_EQ(GetRequestState(), RequestState::kDone);

        action.Update();
        ASSERT_EQ(action.GetStatus(), actions::kActionStatusCompleted);

        cJSON *actionJson = cJSON_Parse(action.ToJsonApiItem({}).c_str());
        ASSERT_NE(actionJson, nullptr);
        cJSON *rel      = cJSON_GetObjectItemCaseSensitive(actionJson, "relationships");
        cJSON *result   = (rel != nullptr) ? cJSON_GetObjectItemCaseSensitive(rel, "result") : nullptr;
        cJSON *data     = (result != nullptr) ? cJSON_GetObjectItemCaseSensitive(result, "data") : nullptr;
        cJSON *resultId = (data != nullptr) ? cJSON_GetObjectItemCaseSensitive(data, "id") : nullptr;
        ASSERT_TRUE(cJSON_IsString(resultId));

        BasicDiagnostics *diagItem = mServices->GetDiagnosticsCollection().GetItem(resultId->valuestring);
        ASSERT_NE(diagItem, nullptr);
        cJSON *diagJson = cJSON_Parse(diagItem->ToJsonApiItem({}).c_str());
        ASSERT_NE(diagJson, nullptr);
        cJSON *attrs   = cJSON_GetObjectItemCaseSensitive(diagJson, "attributes");
        cJSON *extItem = (attrs != nullptr) ? cJSON_GetObjectItemCaseSensitive(attrs, "extAddress") : nullptr;
        ASSERT_TRUE(cJSON_IsString(extItem));
        EXPECT_EQ(StringUtils::ToLowercase(extItem->valuestring), "2122232425262728");

        cJSON_Delete(diagJson);
        cJSON_Delete(actionJson);
        cJSON_Delete(req);
    }

    // Part B: Unreachable peer waiting for final in-flight retry stays in kWaiting (never kPending/kDone or empty
    // MeshDiag) and transitions cleanly to kFailed on deadline expiration.
    {
        cJSON *req = BuildNetworkDiagnosticActionRequest(
            peerRlocHex, "rloc", /* aTimeoutSec */ 5,
            {"extAddress", "rloc16", "routerNeighbors", "children", "childIpv6Addresses"});
        ASSERT_NE(req, nullptr);
        cJSON                     *attributes = cJSON_GetObjectItemCaseSensitive(req, "attributes");
        actions::NetworkDiagnostic action(*attributes, *mServices);

        action.Update();
        ASSERT_EQ(action.GetStatus(), actions::kActionStatusActive);

        for (uint8_t retry = 0; retry < GetMaxRetries(); ++retry)
        {
            InvokeDiagnosticResponseHandler(OT_ERROR_RESPONSE_TIMEOUT, nullptr, nullptr);
            SetTimeLastAttempt(std::chrono::steady_clock::now() - std::chrono::seconds(1));
            ProcessDiagHandler();
            EXPECT_EQ(GetRetries(), static_cast<uint8_t>(retry + 1));
            EXPECT_TRUE(IsDiagGetRequestInFlight());
        }

        // While final retry is still in flight, handler stays in kWaiting (never kPending/kDone or empty MeshDiag).
        SetTimeLastAttempt(std::chrono::steady_clock::now() - std::chrono::seconds(1));
        ProcessDiagHandler();
        EXPECT_EQ(GetRetries(), GetMaxRetries());
        EXPECT_EQ(GetRequestState(), RequestState::kWaiting);
        EXPECT_EQ(GetDiagQueryRequestState(), RequestState::kWaiting);
        EXPECT_TRUE(GetChildTables().empty());
        EXPECT_TRUE(GetChildIps().empty());
        EXPECT_TRUE(GetRouterNeighbors().empty());

        // Expire mTimeout -> transitions cleanly to kFailed and action fails with no relationships.
        SetRequestTimeout(std::chrono::steady_clock::now() - std::chrono::seconds(1));
        ProcessDiagHandler();
        EXPECT_EQ(GetRequestState(), RequestState::kFailed);
        EXPECT_EQ(GetDiagQueryRequestState(), RequestState::kFailed);

        action.Update();
        EXPECT_EQ(action.GetStatus(), actions::kActionStatusFailed);

        cJSON *actionJson = cJSON_Parse(action.ToJsonApiItem({}).c_str());
        ASSERT_NE(actionJson, nullptr);
        EXPECT_EQ(cJSON_GetObjectItemCaseSensitive(actionJson, "relationships"), nullptr);
        cJSON_Delete(actionJson);
        cJSON_Delete(req);
    }

    // Part C: If the final unicast retry itself fails with a CoAP error, handler fails fast without waiting for
    // mTimeout.
    {
        cJSON *req = BuildNetworkDiagnosticActionRequest(peerRlocHex, "rloc", /* aTimeoutSec */ 10,
                                                         {"extAddress", "rloc16", "routerNeighbors"});
        ASSERT_NE(req, nullptr);
        cJSON                     *attributes = cJSON_GetObjectItemCaseSensitive(req, "attributes");
        actions::NetworkDiagnostic action(*attributes, *mServices);

        action.Update();
        ASSERT_EQ(action.GetStatus(), actions::kActionStatusActive);

        for (uint8_t retry = 0; retry < GetMaxRetries(); ++retry)
        {
            InvokeDiagnosticResponseHandler(OT_ERROR_RESPONSE_TIMEOUT, nullptr, nullptr);
            SetTimeLastAttempt(std::chrono::steady_clock::now() - std::chrono::seconds(1));
            ProcessDiagHandler();
        }

        InvokeDiagnosticResponseHandler(OT_ERROR_RESPONSE_TIMEOUT, nullptr, nullptr);
        EXPECT_FALSE(IsDiagGetRequestInFlight());

        {
            MainloopContext ctx = {};
            ctx.mTimeout.tv_sec = 60;
            mServices->Update(ctx);
            EXPECT_EQ(ctx.mTimeout.tv_sec, 0);
            EXPECT_EQ(ctx.mTimeout.tv_usec, 0);
        }

        ProcessDiagHandler();
        EXPECT_EQ(GetRequestState(), RequestState::kFailed);
        EXPECT_EQ(GetDiagQueryRequestState(), RequestState::kFailed);
        EXPECT_TRUE(GetRouterNeighbors().empty());

        action.Update();
        EXPECT_EQ(action.GetStatus(), actions::kActionStatusFailed);
        cJSON_Delete(req);
    }
}

// 17. Network discovery does not immediately retry on tick 0 (mRetries == 0) and still retries after backoff.
TEST_F(RestNetworkDiagTest, DiscoveryRequestAvoidsImmediateRetryAndRetriesAfterBackoff)
{
    ASSERT_EQ(GetDiagHandler().HandleNetworkDiscoveryRequest(/* aTimeout */ 10000, /* aMaxAge */ 30000,
                                                             /* aRetryCount */ 2),
              OT_ERROR_NONE);
    EXPECT_EQ(GetRequestState(), RequestState::kWaiting);
    EXPECT_EQ(GetRetries(), 0U);
    EXPECT_FALSE(IsDiagGetRequestInFlight());

    // Calling Process() immediately after StartDiscovery() must not trigger an immediate duplicate retry.
    ProcessDiagHandler();
    EXPECT_EQ(GetRetries(), 0U);

    // Update() clamps mainloop timeout to the discovery retry backoff (<= 100ms).
    {
        MainloopContext ctx = {};
        ctx.mTimeout.tv_sec = 60;
        mServices->Update(ctx);
        EXPECT_EQ(ctx.mTimeout.tv_sec, 0);
        EXPECT_LE(ctx.mTimeout.tv_usec, 100000);
    }

    // After backoff elapses, discovery sends retry 1.
    SetTimeLastAttempt(std::chrono::steady_clock::now() - std::chrono::milliseconds(150));
    ProcessDiagHandler();
    EXPECT_EQ(GetRetries(), 1U);

    // Let discovery finish on the local leader.
    uint32_t deviceCount = 0;
    MainloopProcessUntil(mMainloop, 3, [this, &deviceCount]() {
        return GetDiagHandler().GetDiscoveryStatus(deviceCount) == OT_ERROR_NONE;
    });
    EXPECT_EQ(GetDiagHandler().GetDiscoveryStatus(deviceCount), OT_ERROR_NONE);
    EXPECT_GE(deviceCount, 1U);

    GetDiagHandler().StopDiagnosticsRequest();
}

// 18. Discovery REED follow-up sends unicast DIAG_GET.req directly, keeps kWaiting while in flight (even when
//     mMaxRetries == 0), ignores unrelated peer replies for its in-flight tracking, and completes promptly on reply.
TEST_F(RestNetworkDiagTest, DiscoveryReedFollowUpTracksInFlightAndCompletesPromptly)
{
    const uint16_t      selfRloc16 = otThreadGetRloc16(GetInstance());
    const uint16_t      reedRloc16 = static_cast<uint16_t>(selfRloc16 | 0x0001);
    const otExtAddress *selfExt    = otLinkGetExtendedAddress(GetInstance());
    const otIp6Address *selfMlEid  = otThreadGetMeshLocalEid(GetInstance());
    const otExtAddress  reedExt    = {{0xde, 0xad, 0xbe, 0xef, 0x00, 0x00, 0x00, 0x01}};

    otIp6Address reedRlocAddr   = *otThreadGetRloc(GetInstance());
    reedRlocAddr.mFields.m16[7] = htons(reedRloc16);

    otIp6Address reedMlEid = *selfMlEid;
    reedMlEid.mFields.m8[15] ^= 0x55;

    ASSERT_EQ(GetDiagHandler().HandleNetworkDiscoveryRequest(/* aTimeout */ 10000, /* aMaxAge */ 30000,
                                                             /* aRetryCount */ 0),
              OT_ERROR_NONE);

    // Complete initial multicast phase and child-table queries for self router with one FTD child (REED).
    const auto now           = std::chrono::steady_clock::now();
    GetDiagSet()[selfRloc16] = MakeDiagInfo(selfRloc16, *selfExt, selfMlEid, {*selfMlEid}, now);

    otMeshDiagChildEntry reedChild = {};
    reedChild.mRloc16              = reedRloc16;
    reedChild.mExtAddress          = reedExt;
    reedChild.mDeviceTypeFtd       = true;
    reedChild.mRxOnWhenIdle        = true;
    GetChildTables()[selfRloc16].mChildTable.push_back(reedChild);
    GetChildTables()[selfRloc16].mUpdateTime = now;
    GetChildTables()[selfRloc16].mState      = RequestState::kDone;
    GetChildIps()[selfRloc16].mUpdateTime    = now;
    GetChildIps()[selfRloc16].mState         = RequestState::kDone;

    const uint16_t coapBefore = GetCoapQueueCount();

    // Process() completes DiagQuery and dispatches the unicast DIAG_GET.req directly to the REED.
    ProcessDiagHandler();
    EXPECT_EQ(GetRequestState(), RequestState::kWaiting);
    EXPECT_EQ(GetDiagQueryRequestState(), RequestState::kDone);
    EXPECT_EQ(GetRetries(), 0U);
    EXPECT_TRUE(IsDiagGetRequestInFlight());
    EXPECT_EQ(GetCoapQueueCount(), coapBefore + 1);

    // Next Process() tick must stay in kWaiting while confirmable REED request is in flight (even with mMaxRetries==0).
    ProcessDiagHandler();
    EXPECT_EQ(GetRequestState(), RequestState::kWaiting);
    EXPECT_EQ(GetRetries(), 0U);
    EXPECT_TRUE(IsDiagGetRequestInFlight());
    EXPECT_EQ(GetCoapQueueCount(), coapBefore + 1);

    // An unrelated router response must not clear the REED in-flight flag.
    uint8_t selfPayload[14] = {
        OT_NETWORK_DIAGNOSTIC_TLV_EXT_ADDRESS,
        8,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        OT_NETWORK_DIAGNOSTIC_TLV_SHORT_ADDRESS,
        2,
        static_cast<uint8_t>(selfRloc16 >> 8),
        static_cast<uint8_t>(selfRloc16 & 0xff),
    };
    memcpy(&selfPayload[2], selfExt->m8, OT_EXT_ADDRESS_SIZE);
    otMessage *selfMsg = otIp6NewMessage(GetInstance(), nullptr);
    ASSERT_NE(selfMsg, nullptr);
    ASSERT_EQ(otMessageAppend(selfMsg, selfPayload, sizeof(selfPayload)), OT_ERROR_NONE);

    otMessageInfo selfInfo = {};
    selfInfo.mPeerAddr     = *selfMlEid;
    InvokeDiagnosticResponseHandler(OT_ERROR_NONE, selfMsg, &selfInfo);
    otMessageFree(selfMsg);
    EXPECT_TRUE(IsDiagGetRequestInFlight());

    // Deliver the matching REED DIAG_GET.rsp containing the 3 default TLVs.
    uint8_t reedPayload[32] = {
        OT_NETWORK_DIAGNOSTIC_TLV_EXT_ADDRESS,
        8,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        OT_NETWORK_DIAGNOSTIC_TLV_SHORT_ADDRESS,
        2,
        static_cast<uint8_t>(reedRloc16 >> 8),
        static_cast<uint8_t>(reedRloc16 & 0xff),
        OT_NETWORK_DIAGNOSTIC_TLV_IP6_ADDR_LIST,
        16,
    };
    memcpy(&reedPayload[2], reedExt.m8, OT_EXT_ADDRESS_SIZE);
    memcpy(&reedPayload[16], reedMlEid.mFields.m8, OT_IP6_ADDRESS_SIZE);

    otMessage *reedMsg = otIp6NewMessage(GetInstance(), nullptr);
    ASSERT_NE(reedMsg, nullptr);
    ASSERT_EQ(otMessageAppend(reedMsg, reedPayload, sizeof(reedPayload)), OT_ERROR_NONE);

    otMessageInfo reedInfo = {};
    reedInfo.mPeerAddr     = reedRlocAddr;
    InvokeDiagnosticResponseHandler(OT_ERROR_NONE, reedMsg, &reedInfo);
    otMessageFree(reedMsg);
    EXPECT_FALSE(IsDiagGetRequestInFlight());

    // Update() requests immediate wakeup and Process() completes discovery promptly without waiting for mTimeout.
    {
        MainloopContext ctx = {};
        ctx.mTimeout.tv_sec = 60;
        mServices->Update(ctx);
        EXPECT_EQ(ctx.mTimeout.tv_sec, 0);
        EXPECT_EQ(ctx.mTimeout.tv_usec, 0);
    }

    ProcessDiagHandler();
    EXPECT_EQ(GetRequestState(), RequestState::kDone);

    uint32_t deviceCount = 0;
    EXPECT_EQ(GetDiagHandler().GetDiscoveryStatus(deviceCount), OT_ERROR_NONE);
    EXPECT_GE(deviceCount, 2U);

    GetDiagHandler().StopDiagnosticsRequest();
}

} // namespace rest
} // namespace otbr
