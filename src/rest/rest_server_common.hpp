/*
 *  Copyright (c) 2024, The OpenThread Authors.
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

/**
 * @brief   Implements APIs used for conversions of data from one form to another.
 */
#ifndef REST_SERVER_COMMON_HPP_
#define REST_SERVER_COMMON_HPP_

#include "host/thread_helper.hpp"

namespace otbr {
namespace rest {

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <openthread/error.h>

// Function to combine Mesh Local Prefix and IID to form an IPv6 address
void combineMeshLocalPrefixAndIID(const otMeshLocalPrefix        *meshLocalPrefix,
                                  const otIp6InterfaceIdentifier *iid,
                                  otIp6Address                   *ip6Address);

/**
 * @brief   str_to_m8, is designed to convert a string of hexadecimal characters
 *          into an array of bytes (uint8_t). It performs this conversion by processing
 *          each pair of hexadecimal characters in the input string, converting them
 *          into their corresponding byte value, and storing the result in the provided array.
 * @param   uint8_t *m8: A pointer to the array where the converted bytes will be stored.
 * @param   const char *str: A pointer to the input string containing hexadecimal characters.
 * @param   uint8_t size: The number of bytes that the m8 array can hold, which dictates how many characters from str
 * should be processed.
 * @return    The function returns an otError code, indicating the success or failure of the conversion process.
 */
otError str_to_m8(uint8_t *m8, const char *str, uint8_t size);

/**
 * @brief   Converts a 6-character RLOC16 hex string ("0xXXXX" or "00XXXX") into a uint16_t.
 *
 * @param[out] aRloc16  Reference to store the parsed RLOC16 value.
 * @param[in]  aStr     Pointer to the 6-character hex string.
 *
 * @retval OT_ERROR_NONE    Successfully parsed the RLOC16 string.
 * @retval OT_ERROR_FAILED  Input string is null or does not match expected RLOC16 format.
 */
otError str_to_rloc16(uint16_t &aRloc16, const char *aStr);

/**
 * Parses an IPv6 address literal and verifies it is a valid destination IPv6 address.
 *
 * Rejects malformed literals, unspecified (`::`), loopback (`::1`), IPv4-mapped (`::ffff:0:0/96`),
 * and Subnet-Router Anycast (all-zero IID) addresses. Multicast (`ff00::/8`) addresses are rejected
 * unless @p aAllowMulticast is true.
 *
 * @param[in]  aStr             Null-terminated IPv6 address string.
 * @param[out] aAddress         Reference to store the parsed IPv6 address on success.
 * @param[in]  aAllowMulticast  Whether multicast IPv6 literals are permitted.
 *
 * @retval OT_ERROR_NONE   Successfully parsed a valid destination IPv6 address.
 * @retval OT_ERROR_PARSE  Input string is null, malformed, or not a permitted IPv6 address.
 */
otError ParseIp6Address(const char *aStr, otIp6Address &aAddress, bool aAllowMulticast = false);

/**
 * Checks whether an IPv6 address is a multicast address (`ff00::/8`).
 *
 * @param[in] aAddress  The IPv6 address to check.
 *
 * @retval true   If @p aAddress is a multicast address.
 * @retval false  Otherwise.
 */
bool IsMulticast(const otIp6Address &aAddress);

/**
 * Checks whether an IPv6 address is a valid TMF-reachable multicast address.
 *
 * Accepts Link-Local (`scope == 2`) and Realm-Local (`scope == 3`) multicast addresses with
 * well-known (`0x0`), transient (`0x1`), or RFC 3306 unicast-prefix-based (`0x3`, reserved
 * octet zero and prefix length <= 64) flags and a non-zero group ID.
 *
 * @param[in] aAddress  The IPv6 address to check.
 *
 * @retval true   If @p aAddress is a valid TMF-reachable multicast address.
 * @retval false  Otherwise.
 */
bool IsTmfMulticast(const otIp6Address &aAddress);

/**
 * Checks whether an IPv6 address is a Link-Local unicast address (`fe80::/64`).
 *
 * @param[in] aAddress  The IPv6 address to check.
 *
 * @retval true   If @p aAddress is within `fe80::/64`.
 * @retval false  Otherwise.
 */
bool IsLinkLocalUnicast(const otIp6Address &aAddress);

/**
 * Checks whether an IPv6 address has a Thread Anycast Locator (ALOC) IID (`0000:00ff:fe00:fc00` to `fcff`).
 *
 * @param[in] aAddress  The IPv6 address to check.
 *
 * @retval true   If the IID of @p aAddress matches the Thread ALOC range.
 * @retval false  Otherwise.
 */
bool IsAnycastLocatorIid(const otIp6Address &aAddress);

/**
 * Checks whether an IPv6 address is a Thread Mesh-Local Routing Locator (RLOC) under @p aMeshLocalPrefix.
 *
 * @param[in]  aAddress          The IPv6 address to check.
 * @param[in]  aMeshLocalPrefix  The Thread Mesh-Local prefix.
 * @param[out] aRloc16           Reference to store the extracted RLOC16 on success.
 *
 * @retval true   If @p aAddress is a valid Mesh-Local RLOC; @p aRloc16 is populated.
 * @retval false  Otherwise.
 */
bool IsMeshLocalRloc(const otIp6Address &aAddress, const otMeshLocalPrefix &aMeshLocalPrefix, uint16_t &aRloc16);

} // namespace rest
} // namespace otbr

#endif // REST_SERVER_COMMON_HPP_
