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

#define OTBR_LOG_TAG "TEST"

#include <chrono>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

#include <gtest/gtest.h>

#include "common/code_utils.hpp"
#include "common/logging.hpp"

// The tests read the message back from /var/log/syslog, which only Linux has.
#ifdef __linux__

static constexpr char kSyslogPath[]       = "/var/log/syslog";
static constexpr auto kSyslogPollTimeout  = std::chrono::seconds(5);
static constexpr auto kSyslogPollInterval = std::chrono::milliseconds(20);

struct SyslogPosition
{
    ino_t mInode  = 0;
    off_t mOffset = 0;
};

static std::string GetUniqueIdent(void)
{
    long long nowUs =
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch())
            .count();

    return "otbr-test-" + std::to_string(getpid()) + "-" + std::to_string(nowUs);
}

static bool GetSyslogPosition(SyslogPosition &aPosition)
{
    bool        success = false;
    FILE       *file    = nullptr;
    struct stat st;

    file = fopen(kSyslogPath, "r");
    VerifyOrExit(file != nullptr);
    VerifyOrExit(fstat(fileno(file), &st) == 0);

    aPosition.mInode  = st.st_ino;
    aPosition.mOffset = st.st_size;
    success           = true;

exit:
    if (file != nullptr)
    {
        fclose(file);
    }

    return success;
}

static bool SyslogContains(const SyslogPosition &aStartPos,
                           const std::string    &aIdent,
                           const std::string    &aMessage,
                           bool                 &aFound)
{
    bool        success  = false;
    FILE       *file     = nullptr;
    char       *line     = nullptr;
    size_t      capacity = 0;
    ssize_t     lineLen;
    struct stat st;

    aFound = false;

    file = fopen(kSyslogPath, "r");
    VerifyOrExit(file != nullptr);
    VerifyOrExit(fstat(fileno(file), &st) == 0);

    if ((st.st_ino == aStartPos.mInode) && (st.st_size >= aStartPos.mOffset))
    {
        VerifyOrExit(fseeko(file, aStartPos.mOffset, SEEK_SET) == 0);
    }

    while ((lineLen = getline(&line, &capacity, file)) != -1)
    {
        std::string lineStr(line, static_cast<size_t>(lineLen));
        size_t      identPos = lineStr.find(aIdent);

        if ((identPos != std::string::npos) && (lineStr.find(aMessage, identPos + aIdent.size()) != std::string::npos))
        {
            aFound = true;
            break;
        }
    }

    VerifyOrExit(!ferror(file));
    success = true;

exit:
    free(line);

    if (file != nullptr)
    {
        fclose(file);
    }

    return success;
}

static bool WaitForSyslogMessage(const SyslogPosition &aStartPos,
                                 const std::string    &aIdent,
                                 const std::string    &aMessage)
{
    auto deadline = std::chrono::steady_clock::now() + kSyslogPollTimeout;
    bool found    = false;

    while (true)
    {
        if (SyslogContains(aStartPos, aIdent, aMessage, found) && found)
        {
            break;
        }

        if (std::chrono::steady_clock::now() >= deadline)
        {
            break;
        }

        std::this_thread::sleep_for(kSyslogPollInterval);
    }

    return found;
}

TEST(Logging, TestLoggingHigherLevel)
{
    SyslogPosition startPos;
    std::string    ident = GetUniqueIdent();
    bool           found = false;

    ASSERT_TRUE(GetSyslogPosition(startPos));

    otbrLogInit(ident.c_str(), OTBR_LOG_INFO, true, false);
    otbrLog(OTBR_LOG_DEBUG, OTBR_LOG_TAG, "cool-higher");
    otbrLog(OTBR_LOG_INFO, OTBR_LOG_TAG, "sentinel");
    otbrLogDeinit();

    ASSERT_TRUE(WaitForSyslogMessage(startPos, ident, "sentinel"));
    ASSERT_TRUE(SyslogContains(startPos, ident, "cool-higher", found));
    EXPECT_FALSE(found);
}

TEST(Logging, TestLoggingEqualLevel)
{
    SyslogPosition startPos;
    std::string    ident = GetUniqueIdent();

    ASSERT_TRUE(GetSyslogPosition(startPos));

    otbrLogInit(ident.c_str(), OTBR_LOG_INFO, true, false);
    otbrLog(OTBR_LOG_INFO, OTBR_LOG_TAG, "cool-equal");
    otbrLogDeinit();

    EXPECT_TRUE(WaitForSyslogMessage(startPos, ident, "cool-equal"));
}

TEST(Logging, TestLoggingEqualLevelNoSyslog)
{
    SyslogPosition startPos;
    std::string    ident = GetUniqueIdent();
    bool           found = false;

    ASSERT_TRUE(GetSyslogPosition(startPos));

    otbrLogInit(ident.c_str(), OTBR_LOG_INFO, true, true);
    // Include ident in the message in case syslog() is called without openlog(ident).
    otbrLog(OTBR_LOG_INFO, OTBR_LOG_TAG, "%s cool-equal-no-syslog", ident.c_str());
    otbrLogDeinit();

    otbrLogInit(ident.c_str(), OTBR_LOG_INFO, true, false);
    otbrLog(OTBR_LOG_INFO, OTBR_LOG_TAG, "sentinel");
    otbrLogDeinit();

    ASSERT_TRUE(WaitForSyslogMessage(startPos, ident, "sentinel"));
    ASSERT_TRUE(SyslogContains(startPos, ident, "cool-equal-no-syslog", found));
    EXPECT_FALSE(found);
}

TEST(Logging, TestLoggingLowerLevel)
{
    SyslogPosition startPos;
    std::string    ident = GetUniqueIdent();

    ASSERT_TRUE(GetSyslogPosition(startPos));

    otbrLogInit(ident.c_str(), OTBR_LOG_INFO, true, false);
    otbrLog(OTBR_LOG_WARNING, OTBR_LOG_TAG, "cool-lower");
    otbrLogDeinit();

    EXPECT_TRUE(WaitForSyslogMessage(startPos, ident, "cool-lower"));
}

TEST(Logging, TestLoggingDump)
{
    SyslogPosition startPos;
    std::string    ident = GetUniqueIdent();
    const char     s[]   = "one super long string with lots of text";

    ASSERT_TRUE(GetSyslogPosition(startPos));

    otbrLogInit(ident.c_str(), OTBR_LOG_DEBUG, true, false);
    otbrDump(OTBR_LOG_INFO, "Test", "foobar", s, sizeof(s));
    otbrLogDeinit();

    /*
     * Above produces output like this
     * otbr-test-5976[47088]: foobar: 0000: 6f 6e 65 20 73 75 70 65 72 20 6c 6f 6e 67 20 73
     * otbr-test-5976[47088]: foobar: 0010: 74 72 69 6e 67 20 77 69 74 68 20 6c 6f 74 73 20
     * otbr-test-5976[47088]: foobar: 0020: 6f 66 20 74 65 78 74 00
     */

    EXPECT_TRUE(
        WaitForSyslogMessage(startPos, ident, ": foobar: 0000: 6f 6e 65 20 73 75 70 65 72 20 6c 6f 6e 67 20 73"));
    EXPECT_TRUE(
        WaitForSyslogMessage(startPos, ident, ": foobar: 0010: 74 72 69 6e 67 20 77 69 74 68 20 6c 6f 74 73 20"));
    EXPECT_TRUE(WaitForSyslogMessage(startPos, ident, ": foobar: 0020: 6f 66 20 74 65 78 74 00"));
}

#endif // __linux__
