/*
 *    Copyright (c) 2021, The OpenThread Authors.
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

#include <type_traits>

#include <gtest/gtest.h>

#include "common/callback.hpp"

static_assert(!std::is_copy_constructible_v<otbr::OnceCallback<void(void)>>);
static_assert(!std::is_constructible_v<otbr::OnceCallback<void(void)>, otbr::OnceCallback<void(void)> &>);
static_assert(!std::is_constructible_v<otbr::OnceCallback<void(void)>, const otbr::OnceCallback<void(void)> &&>);
static_assert(std::is_move_constructible_v<otbr::OnceCallback<void(void)>>);

TEST(IsNull, NullptrIsNull)
{
    otbr::OnceCallback<void(void)> noop = nullptr;

    EXPECT_TRUE(noop.IsNull());
}

TEST(IsNull, NonNullptrIsNotNull)
{
    otbr::OnceCallback<void(void)> noop = [](void) {};

    EXPECT_FALSE(noop.IsNull());
}

TEST(IsNull, IsNullAfterInvoking)
{
    otbr::OnceCallback<int(int)> square = [](int x) { return x * x; };

    std::move(square)(5);

    EXPECT_TRUE(square.IsNull());
}

TEST(VerifyInvocation, CallbackResultIsExpected)
{
    otbr::OnceCallback<int(int)> square = [](int x) { return x * x; };

    int ret = std::move(square)(5);

    EXPECT_EQ(ret, 25);
}

TEST(TakeCallback, ClearsSourceAndInvokesReturnedCallback)
{
    int                     callCount = 0;
    std::function<int(int)> callback  = [&callCount](int aValue) {
        callCount++;
        return aValue * 2;
    };

    std::function<int(int)> taken = otbr::TakeCallback(callback);

    EXPECT_EQ(callback, nullptr);
    ASSERT_NE(taken, nullptr);
    EXPECT_EQ(taken(21), 42);
    EXPECT_EQ(callCount, 1);
}
