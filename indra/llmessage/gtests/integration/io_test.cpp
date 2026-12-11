/**
 * @file io_test.cpp
 * @author Phoenix
 * @date 2005-10-02
 * @brief Tests for io classes and helpers
 *
 * $LicenseInfo:firstyear=2005&license=viewerlgpl$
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

#include <iterator>

#include "apr_pools.h"

#include "llbuffer.h"
#include "llbufferstream.h"
#include "lliosocket.h"
#include "llioutil.h"
#include "llmemorystream.h"
#include "support/llpipeutil.h"
#include "llpumpio.h"
#include "llsd.h"
#include "llsdserialize.h"
#include "llcommon.h"
#include "lluuid.h"
#include "llinstantmessage.h"

class LLHeapBufferTest : public ::testing::Test
{
protected:
    LLHeapBufferTest() : mBuffer(NULL) {}
    ~LLHeapBufferTest() { if(mBuffer) delete mBuffer; }
    LLHeapBuffer* mBuffer;
};

TEST_F(LLHeapBufferTest, Capacity)
{
    const S32 BUF_SIZE = 100;
    mBuffer = new LLHeapBuffer(BUF_SIZE);
    EXPECT_EQ(mBuffer->capacity(), BUF_SIZE) << "empty buffer capacity";
    const S32 SEGMENT_SIZE = 50;
    LLSegment segment;
    mBuffer->createSegment(0, SEGMENT_SIZE, segment);
    EXPECT_EQ(mBuffer->capacity(), BUF_SIZE) << "used buffer capacity";
}

TEST_F(LLHeapBufferTest, ConsumeWholeBuffer)
{
    const S32 BUF_SIZE = 10;
    mBuffer = new LLHeapBuffer(BUF_SIZE);
    LLSegment segment;
    mBuffer->createSegment(0, BUF_SIZE, segment);
    ASSERT_TRUE(mBuffer->containsSegment(segment)) << "segment is in buffer";
    EXPECT_EQ(mBuffer->bytesLeft(), 0) << "buffer consumed";
    bool  created;
    created = mBuffer->createSegment(0, 0, segment);
    EXPECT_TRUE(!created) << "Create zero size segment fails";
    created = mBuffer->createSegment(0, BUF_SIZE, segment);
    EXPECT_TRUE(!created) << "Create segment fails";
}

TEST_F(LLHeapBufferTest, ReclaimSegment)
{
    const S32 BUF_SIZE = 10;
    mBuffer = new LLHeapBuffer(BUF_SIZE);
    LLSegment segment;
    mBuffer->createSegment(0, BUF_SIZE, segment);
    ASSERT_TRUE(mBuffer->containsSegment(segment)) << "segment is in buffer";
    EXPECT_EQ(mBuffer->bytesLeft(), 0) << "buffer consumed";
    bool reclaimed = mBuffer->reclaimSegment(segment);
    ASSERT_TRUE(reclaimed) << "buffer reclaimed.";
    EXPECT_EQ(mBuffer->bytesLeft(), BUF_SIZE) << "buffer available";
    bool  created;
    created = mBuffer->createSegment(0, 0, segment);
    EXPECT_TRUE(!created) << "Create zero size segment fails";
    created = mBuffer->createSegment(0, BUF_SIZE, segment);
    EXPECT_TRUE(created) << "Create another segment succeeds";
}

TEST_F(LLHeapBufferTest, MultipleSegmentsAndReclaim)
{
    const S32 BUF_SIZE = 10;
    const S32 SEGMENT_SIZE = 4;
    mBuffer = new LLHeapBuffer(BUF_SIZE);
    LLSegment seg1;
    mBuffer->createSegment(0, SEGMENT_SIZE, seg1);
    ASSERT_TRUE(mBuffer->containsSegment(seg1)) << "segment is in buffer";
    LLSegment seg2;
    mBuffer->createSegment(0, SEGMENT_SIZE, seg2);
    ASSERT_TRUE(mBuffer->containsSegment(seg2)) << "segment is in buffer";
    LLSegment seg3;
    mBuffer->createSegment(0, SEGMENT_SIZE, seg3);
    ASSERT_TRUE(mBuffer->containsSegment(seg3)) << "segment is in buffer";
    EXPECT_EQ(seg3.size(), 2) << "segment is truncated";
    LLSegment seg4;
    bool created;
    created = mBuffer->createSegment(0, SEGMENT_SIZE, seg4);
    EXPECT_TRUE(!created) << "Create segment fails";
    bool reclaimed;
    reclaimed = mBuffer->reclaimSegment(seg1);
    ASSERT_TRUE(reclaimed) << "buffer reclaim succeed.";
    EXPECT_EQ(mBuffer->bytesLeft(), 0) << "no buffer available";
    reclaimed = mBuffer->reclaimSegment(seg2);
    ASSERT_TRUE(reclaimed) << "buffer reclaim succeed.";
    EXPECT_EQ(mBuffer->bytesLeft(), 0) << "buffer reclaimed";
    reclaimed = mBuffer->reclaimSegment(seg3);
    ASSERT_TRUE(reclaimed) << "buffer reclaim succeed.";
    EXPECT_EQ(mBuffer->bytesLeft(), BUF_SIZE) << "buffer reclaimed";
    created = mBuffer->createSegment(0, SEGMENT_SIZE, seg1);
    EXPECT_TRUE(mBuffer->containsSegment(seg1)) << "segment is in buffer";
    EXPECT_TRUE(created) << "Create segment succeds";
}

class LLBufferArrayTest : public ::testing::Test
{
protected:
    LLBufferArray mBuffer;
};

TEST_F(LLBufferArrayTest, CountAfter)
{
    const char HELLO_WORLD[] = "hello world";
    const S32 str_len = static_cast<S32>(strlen(HELLO_WORLD));
    LLChannelDescriptors ch = mBuffer.nextChannel();
    mBuffer.append(ch.in(), (U8*)HELLO_WORLD, str_len);
    S32 count = mBuffer.countAfter(ch.in(), NULL);
    ASSERT_EQ(count, str_len) << "total append size";
    LLBufferArray::segment_iterator_t it = mBuffer.beginSegment();
    U8* first = (*it).data();
    count = mBuffer.countAfter(ch.in(), first);
    EXPECT_EQ(count, str_len - 1) << "offset append size";
}

TEST_F(LLBufferArrayTest, CountAfterTwoAppends)
{
    const char HELLO_WORLD[] = "hello world";
    const S32 str_len = static_cast<S32>(strlen(HELLO_WORLD));        /* Flawfinder: ignore */
    LLChannelDescriptors ch = mBuffer.nextChannel();
    mBuffer.append(ch.in(), (U8*)HELLO_WORLD, str_len);
    mBuffer.append(ch.in(), (U8*)HELLO_WORLD, str_len);
    S32 count = mBuffer.countAfter(ch.in(), NULL);
    ASSERT_EQ(count, 2 * str_len) << "total append size";
    LLBufferArray::segment_iterator_t it = mBuffer.beginSegment();
    U8* first = (*it).data();
    count = mBuffer.countAfter(ch.in(), first);
    EXPECT_EQ(count, (2 * str_len) - 1) << "offset append size";
}

TEST_F(LLBufferArrayTest, ReadAfterAppend)
{
    const char ONE[] = "one";
    const char TWO[] = "two";
    std::string expected(ONE);
    expected.append(TWO);
    LLChannelDescriptors ch = mBuffer.nextChannel();
    mBuffer.append(ch.in(), (U8*)ONE, 3);
    mBuffer.append(ch.in(), (U8*)TWO, 3);
    char buffer[255];   /* Flawfinder: ignore */
    S32 len = 6;
    mBuffer.readAfter(ch.in(), NULL, (U8*)buffer, len);
    ASSERT_EQ(len, 6);
    buffer[len] = '\0';
    std::string actual(buffer);
    EXPECT_EQ(actual, expected) << "read";
}

TEST_F(LLBufferArrayTest, ReadAfterPrepend)
{
    const char ONE[] = "one";
    const char TWO[] = "two";
    std::string expected(ONE);
    expected.append(TWO);
    LLChannelDescriptors ch = mBuffer.nextChannel();
    mBuffer.append(ch.in(), (U8*)TWO, 3);
    mBuffer.prepend(ch.in(), (U8*)ONE, 3);
    char buffer[255];   /* Flawfinder: ignore */
    S32 len = 6;
    mBuffer.readAfter(ch.in(), NULL, (U8*)buffer, len);
    ASSERT_EQ(len, 6);
    buffer[len] = '\0';
    std::string actual(buffer);
    EXPECT_EQ(actual, expected) << "read";
}

TEST_F(LLBufferArrayTest, ReadAfterOffset)
{
    const char ONE[] = "one";
    const char TWO[] = "two";
    std::string expected("netwo");
    LLChannelDescriptors ch = mBuffer.nextChannel();
    mBuffer.append(ch.in(), (U8*)TWO, 3);
    mBuffer.prepend(ch.in(), (U8*)ONE, 3);
    char buffer[255];   /* Flawfinder: ignore */
    S32 len = 5;
    LLBufferArray::segment_iterator_t it = mBuffer.beginSegment();
    U8* addr = (*it).data();
    mBuffer.readAfter(ch.in(), addr, (U8*)buffer, len);
    ASSERT_EQ(len, 5);
    buffer[len] = '\0';
    std::string actual(buffer);
    EXPECT_EQ(actual, expected) << "read";
}

TEST_F(LLBufferArrayTest, ThreadedWrites)
{
    std::string request("The early bird catches the worm.");
    std::string response("If you're a worm, sleep late.");
    std::ostringstream expected;
    expected << "ContentLength: " << response.length() << "\r\n\r\n"
             << response;
    LLChannelDescriptors ch = mBuffer.nextChannel();
    mBuffer.append(ch.in(), (U8*)request.c_str(), static_cast<S32>(request.length()));
    mBuffer.append(ch.out(), (U8*)response.c_str(), static_cast<S32>(response.length()));
    S32 count = mBuffer.countAfter(ch.out(), NULL);
    std::ostringstream header;
    header << "ContentLength: " << count << "\r\n\r\n";
    std::string head(header.str());
    mBuffer.prepend(ch.out(), (U8*)head.c_str(), static_cast<S32>(head.length()));
    char buffer[1024];  /* Flawfinder: ignore */
    S32 len = static_cast<S32>(response.size() + head.length());
    ASSERT_EQ(len, (S32)expected.str().length()) << "same length";
    mBuffer.readAfter(ch.out(), NULL, (U8*)buffer, len);
    buffer[len] = '\0';
    std::string actual(buffer);
    EXPECT_EQ(actual, expected.str()) << "threaded writes";
}

TEST_F(LLBufferArrayTest, ReadLines)
{
    const S32 LINE_COUNT = 3;
    std::string lines[LINE_COUNT] =
        {
            std::string("GET /index.htm HTTP/1.0\r\n"),
            std::string("User-Agent: Wget/1.9.1\r\n"),
            std::string("Host: localhost:8008\r\n")
        };
    std::string text;
    S32 i;
    for(i = 0; i < LINE_COUNT; ++i)
    {
        text.append(lines[i]);
    }
    LLChannelDescriptors ch = mBuffer.nextChannel();
    mBuffer.append(ch.in(), (U8*)text.c_str(), static_cast<S32>(text.length()));
    const S32 BUFFER_LEN = 1024;
    char buf[BUFFER_LEN];
    S32 len;
    U8* last = NULL;
    std::string last_line;
    for(i = 0; i < LINE_COUNT; ++i)
    {
        len = BUFFER_LEN;
        last = mBuffer.readAfter(ch.in(), last, (U8*)buf, len);
        char* newline = strchr((char*)buf, '\n');
        S32 offset = -((len - 1) - (S32)(newline - buf));
        ++newline;
        *newline = '\0';
        last_line.assign(buf);
        std::ostringstream message;
        message << "line reads in line["     << i << "]";
        ASSERT_EQ(last_line, lines[i]) << message.str();
        last = mBuffer.seek(ch.in(), last, offset);
    }
}

TEST_F(LLBufferArrayTest, TakeContents)
{
    LLChannelDescriptors ch = mBuffer.nextChannel();
    mBuffer.append(ch.in(), (U8*)"1", 1);
    LLBufferArray buffer;
    buffer.append(ch.in(), (U8*)"2", 1);
    mBuffer.takeContents(buffer);
    mBuffer.append(ch.in(), (U8*)"3", 1);
    S32 count = mBuffer.countAfter(ch.in(), NULL);
    ASSERT_EQ(count, 3) << "buffer size";
    U8* temp = new U8[count];
    mBuffer.readAfter(ch.in(), NULL, temp, count);
    EXPECT_TRUE((0 == memcmp(temp, (void*)"123", 3))) << "buffer content";
    delete[] temp;
}

TEST_F(LLBufferArrayTest, CapacityAfterErase)
{
    LLChannelDescriptors ch = mBuffer.nextChannel();
    mBuffer.append(ch.in(), (U8*)"1", 1);
    S32 capacity = mBuffer.capacity();
    ASSERT_TRUE(capacity > 0) << "has capacity";
    U8* temp = new U8[capacity - 1];
    mBuffer.append(ch.in(), temp, capacity - 1);
    capacity = mBuffer.capacity();
    EXPECT_TRUE(capacity > 0) << "has capacity when full";
    S32 used = mBuffer.countAfter(ch.in(), NULL);
    EXPECT_EQ(used, capacity) << "used equals capacity";

    LLBufferArray::segment_iterator_t iter = mBuffer.beginSegment();
    while(iter != mBuffer.endSegment())
    {
        mBuffer.eraseSegment(iter++);
    }

    used = mBuffer.countAfter(ch.in(), NULL);
    EXPECT_EQ(used, 0) << "used is zero";
    S32 capacity2 = mBuffer.capacity();
    EXPECT_EQ(capacity2, capacity) << "capacity the same after erase";
    mBuffer.append(ch.in(), temp, capacity - 1);
    capacity2 = mBuffer.capacity();
    EXPECT_EQ(capacity2, capacity) << "capacity the same after append";

    delete[] temp;
}

#if 0
TEST_F(LLBufferArrayTest, IMBinaryBucket)
{
    char buffer[1024];  /* Flawfinder: ignore */
    S32 size = sprintf(buffer,
                    "%d|%d|%s|%s|%s|%s|%s|%x|%x|%x|%x|%x|%s|%s|%d|%d|%x",
                    7,
                    7,
                    "Hang Glider INFO",
                    "18e84d1e-04a4-4c0d-8cb6-6c73477f0a9a",
                    "0e346d8b-4433-4d66-a6b0-fd37083abc4c",
                    "0e346d8b-4433-4d66-a6b0-fd37083abc4c",
                    "00000000-0000-0000-0000-000000000000",
                    0x7fffffff,
                    0x7fffffff,
                    0,
                    0,
                    0x7fffffff,
                    "69e0d357-2e7c-8990-a2bc-7f61c868e5a3",
                    "2004-06-04 16:09:17 note card",
                    0,
                    10,
                    0) + 1;

    //const char* expected = "7|7|Hang Glider INFO|18e84d1e-04a4-4c0d-8cb6-6c73477f0a9a|0e346d8b-4433-4d66-a6b0-fd37083abc4c|0e346d8b-4433-4d66-a6b0-fd37083abc4c|00000000-0000-0000-0000-000000000000|7fffffff|7fffffff|0|0|7fffffff|69e0d357-2e7c-8990-a2bc-7f61c868e5a3|2004-06-04 16:09:17 note card|0|10|0\0";

    LLSD* bin_bucket = LLIMInfo::buildSDfrombuffer((U8*)buffer,size);

    char post_buffer[1024];
    U32 post_size;
    LLIMInfo::getBinaryBucket(bin_bucket,(U8*)post_buffer,post_size);
    EXPECT_EQ(size,(S32)post_size) << "Buffer sizes";
    EXPECT_TRUE(!strcmp(buffer,post_buffer)) << "Buffer content";
}
#endif

class LLBufferStreamTest : public ::testing::Test
{
protected:
    LLBufferArray mBuffer;
};

TEST_F(LLBufferStreamTest, ReadWords)
{
    const char HELLO_WORLD[] = "hello world";
    const S32 str_len = static_cast<S32>(strlen(HELLO_WORLD));    /* Flawfinder: ignore */
    LLChannelDescriptors ch = mBuffer.nextChannel();
    LLBufferStream str(ch, &mBuffer);
    mBuffer.append(ch.in(), (U8*)HELLO_WORLD, str_len);
    std::string hello;
    std::string world;
    str >> hello >> world;
    EXPECT_EQ(hello, std::string("hello")) << "first word";
    EXPECT_EQ(world, std::string("world")) << "second word";
}

TEST_F(LLBufferStreamTest, ReadWordsAcrossSegments)
{
    std::string part1("Eat my shor");
    std::string part2("ts ho");
    std::string part3("mer");
    std::string ignore("ignore me");
    LLChannelDescriptors ch = mBuffer.nextChannel();
    LLBufferStream str(ch, &mBuffer);
    mBuffer.append(ch.in(), (U8*)part1.c_str(), static_cast<S32>(part1.length()));
    mBuffer.append(ch.in(), (U8*)part2.c_str(), static_cast<S32>(part2.length()));
    mBuffer.append(ch.out(), (U8*)ignore.c_str(), static_cast<S32>(ignore.length()));
    mBuffer.append(ch.in(), (U8*)part3.c_str(), static_cast<S32>(part3.length()));
    std::string eat;
    std::string my;
    std::string shorts;
    std::string homer;
    str >> eat >> my >> shorts >> homer;
    EXPECT_EQ(eat, std::string("Eat")) << "word1";
    EXPECT_EQ(my, std::string("my")) << "word2";
    EXPECT_EQ(shorts, std::string("shorts")) << "word3";
    EXPECT_EQ(homer, std::string("homer")) << "word4";
}

TEST_F(LLBufferStreamTest, SeekAndRead)
{
    std::string part1("junk in ");
    std::string part2("the trunk");
    const S32 CHANNEL = 0;
    mBuffer.append(CHANNEL, (U8*)part1.c_str(), static_cast<S32>(part1.length()));
    mBuffer.append(CHANNEL, (U8*)part2.c_str(), static_cast<S32>(part2.length()));
    U8* last = 0;
    const S32 BUF_LEN = 128;
    char buf[BUF_LEN];
    S32 len = 11;
    last = mBuffer.readAfter(CHANNEL, last, (U8*)buf, len);
    buf[len] = '\0';
    std::string actual(buf);
    ASSERT_EQ(actual, std::string("junk in the")) << "first read";
    last = mBuffer.seek(CHANNEL, last, -6);
    len = 12;
    last = mBuffer.readAfter(CHANNEL, last, (U8*)buf, len);
    buf[len] = '\0';
    actual.assign(buf);
    EXPECT_EQ(actual, std::string("in the trunk")) << "seek and read";
}

TEST_F(LLBufferStreamTest, SplitAfter)
{
    std::string phrase("zippity do da!");
    const S32 CHANNEL = 0;
    mBuffer.append(CHANNEL, (U8*)phrase.c_str(), static_cast<S32>(phrase.length()));
    const S32 BUF_LEN = 128;
    char buf[BUF_LEN];
    S32 len = 7;
    U8* last = mBuffer.readAfter(CHANNEL, NULL, (U8*)buf, len);
    mBuffer.splitAfter(last);
    LLBufferArray::segment_iterator_t it = mBuffer.beginSegment();
    LLBufferArray::segment_iterator_t end = mBuffer.endSegment();
    std::string first((char*)((*it).data()), (*it).size());
    ASSERT_EQ(first, std::string("zippity")) << "first part";
    ++it;
    std::string second((char*)((*it).data()), (*it).size());
    ASSERT_EQ(second, std::string(" do da!")) << "second part";
    ++it;
    EXPECT_TRUE((it == end)) << "iterators equal";
}

TEST_F(LLBufferStreamTest, StreamToBuffer)
{
    LLChannelDescriptors ch = mBuffer.nextChannel();
    LLBufferStream str(ch, &mBuffer);
    std::string h1("hello");
    std::string h2(", how are you doing?");
    std::string expected(h1);
    expected.append(h2);
    str << h1 << h2;
    str.flush();
    const S32 BUF_LEN = 128;
    char buf[BUF_LEN];
    S32 actual_len = BUF_LEN;
    S32 expected_len = static_cast<S32>(h1.size() + h2.size());
    (void) mBuffer.readAfter(ch.out(), NULL, (U8*)buf, actual_len);
    ASSERT_EQ(actual_len, expected_len) << "streamed size";
    buf[actual_len] = '\0';
    std::string actual(buf);
    EXPECT_EQ(actual, expected) << "streamed to buf";
}

TEST_F(LLBufferStreamTest, SeekInStream)
{
    LLChannelDescriptors ch = mBuffer.nextChannel();
    LLBufferStream bstr(ch, &mBuffer);
    std::ostringstream ostr;
    std::vector<LLUUID> ids;
    LLUUID id;
    for(int i = 0; i < 5; ++i)
    {
        id.generate();
        ids.push_back(id);
    }
    bstr << "SELECT concat(u.username, ' ', l.name) "
         << "FROM user u, user_last_name l "
         << "WHERE u.last_name_id = l.last_name_id"
         << " AND u.agent_id IN ('";
    ostr << "SELECT concat(u.username, ' ', l.name) "
         << "FROM user u, user_last_name l "
         << "WHERE u.last_name_id = l.last_name_id"
         << " AND u.agent_id IN ('";
    std::copy(
        ids.begin(),
        ids.end(),
        std::ostream_iterator<LLUUID>(bstr, "','"));
    std::copy(
        ids.begin(),
        ids.end(),
        std::ostream_iterator<LLUUID>(ostr, "','"));
    bstr.seekp(-2, std::ios::cur);
    ostr.seekp(-2, std::ios::cur);
    bstr << ") ";
    ostr << ") ";
    bstr.flush();
    const S32 BUF_LEN = 512;
    char buf[BUF_LEN];      /* Flawfinder: ignore */
    S32 actual_len = BUF_LEN;
    (void) mBuffer.readAfter(ch.out(), NULL, (U8*)buf, actual_len);
    buf[actual_len] = '\0';
    std::string actual(buf);
    std::string expected(ostr.str());
    ASSERT_EQ(actual.size(),expected.size()) << "size of string in seek";
    EXPECT_EQ(actual, expected) << "seek in ostream";
}

TEST_F(LLBufferStreamTest, TakeContentsAndStream)
{
    LLChannelDescriptors ch = mBuffer.nextChannel();
    LLBufferStream bstr(ch, &mBuffer);
    bstr << "1";
    bstr.flush();
    S32 count = mBuffer.countAfter(ch.out(), NULL);
    ASSERT_EQ(count, 1) << "buffer size 1";
    LLBufferArray buffer;
    buffer.append(ch.out(), (U8*)"2", 1);
    mBuffer.takeContents(buffer);
    count = mBuffer.countAfter(ch.out(), NULL);
    ASSERT_EQ(count, 2) << "buffer size 2";
    bstr << "3";
    bstr.flush();
    count = mBuffer.countAfter(ch.out(), NULL);
    ASSERT_EQ(count, 3) << "buffer size 3";
    U8* temp = new U8[count];
    mBuffer.readAfter(ch.out(), NULL, temp, count);
    EXPECT_TRUE((0 == memcmp(temp, (void*)"123", 3))) << "buffer content";
    delete[] temp;
}

TEST_F(LLBufferStreamTest, ParseBinaryArray)
{
    LLChannelDescriptors ch = mBuffer.nextChannel();
    LLBufferStream ostr(ch, &mBuffer);
    typedef std::vector<U8> buf_t;
    typedef std::vector<buf_t> actual_t;
    actual_t actual;
    buf_t source;
    bool need_comma = false;
    ostr << "[";
    S32 total_size = 1;
    for(S32 i = 2000; i < 2003; ++i)
    {
        if(need_comma)
        {
            ostr << ",";
            ++total_size;
        }
        need_comma = true;
        srand(69 + i);  /* Flawfinder: ignore */
        S32 size = rand() % 1000 + 1000;
        std::generate_n(
            std::back_insert_iterator<buf_t>(source),
            size,
            rand);
        actual.push_back(source);
        ostr << "b(" << size << ")\"";
        total_size += 8;
        ostr.write((const char*)(&source[0]), size);
        total_size += size;
        source.clear();
        ostr << "\"";
        ++total_size;
    }
    ostr << "]";
    ++total_size;
    ostr.flush();

    // now that we have a bunch of data on a stream, parse it all.
    ch = mBuffer.nextChannel();
    S32 count = mBuffer.countAfter(ch.in(), NULL);
    ASSERT_EQ(count, total_size) << "size of buffer";
    LLBufferStream istr(ch, &mBuffer);
    LLSD data;
    count = LLSDSerialize::fromNotation(data, istr, total_size);
    ASSERT_TRUE(data.isDefined()) << "sd parsed";

    for(S32 j = 0; j < 3; ++j)
    {
        std::ostringstream name;
        LLSD child(data[j]);
        name << "found buffer " << j;
        ASSERT_TRUE(child.isDefined()) << name.str();
        source = child.asBinary();
        name.str("");
        name << "buffer " << j << " size";
        ASSERT_EQ(source.size(), actual[j].size()) << name.str();
        name.str("");
        name << "buffer " << j << " contents";
        ASSERT_TRUE(
            (0 == memcmp(&source[0], &actual[j][0], source.size()))) << name.str();
    }
}

TEST_F(LLBufferStreamTest, ParseBinaryMap)
{
    LLChannelDescriptors ch = mBuffer.nextChannel();
    LLBufferStream ostr(ch, &mBuffer);
    typedef std::vector<U8> buf_t;
    buf_t source;
    bool need_comma = false;
    ostr << "{";
    S32 total_size = 1;
    for(S32 i = 1000; i < 3000; ++i)
    {
        if(need_comma)
        {
            ostr << ",";
            ++total_size;
        }
        need_comma = true;
        ostr << "'" << i << "':";
        total_size += 7;
        srand(69 + i);      /* Flawfinder: ignore */
        S32 size = rand() % 1000 + 1000;
        std::generate_n(
            std::back_insert_iterator<buf_t>(source),
            size,
            rand);
        ostr << "b(" << size << ")\"";
        total_size += 8;
        ostr.write((const char*)(&source[0]), size);
        total_size += size;
        source.clear();
        ostr << "\"";
        ++total_size;
    }
    ostr << "}";
    ++total_size;
    ostr.flush();

    // now that we have a bunch of data on a stream, parse it all.
    ch = mBuffer.nextChannel();
    S32 count = mBuffer.countAfter(ch.in(), NULL);
    ASSERT_EQ(count, total_size) << "size of buffer";
    LLBufferStream istr(ch, &mBuffer);
    LLSD data;
    count = LLSDSerialize::fromNotation(data, istr, total_size);
    EXPECT_TRUE(data.isDefined()) << "sd parsed";
}

TEST_F(LLBufferStreamTest, ParseLoginStream)
{
//#if LL_WINDOWS && _MSC_VER >= 1400
//        skip_fail("Fails on VS2005 due to broken LLSDSerialize::fromNotation() parser.");
//#endif
    const char LOGIN_STREAM[] = "{'method':'login', 'parameter': [ {"
                                    "'uri': 'sl-am:kellys.region.siva.lindenlab.com/location?start=url&px=128&py=128&pz=128&lx=0&ly=0&lz=0'}, "
                                    "{'version': i1}, {'texture_data': [ '61d724fb-ad79-f637-2186-5cf457560daa', '6e38b9be-b7cc-e77a-8aec-029a42b0b416', "
                                    "'a9073524-e89b-2924-ca6e-a81944109a1a', '658f18b5-5f1e-e593-f5d5-36c3abc7249a', '0cc799f4-8c99-6b91-bd75-b179b12429e2', "
                                    "'59fd9b64-8300-a425-aad8-2ffcbe9a49d2', '59fd9b64-8300-a425-aad8-2ffcbe9a49d2', '5748decc-f629-461c-9a36-a35a221fe21f', "
                                    "'b8fc9be2-26a6-6b47-690b-0e902e983484', 'a13ca0fe-3802-dc97-e79a-70d12171c724', 'dd9643cf-fd5d-0376-ed4a-b1cc646a97d5', "
                                    "'4ad13ae9-a112-af09-210a-cf9353a7a9e7', 'c228d1cf-4b5d-4ba8-84f4-899a0796aa97', 'c228d1cf-4b5d-4ba8-84f4-899a0796aa97', "
                                    "'c228d1cf-4b5d-4ba8-84f4-899a0796aa97', 'c228d1cf-4b5d-4ba8-84f4-899a0796aa97', 'c228d1cf-4b5d-4ba8-84f4-899a0796aa97', "
                                    "'5748decc-f629-461c-9a36-a35a221fe21f', 'c228d1cf-4b5d-4ba8-84f4-899a0796aa97', 'c228d1cf-4b5d-4ba8-84f4-899a0796aa97'],"
                                    "'session_id': '324cfa9f-fe5d-4d1c-a317-35f20a86a4d1','position': [ i128, i128, i128],'last_name': 'Linden','group_title': '-> !BLING! <-','group_name': 'test!','agent_access': 'M',"
                                    "'attachment_data': [ {'asset_id': 'aaede2b1-9955-09d4-5c93-2b557c778cf3','attachment_point': i6,'item_id': 'f3694abc-5122-db33-73d9-e0f4288dc2bf'}],"
                                    "'buddy_ids': [ '101358d5-469d-4b24-9b85-4dc3c05e635d', '1b00fec7-6265-4875-acac-80d9cfe9295c', '203ad6df-b522-491d-ba48-4e24eb57aeff', "
                                    "'22d4dcdb-aebb-47fa-b925-a871cc75ee48','27da3df5-1339-4463-80aa-40504ee3b3e5', '299d1720-b61f-4268-8c29-9614aa2d44c2', "
                                    "'2b048a24-2737-4994-9fa5-becc8e466253', '2cd5dc14-a853-49a4-be3c-a5a7178e37bc', '3de548e1-57be-cfea-2b78-83ae3ad95998', "
                                    "'3dee98e4-a6a3-4543-91c3-bbd528447ba7', '3e2d81a3-6263-6ffe-ad5c-8ce04bee07e9', '40e70b98-fed7-47f3-9700-1bce93f9350b', "
                                    "'50a9b68e-b5aa-4d35-9137-3cfebda0a15c', '54295571-9357-43ff-ae74-a83b5138160f', '6191e2d7-5f96-4856-bdab-af0f79f47ae4', "
                                    "'63e577d8-cd34-4235-a0a3-de0500133364', '79cfb666-4fd0-4af7-95df-fb7d96b4e24d', '8121c2f3-4a88-4c33-9899-8fc1273f47ee', "
                                    "'909da964-ef23-4f2a-ba13-f2a8cfd454b6','a2e76fcd-9360-4f6d-a924-000000000001', 'aaa6d664-527e-4d83-9cbb-7ef79ccc7cc8', "
                                    "'b79bfb6c-23be-49eb-b35b-30ff2f501b37', 'ba0d9c79-148c-4a79-8e3c-0665eebe2427', 'bc9bda98-57cd-498f-b993-4ff1ac9dec93', "
                                    "'c62d16f6-81cb-419d-9cac-e46dc394084d', 'd48f8fa7-2512-4fe5-80c8-c0a923412e07', 'd77e3e24-7e6c-4c3f-96d0-a1746337f8fb', "
                                    "'da615c63-a84b-4592-a3d6-a90dd3e92e6e', 'df47190a-7eb7-4aff-985f-2d1d3ad6c6e9', 'e3380196-72cd-499c-a2ba-caa180bd5fe4', "
                                    "'e937863f-f134-4207-803b-d6e686651d6c', 'efcdf98b-5269-45ef-ac7a-0671f09ea9d9'],"
                                    "'circuit_code': i124,'group_id': '8615c885-9cf0-bf0a-6e40-0c11462aa652','limited_to_estate': i1,'look_at': [ i0, i0, i0],"
                                    "'agent_id': '0e346d8b-4433-4d66-a6b0-fd37083abc4c','first_name': 'Kelly','start': 'url'}]}";
    LLChannelDescriptors ch = mBuffer.nextChannel();
    mBuffer.append(ch.out(), (U8*)LOGIN_STREAM, static_cast<S32>(strlen(LOGIN_STREAM)));      /* Flawfinder: ignore */
    ch = mBuffer.nextChannel();
    LLBufferStream istr(ch, &mBuffer);
    LLSD data;
    S32 count = LLSDSerialize::fromNotation(
        data,
        istr,
        mBuffer.count(ch.in()));
    ASSERT_TRUE((count > 0)) << "parsed something";
    ASSERT_TRUE(data.isDefined()) << "sd parsed";
    ASSERT_EQ(data.type(), LLSD::TypeMap) << "sd type";
    ASSERT_TRUE(data.has("method")) << "has method";
    ASSERT_TRUE(data.has("parameter")) << "has parameter";
    LLSD parameter = data["parameter"];
    ASSERT_EQ(parameter.type(), LLSD::TypeArray) << "parameter is array";
    LLSD agent_params = parameter[2];
    std::string s_value;
    s_value = agent_params["last_name"].asString();
    EXPECT_EQ(s_value, std::string("Linden")) << "last name";
    s_value = agent_params["first_name"].asString();
    EXPECT_EQ(s_value, std::string("Kelly")) << "first name";
    s_value = agent_params["agent_access"].asString();
    EXPECT_EQ(s_value, std::string("M")) << "agent access";
    s_value = agent_params["group_name"].asString();
    EXPECT_EQ(s_value, std::string("test!")) << "group name";
    s_value = agent_params["group_title"].asString();
    EXPECT_EQ(s_value, std::string("-> !BLING! <-")) << "group title";

    LLUUID agent_id("0e346d8b-4433-4d66-a6b0-fd37083abc4c");
    LLUUID id = agent_params["agent_id"];
    EXPECT_EQ(id, agent_id) << "agent id";
    LLUUID session_id("324cfa9f-fe5d-4d1c-a317-35f20a86a4d1");
    id = agent_params["session_id"];
    EXPECT_EQ(id, session_id) << "session id";
    LLUUID group_id ("8615c885-9cf0-bf0a-6e40-0c11462aa652");
    id = agent_params["group_id"];
    EXPECT_EQ(id, group_id) << "group id";

    S32 i_val = agent_params["limited_to_estate"];
    EXPECT_EQ(i_val, 1) << "limited to estate";
    i_val = agent_params["circuit_code"];
    EXPECT_EQ(i_val, 124) << "circuit code";
}


TEST_F(LLBufferStreamTest, ParserErrorReturnValue)
{
    std::string val = "{!'foo'@:#'bar'}";
    std::istringstream istr;
    istr.str(val);
    LLSD sd;
    S32 count = LLSDSerialize::fromNotation(sd, istr, val.size());
    EXPECT_EQ(count, -1) << "parser error return value";
    EXPECT_TRUE(sd.isUndefined()) << "data undefined";
}

TEST_F(LLBufferStreamTest, NestedParserErrorReturnValue)
{
//#if LL_WINDOWS && _MSC_VER >= 1400
//        skip_fail("Fails on VS2005 due to broken LLSDSerialize::fromNotation() parser.");
//#endif
    std::string val = "{!'foo':[i1,'hi',{@'bar'#:[$i2%,^'baz'&]*}+]=}";
    std::istringstream istr;
    istr.str(val);
    LLSD sd;
    S32 count = LLSDSerialize::fromNotation(sd, istr, val.size());
    EXPECT_EQ(count, -1) << "parser error return value";
    EXPECT_TRUE(sd.isUndefined()) << "data undefined";
}


class LLPumpIOChainTest : public ::testing::Test
{
protected:
    apr_pool_t* mPool;
    LLPumpIO* mPump;
    LLPumpIO::chain_t mChain;

    LLPumpIOChainTest()
    {
        apr_pool_create(&mPool, NULL);
        mPump = new LLPumpIO(mPool);
    }

    ~LLPumpIOChainTest()
    {
        mChain.clear();
        delete mPump;
        apr_pool_destroy(mPool);
    }
};

TEST_F(LLPumpIOChainTest, FlushToStringExtractor)
{
    LLPipeStringExtractor* extractor = new LLPipeStringExtractor();

    mChain.push_back(LLIOPipe::ptr_t(new LLIOFlush));
    mChain.push_back(LLIOPipe::ptr_t(extractor));

    LLTimer timer;
    timer.setTimerExpirySec(100.0f);

    mPump->addChain(mChain, DEFAULT_CHAIN_EXPIRY_SECS);
    while(!extractor->done() && !timer.hasExpired())
    {
        mPump->pump();
        mPump->callback();
    }

    ASSERT_TRUE(extractor->done()) << "reading string finished";
    EXPECT_EQ(extractor->string(), "") << "string was empty";
}

/*
namespace tut
{
    struct double_construct
    {
    public:
        double_construct()
        {
            LL_INFOS() << "constructed" << LL_ENDL;
        }
        ~double_construct()
        {
            LL_INFOS() << "destroyed" << LL_ENDL;
        }
    };
    typedef test_group<double_construct> double_construct_test_group;
    typedef double_construct_test_group::object dc_test_object;
    double_construct_test_group dctest("double construct");
    template<> template<>
    void dc_test_object::test<1>()
    {
        ensure("test 1", true);
    }
}
*/

/**
 * @brief we want to test the pipes & pumps under bad conditions.
 */
class LLPumpIOFitnessTest : public ::testing::Test
{
protected:
    enum
    {
        SERVER_LISTEN_PORT = 13050
    };

    LLPumpIOFitnessTest()
    {
        LLFrameTimer::updateFrameTime();
        apr_pool_create(&mPool, NULL);
        mPump = new LLPumpIO(mPool);
        mSocket = LLSocket::create(
            mPool,
            LLSocket::STREAM_TCP,
            SERVER_LISTEN_PORT,
            "127.0.0.1");
    }

    ~LLPumpIOFitnessTest()
    {
        mSocket.reset();
        delete mPump;
        apr_pool_destroy(mPool);
    }

    apr_pool_t* mPool;
    LLPumpIO* mPump;
    LLSocket::ptr_t mSocket;
};

TEST_F(LLPumpIOFitnessTest, UnreadStringResponse)
{
    LL_DEBUGS() << "LLPumpIOFitnessTest.UnreadStringResponse" << LL_ENDL;

    // Set up the server
    //LL_DEBUGS() << "fitness_test_object::test<1> - setting up server."
    //   << LL_ENDL;
    LLPumpIO::chain_t chain;
    typedef LLCloneIOFactory<LLPipeStringInjector> emitter_t;
    emitter_t* emitter = new emitter_t(
        new LLPipeStringInjector("suckers never play me"));
    std::shared_ptr<LLChainIOFactory> factory(emitter);
    LLIOServerSocket* server = new LLIOServerSocket(
        mPool,
        mSocket,
        factory);
    server->setResponseTimeout(SHORT_CHAIN_EXPIRY_SECS);
    chain.push_back(LLIOPipe::ptr_t(server));
    mPump->addChain(chain, NEVER_CHAIN_EXPIRY_SECS);

    // We need to tickle the pump a little to set up the listen()
    //LL_DEBUGS() << "fitness_test_object::test<1> - initializing server."
    //   << LL_ENDL;
    pump_loop(mPump, 0.1f);

    // Set up the client
    //LL_DEBUGS() << "fitness_test_object::test<1> - connecting client."
    //   << LL_ENDL;
    LLSocket::ptr_t client = LLSocket::create(mPool, LLSocket::STREAM_TCP);
    LLHost server_host("127.0.0.1", SERVER_LISTEN_PORT);
    bool connected = client->blockingConnect(server_host);
    ASSERT_TRUE(connected) << "Connected to server";
    LL_DEBUGS() << "connected" << LL_ENDL;

    // We have connected, since the socket reader does not block,
    // the first call to read data will return EAGAIN, so we need
    // to write something.
    chain.clear();
    chain.push_back(LLIOPipe::ptr_t(new LLPipeStringInjector("hi")));
    chain.push_back(LLIOPipe::ptr_t(new LLIOSocketWriter(client)));
    chain.push_back(LLIOPipe::ptr_t(new LLIONull));
    mPump->addChain(chain, 1.0f);

    // Now, the server should immediately send the data, but we'll
    // never read it. pump for a bit
    F32 elapsed = pump_loop(mPump, 2.0f);
    EXPECT_TRUE((elapsed < 3.0f)) << "Did not take too long";
}

TEST_F(LLPumpIOFitnessTest, UnreadFuzzClientExpiresFirst)
{
    LL_DEBUGS() << "LLPumpIOFitnessTest.UnreadFuzzClientExpiresFirst" << LL_ENDL;

    // Set up the server
    LLPumpIO::chain_t chain;
    typedef LLCloneIOFactory<LLIOFuzz> emitter_t;
    emitter_t* emitter = new emitter_t(new LLIOFuzz(1000000));
    std::shared_ptr<LLChainIOFactory> factory(emitter);
    LLIOServerSocket* server = new LLIOServerSocket(
        mPool,
        mSocket,
        factory);
    server->setResponseTimeout(SHORT_CHAIN_EXPIRY_SECS);
    chain.push_back(LLIOPipe::ptr_t(server));
    mPump->addChain(chain, NEVER_CHAIN_EXPIRY_SECS);

    // We need to tickle the pump a little to set up the listen()
    pump_loop(mPump, 0.1f);

    // Set up the client
    LLSocket::ptr_t client = LLSocket::create(mPool, LLSocket::STREAM_TCP);
    LLHost server_host("127.0.0.1", SERVER_LISTEN_PORT);
    bool connected = client->blockingConnect(server_host);
    ASSERT_TRUE(connected) << "Connected to server";
    LL_DEBUGS() << "connected" << LL_ENDL;

    // We have connected, since the socket reader does not block,
    // the first call to read data will return EAGAIN, so we need
    // to write something.
    chain.clear();
    chain.push_back(LLIOPipe::ptr_t(new LLPipeStringInjector("hi")));
    chain.push_back(LLIOPipe::ptr_t(new LLIOSocketWriter(client)));
    chain.push_back(LLIOPipe::ptr_t(new LLIONull));
    mPump->addChain(chain, SHORT_CHAIN_EXPIRY_SECS / 2.0f);

    // Now, the server should immediately send the data, but we'll
    // never read it. pump for a bit
    F32 elapsed = pump_loop(mPump, SHORT_CHAIN_EXPIRY_SECS * 2.0f);
    EXPECT_TRUE((elapsed < 3.0f)) << "Did not take too long";
}

TEST_F(LLPumpIOFitnessTest, UnreadFuzzServerExpiresFirst)
{
    LL_DEBUGS() << "LLPumpIOFitnessTest.UnreadFuzzServerExpiresFirst" << LL_ENDL;

    // Set up the server
    LLPumpIO::chain_t chain;
    typedef LLCloneIOFactory<LLIOFuzz> emitter_t;
    emitter_t* emitter = new emitter_t(new LLIOFuzz(1000000));
    std::shared_ptr<LLChainIOFactory> factory(emitter);
    LLIOServerSocket* server = new LLIOServerSocket(
        mPool,
        mSocket,
        factory);
    server->setResponseTimeout(SHORT_CHAIN_EXPIRY_SECS);
    chain.push_back(LLIOPipe::ptr_t(server));
    mPump->addChain(chain, NEVER_CHAIN_EXPIRY_SECS);

    // We need to tickle the pump a little to set up the listen()
    pump_loop(mPump, 0.1f);

    // Set up the client
    LLSocket::ptr_t client = LLSocket::create(mPool, LLSocket::STREAM_TCP);
    LLHost server_host("127.0.0.1", SERVER_LISTEN_PORT);
    bool connected = client->blockingConnect(server_host);
    ASSERT_TRUE(connected) << "Connected to server";
    LL_DEBUGS() << "connected" << LL_ENDL;

    // We have connected, since the socket reader does not block,
    // the first call to read data will return EAGAIN, so we need
    // to write something.
    chain.clear();
    chain.push_back(LLIOPipe::ptr_t(new LLPipeStringInjector("hi")));
    chain.push_back(LLIOPipe::ptr_t(new LLIOSocketWriter(client)));
    chain.push_back(LLIOPipe::ptr_t(new LLIONull));
    mPump->addChain(chain, SHORT_CHAIN_EXPIRY_SECS * 2.0f);

    // Now, the server should immediately send the data, but we'll
    // never read it. pump for a bit
    F32 elapsed = pump_loop(mPump, SHORT_CHAIN_EXPIRY_SECS * 2.0f + 1.0f);
    EXPECT_TRUE((elapsed < 4.0f)) << "Did not take too long";
}

TEST_F(LLPumpIOFitnessTest, UnreadFuzzClientNeverExpires)
{
    LL_DEBUGS() << "LLPumpIOFitnessTest.UnreadFuzzClientNeverExpires" << LL_ENDL;

    // Set up the server
    LLPumpIO::chain_t chain;
    typedef LLCloneIOFactory<LLIOFuzz> emitter_t;
    emitter_t* emitter = new emitter_t(new LLIOFuzz(1000000));
    std::shared_ptr<LLChainIOFactory> factory(emitter);
    LLIOServerSocket* server = new LLIOServerSocket(
        mPool,
        mSocket,
        factory);
    server->setResponseTimeout(SHORT_CHAIN_EXPIRY_SECS + 1.80f);
    chain.push_back(LLIOPipe::ptr_t(server));
    mPump->addChain(chain, NEVER_CHAIN_EXPIRY_SECS);

    // We need to tickle the pump a little to set up the listen()
    pump_loop(mPump, 0.1f);

    // Set up the client
    LLSocket::ptr_t client = LLSocket::create(mPool, LLSocket::STREAM_TCP);
    LLHost server_host("127.0.0.1", SERVER_LISTEN_PORT);
    bool connected = client->blockingConnect(server_host);
    ASSERT_TRUE(connected) << "Connected to server";
    LL_DEBUGS() << "connected" << LL_ENDL;

    // We have connected, since the socket reader does not block,
    // the first call to read data will return EAGAIN, so we need
    // to write something.
    chain.clear();
    chain.push_back(LLIOPipe::ptr_t(new LLPipeStringInjector("hi")));
    chain.push_back(LLIOPipe::ptr_t(new LLIOSocketWriter(client)));
    chain.push_back(LLIOPipe::ptr_t(new LLIONull));
    mPump->addChain(chain, NEVER_CHAIN_EXPIRY_SECS);

    // Now, the server should immediately send the data, but we'll
    // never read it. pump for a bit
    F32 elapsed = pump_loop(mPump, SHORT_CHAIN_EXPIRY_SECS + 3.0f);
    EXPECT_TRUE((elapsed < DEFAULT_CHAIN_EXPIRY_SECS)) << "Did not take too long";
}

TEST_F(LLPumpIOFitnessTest, SleeperResponseTimeout)
{
    // Set up the server
    LLPumpIO::chain_t chain;
    typedef LLCloneIOFactory<LLIOSleeper> sleeper_t;
    sleeper_t* sleeper = new sleeper_t(new LLIOSleeper);
    std::shared_ptr<LLChainIOFactory> factory(sleeper);
    LLIOServerSocket* server = new LLIOServerSocket(
        mPool,
        mSocket,
        factory);
    server->setResponseTimeout(1.0);
    chain.push_back(LLIOPipe::ptr_t(server));
    mPump->addChain(chain, NEVER_CHAIN_EXPIRY_SECS);
    // We need to tickle the pump a little to set up the listen()
    pump_loop(mPump, 0.1f);
    auto count = mPump->runningChains();
    ASSERT_EQ(count, 1U) << "server chain onboard";
    LL_DEBUGS() << "** Server is up." << LL_ENDL;

    // Set up the client
    LLSocket::ptr_t client = LLSocket::create(mPool, LLSocket::STREAM_TCP);
    LLHost server_host("127.0.0.1", SERVER_LISTEN_PORT);
    bool connected = client->blockingConnect(server_host);
    ASSERT_TRUE(connected) << "Connected to server";
    LL_DEBUGS() << "connected" << LL_ENDL;
    pump_loop(mPump,0.1f);
    count = mPump->runningChains();
    ASSERT_EQ(count, 2U) << "server chain onboard";
    LL_DEBUGS() << "** Client is connected." << LL_ENDL;

    // We have connected, since the socket reader does not block,
    // the first call to read data will return EAGAIN, so we need
    // to write something.
    chain.clear();
    chain.push_back(LLIOPipe::ptr_t(new LLPipeStringInjector("hi")));
    chain.push_back(LLIOPipe::ptr_t(new LLIOSocketWriter(client)));
    chain.push_back(LLIOPipe::ptr_t(new LLIONull));
    mPump->addChain(chain, 0.2f);
    chain.clear();

    // pump for a bit and make sure all 3 chains are running
    pump_loop(mPump,0.1f);
    count = mPump->runningChains();
    // EXPECT_EQ(count, 3U) << "client chain onboard"; commented out because it fails frequently - appears to be timing sensitive
    LL_DEBUGS() << "** request should have been sent." << LL_ENDL;

    // pump for long enough the the client socket closes, and the
    // server socket should not be closed yet.
    pump_loop(mPump,0.2f);
    count = mPump->runningChains();
    ASSERT_EQ(count, 2U) << "client chain timed out ";
    LL_DEBUGS() << "** client chain should be closed." << LL_ENDL;

    // At this point, the socket should be closed by the timeout
    pump_loop(mPump,1.0f);
    count = mPump->runningChains();
    EXPECT_EQ(count, 1U) << "accepted socked close";
    LL_DEBUGS() << "** Sleeper should have timed out.." << LL_ENDL;
}

/*
'asset_data':b(12100)"{'task_id':ucc706f2d-0b68-68f8-11a4-f1043ff35ca0}\n{\n\tname\tObject|\n\tpermissions 0\n\t{\n\t\tbase_mask\t7fffffff\n\t\towner_mask\t7fffffff\n\t\tgroup_mask\t00000000\n\t\teveryone_mask\t00000000\n\t\tnext_owner_mask\t7fffffff\n\t\tcreator_id\t13fd9595-a47b-4d64-a5fb-6da645f038e0\n\t\towner_id\t3c115e51-04f4-523c-9fa6-98aff1034730\n\t\tlast_owner_id\t3c115e51-04f4-523c-9fa6-98aff1034730\n\t\tgroup_id\t00000000-0000-0000-0000-000000000000\n\t}\n\tlocal_id\t217444921\n\ttotal_crc\t323\n\ttype\t2\n\ttask_valid\t2\n\ttravel_access\t13\n\tdisplayopts\t2\n\tdisplaytype\tv\n\tpos\t-0.368634403\t0.00781063363\t-0.569040775\n\toldpos\t150.117996\t25.8658009\t8.19664001\n\trotation\t-0.06293071806430816650390625\t-0.6995697021484375\t-0.7002241611480712890625\t0.1277817934751510620117188\n\tchildpos\t-0.00499999989\t-0.0359999985\t0.307999998\n\tchildrot\t-0.515492737293243408203125\t-0.46601200103759765625\t0.529055416584014892578125\t0.4870323240756988525390625\n\tscale\t0.074629\t0.289956\t0.01\n\tsit_offset\t0\t0\t0\n\tcamera_eye_offset\t0\t0\t0\n\tcamera_at_offset\t0\t0\t0\n\tsit_quat\t0\t0\t0\t1\n\tsit_hint\t0\n\tstate\t160\n\tmaterial\t3\n\tsoundid\t00000000-0000-0000-0000-000000000000\n\tsoundgain\t0\n\tsoundradius\t0\n\tsoundflags\t0\n\ttextcolor\t0 0 0 1\n\tselected\t0\n\tselector\t00000000-0000-0000-0000-000000000000\n\tusephysics\t0\n\trotate_x\t1\n\trotate_y\t1\n\trotate_z\t1\n\tphantom\t0\n\tremote_script_access_pin\t0\n\tvolume_detect\t0\n\tblock_grabs\t0\n\tdie_at_edge\t0\n\treturn_at_edge\t0\n\ttemporary\t0\n\tsandbox\t0\n\tsandboxhome\t0\t0\t0\n\tshape 0\n\t{\n\t\tpath 0\n\t\t{\n\t\t\tcurve\t16\n\t\t\tbegin\t0\n\t\t\tend\t1\n\t\t\tscale_x\t1\n\t\t\tscale_y\t1\n\t\t\tshear_x\t0\n\t\t\tshear_y\t0\n\t\t\ttwist\t0\n\t\t\ttwist_begin\t0\n\t\t\tradius_offset\t0\n\t\t\ttaper_x\t0\n\t\t\ttaper_y\t0\n\t\t\trevolutions\t1\n\t\t\tskew\t0\n\t\t}\n\t\tprofile 0\n\t\t{\n\t\t\tcurve\t1\n\t\t\tbegin\t0\n\t\t\tend\t1\n\t\t\thollow\t0\n\t\t}\n\t}\n\tfaces\t6\n\t{\n\t\timageid\tddde1ffc-678b-3cda-1748-513086bdf01b\n\t\tcolors\t0.937255 0.796078 0.494118 1\n\t\tscales\t1\n\t\tscalet\t1\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t0\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\tf54a0c32-3cd1-d49a-5b4f-7b792bebc204\n\t\tcolors\t0.937255 0.796078 0.494118 1\n\t\tscales\t1\n\t\tscalet\t1\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t0\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\tf54a0c32-3cd1-d49a-5b4f-7b792bebc204\n\t\tcolors\t0.937255 0.796078 0.494118 1\n\t\tscales\t1\n\t\tscalet\t1\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t0\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\tf54a0c32-3cd1-d49a-5b4f-7b792bebc204\n\t\tcolors\t0.937255 0.796078 0.494118 1\n\t\tscales\t1\n\t\tscalet\t1\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t0\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\tf54a0c32-3cd1-d49a-5b4f-7b792bebc204\n\t\tcolors\t0.937255 0.796078 0.494118 1\n\t\tscales\t1\n\t\tscalet\t1\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t0\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\tddde1ffc-678b-3cda-1748-513086bdf01b\n\t\tcolors\t0.937255 0.796078 0.494118 1\n\t\tscales\t1\n\t\tscalet\t-1\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t0\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\tps_next_crc\t1\n\tgpw_bias\t1\n\tip\t0\n\tcomplete\tTRUE\n\tdelay\t50000\n\tnextstart\t0\n\tbirthtime\t1061088050622956\n\treztime\t1094866329019785\n\tparceltime\t1133568981980596\n\ttax_rate\t1.00084\n\tscratchpad\t0\n\t{\n\t\n\t}\n\tsale_info\t0\n\t{\n\t\tsale_type\tnot\n\t\tsale_price\t10\n\t}\n\tcorrect_family_id\t00000000-0000-0000-0000-000000000000\n\thas_rezzed\t0\n\tpre_link_base_mask\t7fffffff\n\tlinked \tchild\n\tdefault_pay_price\t-2\t1\t5\t10\t20\n}\n{'task_id':u61fa7364-e151-0597-774c-523312dae31b}\n{\n\tname\tObject|\n\tpermissions 0\n\t{\n\t\tbase_mask\t7fffffff\n\t\towner_mask\t7fffffff\n\t\tgroup_mask\t00000000\n\t\teveryone_mask\t00000000\n\t\tnext_owner_mask\t7fffffff\n\t\tcreator_id\t13fd9595-a47b-4d64-a5fb-6da645f038e0\n\t\towner_id\t3c115e51-04f4-523c-9fa6-98aff1034730\n\t\tlast_owner_id\t3c115e51-04f4-523c-9fa6-98aff1034730\n\t\tgroup_id\t00000000-0000-0000-0000-000000000000\n\t}\n\tlocal_id\t217444922\n\ttotal_crc\t324\n\ttype\t2\n\ttask_valid\t2\n\ttravel_access\t13\n\tdisplayopts\t2\n\tdisplaytype\tv\n\tpos\t-0.367110789\t0.00780026987\t-0.566269755\n\toldpos\t150.115005\t25.8479004\t8.18669987\n\trotation\t0.47332942485809326171875\t-0.380102097988128662109375\t-0.5734078884124755859375\t0.550168216228485107421875\n\tchildpos\t-0.00499999989\t-0.0370000005\t0.305000007\n\tchildrot\t-0.736649334430694580078125\t-0.03042060509324073791503906\t-0.02784589119255542755126953\t0.67501628398895263671875\n\tscale\t0.074629\t0.289956\t0.01\n\tsit_offset\t0\t0\t0\n\tcamera_eye_offset\t0\t0\t0\n\tcamera_at_offset\t0\t0\t0\n\tsit_quat\t0\t0\t0\t1\n\tsit_hint\t0\n\tstate\t160\n\tmaterial\t3\n\tsoundid\t00000000-0000-0000-0000-000000000000\n\tsoundgain\t0\n\tsoundradius\t0\n\tsoundflags\t0\n\ttextcolor\t0 0 0 1\n\tselected\t0\n\tselector\t00000000-0000-0000-0000-000000000000\n\tusephysics\t0\n\trotate_x\t1\n\trotate_y\t1\n\trotate_z\t1\n\tphantom\t0\n\tremote_script_access_pin\t0\n\tvolume_detect\t0\n\tblock_grabs\t0\n\tdie_at_edge\t0\n\treturn_at_edge\t0\n\ttemporary\t0\n\tsandbox\t0\n\tsandboxhome\t0\t0\t0\n\tshape 0\n\t{\n\t\tpath 0\n\t\t{\n\t\t\tcurve\t16\n\t\t\tbegin\t0\n\t\t\tend\t1\n\t\t\tscale_x\t1\n\t\t\tscale_y\t1\n\t\t\tshear_x\t0\n\t\t\tshear_y\t0\n\t\t\ttwist\t0\n\t\t\ttwist_begin\t0\n\t\t\tradius_offset\t0\n\t\t\ttaper_x\t0\n\t\t\ttaper_y\t0\n\t\t\trevolutions\t1\n\t\t\tskew\t0\n\t\t}\n\t\tprofile 0\n\t\t{\n\t\t\tcurve\t1\n\t\t\tbegin\t0\n\t\t\tend\t1\n\t\t\thollow\t0\n\t\t}\n\t}\n\tfaces\t6\n\t{\n\t\timageid\tddde1ffc-678b-3cda-1748-513086bdf01b\n\t\tcolors\t0.937255 0.796078 0.494118 1\n\t\tscales\t1\n\t\tscalet\t1\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t0\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\tf54a0c32-3cd1-d49a-5b4f-7b792bebc204\n\t\tcolors\t0.937255 0.796078 0.494118 1\n\t\tscales\t1\n\t\tscalet\t1\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t0\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\tf54a0c32-3cd1-d49a-5b4f-7b792bebc204\n\t\tcolors\t0.937255 0.796078 0.494118 1\n\t\tscales\t1\n\t\tscalet\t1\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t0\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\tf54a0c32-3cd1-d49a-5b4f-7b792bebc204\n\t\tcolors\t0.937255 0.796078 0.494118 1\n\t\tscales\t1\n\t\tscalet\t1\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t0\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\tf54a0c32-3cd1-d49a-5b4f-7b792bebc204\n\t\tcolors\t0.937255 0.796078 0.494118 1\n\t\tscales\t1\n\t\tscalet\t1\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t0\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\tddde1ffc-678b-3cda-1748-513086bdf01b\n\t\tcolors\t0.937255 0.796078 0.494118 1\n\t\tscales\t1\n\t\tscalet\t-1\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t0\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\tps_next_crc\t1\n\tgpw_bias\t1\n\tip\t0\n\tcomplete\tTRUE\n\tdelay\t50000\n\tnextstart\t0\n\tbirthtime\t1061087839248891\n\treztime\t1094866329020800\n\tparceltime\t1133568981981983\n\ttax_rate\t1.00084\n\tscratchpad\t0\n\t{\n\t\n\t}\n\tsale_info\t0\n\t{\n\t\tsale_type\tnot\n\t\tsale_price\t10\n\t}\n\tcorrect_family_id\t00000000-0000-0000-0000-000000000000\n\thas_rezzed\t0\n\tpre_link_base_mask\t7fffffff\n\tlinked \tchild\n\tdefault_pay_price\t-2\t1\t5\t10\t20\n}\n{'task_id':ub8d68643-7dd8-57af-0d24-8790032aed0c}\n{\n\tname\tObject|\n\tpermissions 0\n\t{\n\t\tbase_mask\t7fffffff\n\t\towner_mask\t7fffffff\n\t\tgroup_mask\t00000000\n\t\teveryone_mask\t00000000\n\t\tnext_owner_mask\t7fffffff\n\t\tcreator_id\t13fd9595-a47b-4d64-a5fb-6da645f038e0\n\t\towner_id\t3c115e51-04f4-523c-9fa6-98aff1034730\n\t\tlast_owner_id\t3c115e51-04f4-523c-9fa6-98aff1034730\n\t\tgroup_id\t00000000-0000-0000-0000-000000000000\n\t}\n\tlocal_id\t217444923\n\ttotal_crc\t235\n\ttype\t2\n\ttask_valid\t2\n\ttravel_access\t13\n\tdisplayopts\t2\n\tdisplaytype\tv\n\tpos\t-0.120029509\t-0.00284469454\t-0.0302077383\n\toldpos\t150.710999\t25.8584995\t8.19172001\n\trotation\t0.145459949970245361328125\t-0.1646589934825897216796875\t0.659558117389678955078125\t-0.718826770782470703125\n\tchildpos\t0\t-0.182999998\t-0.26699999\n\tchildrot\t0.991444766521453857421875\t3.271923924330621957778931e-05\t-0.0002416197530692443251609802\t0.1305266767740249633789062\n\tscale\t0.0382982\t0.205957\t0.368276\n\tsit_offset\t0\t0\t0\n\tcamera_eye_offset\t0\t0\t0\n\tcamera_at_offset\t0\t0\t0\n\tsit_quat\t0\t0\t0\t1\n\tsit_hint\t0\n\tstate\t160\n\tmaterial\t3\n\tsoundid\t00000000-0000-0000-0000-000000000000\n\tsoundgain\t0\n\tsoundradius\t0\n\tsoundflags\t0\n\ttextcolor\t0 0 0 1\n\tselected\t0\n\tselector\t00000000-0000-0000-0000-000000000000\n\tusephysics\t0\n\trotate_x\t1\n\trotate_y\t1\n\trotate_z\t1\n\tphantom\t0\n\tremote_script_access_pin\t0\n\tvolume_detect\t0\n\tblock_grabs\t0\n\tdie_at_edge\t0\n\treturn_at_edge\t0\n\ttemporary\t0\n\tsandbox\t0\n\tsandboxhome\t0\t0\t0\n\tshape 0\n\t{\n\t\tpath 0\n\t\t{\n\t\t\tcurve\t32\n\t\t\tbegin\t0.3\n\t\t\tend\t0.65\n\t\t\tscale_x\t1\n\t\t\tscale_y\t0.05\n\t\t\tshear_x\t0\n\t\t\tshear_y\t0\n\t\t\ttwist\t0\n\t\t\ttwist_begin\t0\n\t\t\tradius_offset\t0\n\t\t\ttaper_x\t0\n\t\t\ttaper_y\t0\n\t\t\trevolutions\t1\n\t\t\tskew\t0\n\t\t}\n\t\tprofile 0\n\t\t{\n\t\t\tcurve\t0\n\t\t\tbegin\t0\n\t\t\tend\t1\n\t\t\thollow\t0\n\t\t}\n\t}\n\tfaces\t3\n\t{\n\t\timageid\te7150bed-3e3e-c698-eb15-d17b178148af\n\t\tcolors\t0.843137 0.156863 0.156863 1\n\t\tscales\t15\n\t\tscalet\t1\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t-1.57084\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\te7150bed-3e3e-c698-eb15-d17b178148af\n\t\tcolors\t0.843137 0.156863 0.156863 1\n\t\tscales\t15\n\t\tscalet\t1\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t-1.57084\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\te7150bed-3e3e-c698-eb15-d17b178148af\n\t\tcolors\t0.843137 0.156863 0.156863 1\n\t\tscales\t15\n\t\tscalet\t1\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t-1.57084\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\tps_next_crc\t1\n\tgpw_bias\t1\n\tip\t0\n\tcomplete\tTRUE\n\tdelay\t50000\n\tnextstart\t0\n\tbirthtime\t1061087534454174\n\treztime\t1094866329021741\n\tparceltime\t1133568981982889\n\ttax_rate\t1.00326\n\tscratchpad\t0\n\t{\n\t\n\t}\n\tsale_info\t0\n\t{\n\t\tsale_type\tnot\n\t\tsale_price\t10\n\t}\n\tcorrect_family_id\t00000000-0000-0000-0000-000000000000\n\thas_rezzed\t0\n\tpre_link_base_mask\t7fffffff\n\tlinked \tchild\n\tdefault_pay_price\t-2\t1\t5\t10\t20\n}\n{'task_id':ue4b19200-9d33-962f-c8c5-6f25be3a3fd0}\n{\n\tname\tApotheosis_Immolaine_tail|\n\tpermissions 0\n\t{\n\t\tbase_mask\t7fffffff\n\t\towner_mask\t7fffffff\n\t\tgroup_mask\t00000000\n\t\teveryone_mask\t00000000\n\t\tnext_owner_mask\t7fffffff\n\t\tcreator_id\t13fd9595-a47b-4d64-a5fb-6da645f038e0\n\t\towner_id\t3c115e51-04f4-523c-9fa6-98aff1034730\n\t\tlast_owner_id\t3c115e51-04f4-523c-9fa6-98aff1034730\n\t\tgroup_id\t00000000-0000-0000-0000-000000000000\n\t}\n\tlocal_id\t217444924\n\ttotal_crc\t675\n\ttype\t1\n\ttask_valid\t2\n\ttravel_access\t13\n\tdisplayopts\t2\n\tdisplaytype\tv\n\tpos\t-0.34780401\t-0.00968400016\t-0.260098994\n\toldpos\t0\t0\t0\n\trotation\t0.73164522647857666015625\t-0.67541944980621337890625\t-0.07733880728483200073242188\t0.05022468417882919311523438\n\tvelocity\t0\t0\t0\n\tangvel\t0\t0\t0\n\tscale\t0.0382982\t0.32228\t0.383834\n\tsit_offset\t0\t0\t0\n\tcamera_eye_offset\t0\t0\t0\n\tcamera_at_offset\t0\t0\t0\n\tsit_quat\t0\t0\t0\t1\n\tsit_hint\t0\n\tstate\t160\n\tmaterial\t3\n\tsoundid\t00000000-0000-0000-0000-000000000000\n\tsoundgain\t0\n\tsoundradius\t0\n\tsoundflags\t0\n\ttextcolor\t0 0 0 1\n\tselected\t0\n\tselector\t00000000-0000-0000-0000-000000000000\n\tusephysics\t0\n\trotate_x\t1\n\trotate_y\t1\n\trotate_z\t1\n\tphantom\t0\n\tremote_script_access_pin\t0\n\tvolume_detect\t0\n\tblock_grabs\t0\n\tdie_at_edge\t0\n\treturn_at_edge\t0\n\ttemporary\t0\n\tsandbox\t0\n\tsandboxhome\t0\t0\t0\n\tshape 0\n\t{\n\t\tpath 0\n\t\t{\n\t\t\tcurve\t32\n\t\t\tbegin\t0.3\n\t\t\tend\t0.65\n\t\t\tscale_x\t1\n\t\t\tscale_y\t0.05\n\t\t\tshear_x\t0\n\t\t\tshear_y\t0\n\t\t\ttwist\t0\n\t\t\ttwist_begin\t0\n\t\t\tradius_offset\t0\n\t\t\ttaper_x\t0\n\t\t\ttaper_y\t0\n\t\t\trevolutions\t1\n\t\t\tskew\t0\n\t\t}\n\t\tprofile 0\n\t\t{\n\t\t\tcurve\t0\n\t\t\tbegin\t0\n\t\t\tend\t1\n\t\t\thollow\t0\n\t\t}\n\t}\n\tfaces\t3\n\t{\n\t\timageid\te7150bed-3e3e-c698-eb15-d17b178148af\n\t\tcolors\t0.843137 0.156863 0.156863 1\n\t\tscales\t15\n\t\tscalet\t1\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t-1.57084\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\te7150bed-3e3e-c698-eb15-d17b178148af\n\t\tcolors\t0.843137 0.156863 0.156863 1\n\t\tscales\t15\n\t\tscalet\t1\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t-1.57084\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\te7150bed-3e3e-c698-eb15-d17b178148af\n\t\tcolors\t0.843137 0.156863 0.156863 1\n\t\tscales\t15\n\t\tscalet\t1\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t-1.57084\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\tps_next_crc\t1\n\tgpw_bias\t1\n\tip\t0\n\tcomplete\tTRUE\n\tdelay\t50000\n\tnextstart\t0\n\tbirthtime\t1061087463950186\n\treztime\t1094866329022555\n\tparceltime\t1133568981984359\n\tdescription\t(No Description)|\n\ttax_rate\t1.01736\n\tnamevalue\tAttachPt U32 RW S 10\n\tnamevalue\tAttachmentOrientation VEC3 RW DS -3.110088, -0.182018, 1.493795\n\tnamevalue\tAttachmentOffset VEC3 RW DS -0.347804, -0.009684, -0.260099\n\tnamevalue\tAttachItemID STRING RW SV 20f36c3a-b44b-9bc7-87f3-018bfdfc8cda\n\tscratchpad\t0\n\t{\n\t\n\t}\n\tsale_info\t0\n\t{\n\t\tsale_type\tnot\n\t\tsale_price\t10\n\t}\n\torig_asset_id\t8747acbc-d391-1e59-69f1-41d06830e6c0\n\torig_item_id\t20f36c3a-b44b-9bc7-87f3-018bfdfc8cda\n\tfrom_task_id\t3c115e51-04f4-523c-9fa6-98aff1034730\n\tcorrect_family_id\t00000000-0000-0000-0000-000000000000\n\thas_rezzed\t0\n\tpre_link_base_mask\t7fffffff\n\tlinked \tlinked\n\tdefault_pay_price\t-2\t1\t5\t10\t20\n}\n"
*/
