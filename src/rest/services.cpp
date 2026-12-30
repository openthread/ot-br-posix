/*
 *  Copyright (c) 2025, The OpenThread Authors.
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

#include "services.hpp"

#include "actions_list.hpp"
#include "commissioner_manager.hpp"
#include "network_diag_handler.hpp"
#include "rest_devices_coll.hpp"
#include "rest_diagnostics_coll.hpp"
#include "rest_server_common.hpp"
#include "rest_traffic_stats_coll.hpp"
#include "common/code_utils.hpp"
#include "utils/string_utils.hpp"

namespace otbr {
namespace rest {

struct ServiceList
{
    ServiceList(Services &aServices, otInstance *aInstance)
        : mActionsList(aServices)
        , mCommissionerManager(aInstance)
        , mDevicesCollection()
        , mDiagnosticsCollection()
        , mTrafficStatsCollection()
        , mNetworkDiagHandler(aServices, aInstance)
    {
    }

    ~ServiceList()
    {
        // Actions may use other services so they need to be destroyed first
        mActionsList.DeleteAllActions();
    }

    ActionsList            mActionsList;
    CommissionerManager    mCommissionerManager;
    DevicesCollection      mDevicesCollection;
    DiagnosticsCollection  mDiagnosticsCollection;
    TrafficStatsCollection mTrafficStatsCollection;
    NetworkDiagHandler     mNetworkDiagHandler;
};

Services::Services(void)
    : mInstance(nullptr)
    , mServices(nullptr)
{
}

Services::~Services(void)
{
    if (mServices != nullptr)
    {
        delete mServices;
    }
}

void Services::Init(otInstance *aInstance)
{
    mInstance = aInstance;
    mServices = new ServiceList(*this, aInstance);
}

void Services::Update(MainloopContext &aMainloop)
{
    if (mServices != nullptr)
    {
        mServices->mNetworkDiagHandler.Update(aMainloop);
    }
}

void Services::Process(const MainloopContext &aMainloop)
{
    OT_UNUSED_VARIABLE(aMainloop);
    mServices->mCommissionerManager.Process();
    mServices->mNetworkDiagHandler.Process();
    mServices->mActionsList.UpdateAllActions();
}

otError Services::LookupAddress(const char   *aAddressString,
                                AddressType   aType,
                                otIp6Address &aAddress,
                                bool          aAllowMulticast)
{
    otError                  error = OT_ERROR_NONE;
    otIp6InterfaceIdentifier mlEidIid;
    otExtAddress             extAddr;
    otIp6Address             ip6Addr;
    const otMeshLocalPrefix *prefix = (mInstance != nullptr) ? otThreadGetMeshLocalPrefix(mInstance) : nullptr;
    const ThreadDevice      *device;
    uint16_t                 rloc = 0xfffe;

    VerifyOrExit(aAddressString != nullptr, error = OT_ERROR_PARSE);

    switch (aType)
    {
    case kAddressTypeExt:
        VerifyOrExit(str_to_m8(extAddr.m8, aAddressString, OT_EXT_ADDRESS_SIZE) == OT_ERROR_NONE,
                     error = OT_ERROR_PARSE);

        device = dynamic_cast<const ThreadDevice *>(
            mServices->mDevicesCollection.GetItem(StringUtils::ToLowercase(std::string(aAddressString))));
        if (device == nullptr)
        {
            device =
                dynamic_cast<const ThreadDevice *>(mServices->mDevicesCollection.GetItem(std::string(aAddressString)));
        }
        VerifyOrExit(device != nullptr, error = OT_ERROR_NOT_FOUND);
        VerifyOrExit(prefix != nullptr, error = OT_ERROR_INVALID_STATE);

        memcpy(mlEidIid.mFields.m8, device->mDeviceInfo.mMlEidIid.m8, OT_IP6_IID_SIZE);
        combineMeshLocalPrefixAndIID(prefix, &mlEidIid, &aAddress);
        break;

    case kAddressTypeMleid:
        SuccessOrExit(str_to_m8(mlEidIid.mFields.m8, aAddressString, OT_IP6_IID_SIZE), error = OT_ERROR_PARSE);
        VerifyOrExit(prefix != nullptr, error = OT_ERROR_INVALID_STATE);
        combineMeshLocalPrefixAndIID(prefix, &mlEidIid, &aAddress);
        break;

    case kAddressTypeRloc:
        SuccessOrExit(str_to_rloc16(rloc, aAddressString), error = OT_ERROR_PARSE);
        VerifyOrExit(mInstance != nullptr && otThreadGetRloc(mInstance) != nullptr, error = OT_ERROR_INVALID_STATE);
        memcpy(&aAddress, otThreadGetRloc(mInstance), OT_IP6_ADDRESS_SIZE);
        aAddress.mFields.m16[7] = htons(rloc);
        break;

    case kAddressTypeIpv6:
        SuccessOrExit(ParseIp6Address(aAddressString, ip6Addr, aAllowMulticast), error = OT_ERROR_PARSE);

        if (IsMulticast(ip6Addr))
        {
            VerifyOrExit(IsTmfMulticast(ip6Addr), error = OT_ERROR_INVALID_ARGS);
        }
        else if (!IsLinkLocalUnicast(ip6Addr))
        {
            VerifyOrExit(prefix != nullptr, error = OT_ERROR_INVALID_STATE);
            VerifyOrExit(memcmp(ip6Addr.mFields.mComponents.mNetworkPrefix.m8, prefix->m8, sizeof(otMeshLocalPrefix)) ==
                             0,
                         error = OT_ERROR_INVALID_ARGS);
            // ALOC responders reply from their unicast RLOC rather than the ALOC, breaking unicast peer correlation.
            VerifyOrExit(!IsAnycastLocatorIid(ip6Addr), error = OT_ERROR_INVALID_ARGS);
        }

        aAddress = ip6Addr;
        break;

    default:
        ExitNow(error = OT_ERROR_INVALID_ARGS);
    }

exit:
    return error;
}

ActionsList &Services::GetActionsList(void)
{
    return mServices->mActionsList;
}

CommissionerManager &Services::GetCommissionerManager(void)
{
    return mServices->mCommissionerManager;
}

DevicesCollection &Services::GetDevicesCollection(void)
{
    return mServices->mDevicesCollection;
}

DiagnosticsCollection &Services::GetDiagnosticsCollection(void)
{
    return mServices->mDiagnosticsCollection;
}

NetworkDiagHandler &Services::GetNetworkDiagHandler(void)
{
    return mServices->mNetworkDiagHandler;
}

TrafficStatsCollection &Services::GetTrafficStatsCollection(void)
{
    return mServices->mTrafficStatsCollection;
}

const char *AddressTypeToString(AddressType aType)
{
    static const char *const kTypeStrings[] = {
        "extended", // (0) kAddressTypeExt
        "mleid",    // (1) kAddressTypeMleid
        "rloc",     // (2) kAddressTypeRloc
        "ipv6",     // (3) kAddressTypeIpv6
    };

    static_assert(kAddressTypeExt == 0, "kAddressTypeExt value is incorrect");
    static_assert(kAddressTypeMleid == 1, "kAddressTypeMleid value is incorrect");
    static_assert(kAddressTypeRloc == 2, "kAddressTypeRloc value is incorrect");
    static_assert(kAddressTypeIpv6 == 3, "kAddressTypeIpv6 value is incorrect");

    return kTypeStrings[aType];
}

} // namespace rest
} // namespace otbr
