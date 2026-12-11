/**
 * @file llhost_test.cpp
 * @author Adroit
 * @date 2007-02
 * @brief llhost test cases.
 *
 * $LicenseInfo:firstyear=2007&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010, Linden Research, Inc.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 * Linden Research, Inc., 945 Battery Street, San Francisco, CA  94111  USA
 * $/LicenseInfo$
 */

#include "linden_common.h"

#include "support/llcommontest.h"

#include "llhost.h"

#include <iostream>
#include <sstream>

using ::testing::HasSubstr;

TEST(LLHost, DefaultConstructor)
{
    LLHost host;
    EXPECT_TRUE((0 == host.getAddress()) && (0 == host.getPort()) && !host.isOk()) << "IP address is not NULL";
}

TEST(LLHost, ConstructFromAddressAndPort)
{
    U32 ip_addr = 0xc098017d;
    U32 port = 8080;
    LLHost host(ip_addr, port);
    ASSERT_EQ(ip_addr, host.getAddress()) << "IP address is invalid";
    ASSERT_EQ(port, host.getPort()) << "Port Number is invalid";
    EXPECT_TRUE(host.isOk()) << "IP address and port number both should be ok";
}

TEST(LLHost, ConstructFromIPStringAndPort)
{
    const char* str = "192.168.1.1";
    U32 port = 8080;
    LLHost host(str, port);
    ASSERT_EQ(host.getAddress(), ip_string_to_u32(str)) << "IP address could not be processed";
    EXPECT_EQ(port, host.getPort()) << "Port Number is invalid";
}

TEST(LLHost, ConstructFromIPPortU64)
{
    U32 ip = ip_string_to_u32("192.168.1.1");
    U32 port = 22;
    U64 ip_port = (((U64) ip) << 32) | port;
    LLHost host(ip_port);
    ASSERT_EQ(ip, host.getAddress()) << "IP address is invalid";
    EXPECT_EQ(port, host.getPort()) << "Port Number is invalid";
}

TEST(LLHost, ConstructFromIPPortString)
{
    std::string ip_port_string = "192.168.1.1:8080";
    U32 ip = ip_string_to_u32("192.168.1.1");
    U32 port = 8080;

    LLHost host(ip_port_string);
    ASSERT_EQ(ip, host.getAddress()) << "IP address from IP:port is invalid";
    EXPECT_EQ(port, host.getPort()) << "Port Number from from IP:port is invalid";
}

TEST(LLHost, SetAddressAndPort)
{
    U32 ip = 0xc098017d, port = 8080;
    LLHost host;
    host.set(ip,port);
    ASSERT_EQ(ip, host.getAddress()) << "IP address is invalid";
    EXPECT_EQ(port, host.getPort()) << "Port Number is invalid";
}

TEST(LLHost, SetAddressAndPortSeparately)
{
    const char* str = "192.168.1.1";
    U32 port = 8080, ip;
    LLHost host;
    host.set(str,port);
    ip = ip_string_to_u32(str);
    ASSERT_EQ(ip, host.getAddress()) << "IP address is invalid";
    ASSERT_EQ(port, host.getPort()) << "Port Number is invalid";

    str = "64.233.187.99";
    ip = ip_string_to_u32(str);
    host.setAddress(str);
    ASSERT_EQ(ip, host.getAddress()) << "IP address is invalid";

    ip = 0xc098017b;
    host.setAddress(ip);
    ASSERT_EQ(ip, host.getAddress()) << "IP address is invalid";
    // should still use the old port
    ASSERT_EQ(port, host.getPort()) << "Port Number is invalid";

    port = 8084;
    host.setPort(port);
    ASSERT_EQ(port, host.getPort()) << "Port Number is invalid";
    // should still use the old address
    EXPECT_EQ(ip, host.getAddress()) << "IP address is invalid";
}

TEST(LLHost, GetIPStringAndIPandPort)
{
    const std::string str("192.168.1.1");
    U32 port = 8080;
    LLHost host;
    host.set(str,port);

    std::string ip_string = host.getIPString();
    ASSERT_EQ(ip_string, str) << "Function Failed";

    std::string ip_string_port = host.getIPandPort();
    EXPECT_EQ(ip_string_port, "192.168.1.1:8080") << "Function Failed";
}


//  getHostName()  and setHostByName
TEST(LLHost, GetHostNameAndSetHostByName)
{
    GTEST_SKIP() << "this test is irreparably flaky";
//  GTEST_SKIP() << "setHostByName(\"google.com\"); getHostName() -> (e.g.) \"yx-in-f100.1e100.net\"";
    // nat: is it reasonable to expect LLHost::getHostName() to echo
    // back something resembling the string passed to setHostByName()?
    //
    // If that's not even reasonable, would a round trip in the /other/
    // direction make more sense? (Call getHostName() for something with
    // known IP address; call setHostByName(); verify IP address)
    //
    // Failing that... is there a plausible way to test getHostName() and
    // setHostByName()? Hopefully without putting up a dummy local DNS
    // server?

    // monty: If you don't control the DNS server or the DNS configuration
    // for the test point then, no, none of these will necessarily be
    // reliable and may start to fail at any time. Forward translation
    // is subject to CNAME records and round-robin address assignment.
    // Reverse lookup is 1-to-many and is more and more likely to have
    // nothing to do with the forward translation.
    //
    // So the test is increasingly meaningless on a real network.

    std::string hostStr = "lindenlab.com";
    LLHost host;
    host.setHostByName(hostStr);

    // reverse DNS will likely result in appending of some
    // sub-domain to the main hostname. so look for
    // the main domain name and not do the exact compare

    std::string hostname = host.getHostName();
    EXPECT_THAT(hostname, HasSubstr(hostStr))
        << "getHostName failed: set '" << hostStr << "'; reported '" << hostname << "'";
}

//  setHostByName for dotted IP
TEST(LLHost, SetHostByNameDottedIP)
{
    std::string hostStr = "64.233.167.99";
    LLHost host;
    host.setHostByName(hostStr);
    EXPECT_EQ(host.getAddress(), ip_string_to_u32(hostStr.c_str())) << "SetHostByName for dotted IP Address failed";
}

TEST(LLHost, CopyConstructor)
{
    LLHost host1(0xc098017d, 8080);
    LLHost host2 = host1;
    ASSERT_EQ(host1.getAddress(), host2.getAddress()) << "Both IP addresses are not same";
    EXPECT_EQ(host1.getPort(), host2.getPort()) << "Both port numbers are not same";
}

TEST(LLHost, StreamOutputOperator)
{
    LLHost host1("192.168.1.1", 8080);
    std::string str1 = "192.168.1.1:8080";
    std::ostringstream stream;
    stream << host1;
    EXPECT_EQ(stream.str(), str1) << "Operator << failed";

    // There is no istream >> llhost operator.
    //std::istringstream is(stream.str());
    //LLHost host2;
    //is >> host2;
    //EXPECT_TRUE(host1 == host2) << "Operator >> failed. Not compatible with <<";
}

// operators ==, !=, <
TEST(LLHost, ComparisonOperators)
{
    U32 ip_addr = 0xc098017d;
    U32 port = 8080;
    LLHost host1(ip_addr, port);
    LLHost host2(ip_addr, port);
    ASSERT_TRUE(host1 == host2) << "operator== failed";

    // change port
    host2.setPort(7070);
    ASSERT_TRUE(host1 != host2) << "operator!= failed";

    // set port back to 8080 and change IP address now
    host2.setPort(8080);
    host2.setAddress(ip_addr+10);
    ASSERT_TRUE(host1 != host2) << "operator!= failed";

    ASSERT_TRUE(host1 < host2) << "operator<  failed";

    // set IP address back to same value and change port
    host2.setAddress(ip_addr);
    host2.setPort(host1.getPort() + 10);
    EXPECT_TRUE(host1 < host2) << "operator<  failed";
}

// invalid ip address string
TEST(LLHost, InvalidIPAddressString)
{
    LLHost host1("10.0.1.2", 6143);
    EXPECT_TRUE(host1.isOk()) << "10.0.1.2 should be a valid address";

    LLHost host2("booger-brains", 6143);
    EXPECT_FALSE(host2.isOk()) << "booger-brains should be an invalid ip addess";

    LLHost host3("255.255.255.255", 6143);
    EXPECT_TRUE(host3.isOk()) << "255.255.255.255 should be valid broadcast address";
}
