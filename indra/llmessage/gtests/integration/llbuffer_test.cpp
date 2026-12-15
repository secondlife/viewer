/**
 * @file llbuffer_test.cpp
 * @author Adroit
 * @date 2007-03
 * @brief llbuffer test cases.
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

#include "llbuffer.h"
#include "llerror.h"

TEST(LLBufferTest, ChannelDescriptors)
{
    LLChannelDescriptors channelDescriptors;
    EXPECT_TRUE((0 == channelDescriptors.in() && 1 == channelDescriptors.out())) << "in() and out() functions Failed";

    S32 val = 50;
    LLChannelDescriptors channelDescriptors1(val);
    EXPECT_TRUE((50 == channelDescriptors1.in() && 51 == channelDescriptors1.out())) << "LLChannelDescriptors in() and out() functions Failed";
}

TEST(LLBufferTest, SegmentDefaultAndSetChannel)
{
    LLSegment segment;
    EXPECT_TRUE((0 == segment.getChannel() && NULL == segment.data() && 0 == segment.size())) << "LLSegment get functions failed";
    segment.setChannel(50);
    EXPECT_EQ(segment.getChannel(), 50) << "LLSegment setChannel() function failed";
    EXPECT_TRUE((true == segment.isOnChannel(50))) << "LLSegment isOnChannel() function failed";
}

TEST(LLBufferTest, SegmentConstructor)
{
    S32 channel = 30;
    const char str[] = "SecondLife";
    S32 len = sizeof(str);
    LLSegment segment(channel, (U8*)str, len);
    EXPECT_TRUE((30 == segment.getChannel() && len == segment.size() && (U8*)str == segment.data())) << "LLSegment get functions failed";
    EXPECT_TRUE(llgtest::MemoryMatches(segment.data(), segment.size(), (U8*)str, len)) << "LLSegment::data() failed";
    EXPECT_TRUE((true == segment.isOnChannel(channel))) << "LLSegment isOnChannel() function failed";
}

TEST(LLBufferTest, HeapBufferCreateSegment)
{
    S32 channel = 50;
    S32 bigSize = 16384*2;
    char str[] = "SecondLife";
    S32 smallSize = sizeof(str);

    LLSegment segment;
    LLHeapBuffer buf; // use default size of DEFAULT_HEAP_BUFFER_SIZE = 16384

    S32 requestSize;

    requestSize = 16384-1;
    ASSERT_TRUE((true == buf.createSegment(channel, requestSize, segment)) && segment.size() == requestSize) << "1. LLHeapBuffer createSegment failed";
    // second request for remainign 1 byte

    requestSize = 1;
    ASSERT_TRUE((true == buf.createSegment(channel, requestSize, segment)) && segment.size() == requestSize) << "2. LLHeapBuffer createSegment failed";

    // it should fail now.
    requestSize = 1;
    EXPECT_TRUE((false == buf.createSegment(channel, requestSize, segment))) << "3. LLHeapBuffer createSegment failed";

    LLHeapBuffer buf1(bigSize);

    // requst for more than default size but less than total sizeit should fail now.
    requestSize = 16384 + 1;
    EXPECT_TRUE((true == buf1.createSegment(channel, requestSize, segment)) && segment.size() == requestSize) << "4. LLHeapBuffer createSegment failed";

    LLHeapBuffer buf2((U8*) str, smallSize);
    requestSize = smallSize;
    ASSERT_TRUE((true == buf2.createSegment(channel, requestSize, segment)) && segment.size() == requestSize && memcmp(segment.data(), (U8*) str, requestSize) == 0) << "5. LLHeapBuffer createSegment failed";
    requestSize = smallSize+1;
    EXPECT_TRUE((false == buf2.createSegment(channel, requestSize, segment))) << "6. LLHeapBuffer createSegment failed";
}

//makeChannelConsumer()
TEST(LLBufferTest, MakeChannelConsumer)
{
    LLChannelDescriptors inchannelDescriptors(20);
    LLChannelDescriptors outchannelDescriptors = LLBufferArray::makeChannelConsumer(inchannelDescriptors);
    EXPECT_TRUE((21 == outchannelDescriptors.in())) << "LLBufferArray::makeChannelConsumer() function Failed";
}

TEST(LLBufferTest, AppendCountAfter)
{
    LLBufferArray bufferArray;
    const char array[] = "SecondLife";
    S32 len = static_cast<S32>(strlen(array));
    LLChannelDescriptors channelDescriptors = bufferArray.nextChannel();
    bufferArray.append(channelDescriptors.in(), (U8*)array, len);
    S32 count = bufferArray.countAfter(channelDescriptors.in(), NULL);
    EXPECT_EQ(count, len) << "Appended size is:";
}

//append() and prepend()
TEST(LLBufferTest, AppendPrepend)
{
    LLBufferArray bufferArray;
    const char array[] = "SecondLife";
    S32 len = static_cast<S32>(strlen(array));
    const char array1[] = "LindenLabs";
    S32 len1 = static_cast<S32>(strlen(array1));

    std::string str(array1);
    str.append(array);

    LLChannelDescriptors channelDescriptors = bufferArray.nextChannel();
    bufferArray.append(channelDescriptors.in(), (U8*)array, len);
    bufferArray.prepend(channelDescriptors.in(), (U8*)array1, len1);
    char buf[100];
    S32 len2 = 20;
    bufferArray.readAfter(channelDescriptors.in(), NULL, (U8*)buf, len2);
    ASSERT_EQ(len2, 20) << "readAfter length failed";

    buf[len2] = '\0';
    EXPECT_EQ(std::string(buf), str) << "readAfter/prepend/append failed";
}

//append()
TEST(LLBufferTest, AppendAppend)
{
    LLBufferArray bufferArray;
    const char array[] = "SecondLife";
    S32 len = static_cast<S32>(strlen(array));
    const char array1[] = "LindenLabs";
    S32 len1 = static_cast<S32>(strlen(array1));

    std::string str(array);
    str.append(array1);

    LLChannelDescriptors channelDescriptors = bufferArray.nextChannel();
    bufferArray.append(channelDescriptors.in(), (U8*)array, len);
    bufferArray.append(channelDescriptors.in(), (U8*)array1, len1);
    char buf[100];
    S32 len2 = 20;
    bufferArray.readAfter(channelDescriptors.in(), NULL, (U8*)buf, len2);
    ASSERT_EQ(len2, 20) << "readAfter length failed";

    buf[len2] = '\0';
    EXPECT_EQ(std::string(buf), str) << "readAfter/append/append failed";
}

TEST(LLBufferTest, TakeContents)
{
    LLBufferArray bufferArray;
    const char array[] = "SecondLife";
    S32 len = static_cast<S32>(strlen(array)) + 1;
    std::string str(array);
    LLChannelDescriptors channelDescriptors = bufferArray.nextChannel();
    bufferArray.append(channelDescriptors.in(), (U8*)array, len);
    LLBufferArray bufferArray1;
    ASSERT_TRUE((1 == bufferArray1.takeContents(bufferArray))) << "Contents are not copied and the source buffer is not empty";

    char buf[100];
    S32 len2 = len;
    bufferArray1.readAfter(channelDescriptors.in(), NULL, (U8*)buf, len2);
    EXPECT_EQ(std::string(buf), str) << "takeContents failed to copy";
}

//seek()
TEST(LLBufferTest, Seek)
{
    const char array[] = "SecondLife is a Virtual World";
    S32 len = static_cast<S32>(strlen(array));
    LLBufferArray bufferArray;
    bufferArray.append(0, (U8*)array, len);

    char buf[255];
    S32 len1 = 16;
    U8* last = bufferArray.readAfter(0, 0, (U8*)buf, len1);
    buf[len1] = '\0';
    last = bufferArray.seek(0, last, -2);

    len1 = 15;
    last = bufferArray.readAfter(0, last, (U8*)buf, len1);
    buf[len1] = '\0';
    std::string str(buf);
    EXPECT_EQ(str, std::string("a Virtual World")) << "Seek does'nt worked";
}

TEST(LLBufferTest, SplitAfter)
{
    const char array[] = "SecondLife is a Virtual World";
    S32 len = static_cast<S32>(strlen(array));
    LLBufferArray bufferArray;
    bufferArray.append(0, (U8*)array, len);

    char buf[255];
    S32 len1 = 10;
    U8* last = bufferArray.readAfter(0, 0, (U8*)buf, len1);
    bufferArray.splitAfter(last);
    LLBufferArray::segment_iterator_t iterator = bufferArray.beginSegment();
    ++iterator;
    std::string str(((char*)(*iterator).data()), (*iterator).size());
    EXPECT_EQ(str, std::string(" is a Virtual World")) << "Strings are not equal;splitAfter() operation failed";
}

//makeSegment()->eraseSegment()
TEST(LLBufferTest, MakeSegmentEraseSegment)
{
    LLBufferArray bufferArray;
    LLChannelDescriptors channelDescriptors;
    LLBufferArray::segment_iterator_t it;
    S32 length = 1000;
    it = bufferArray.makeSegment(channelDescriptors.out(), length);
    ASSERT_TRUE((it != bufferArray.endSegment())) << "makeSegment() function failed";
    ASSERT_TRUE(bufferArray.eraseSegment(it)) << "eraseSegment() function failed";
    EXPECT_TRUE(bufferArray.beginSegment() == bufferArray.endSegment()) << "eraseSegment() begin/end should now be same";
}

// constructSegmentAfter()
TEST(LLBufferTest, ConstructSegmentAfter)
{
    LLBufferArray bufferArray;
    LLBufferArray::segment_iterator_t it;
    LLSegment segment;
    LLBufferArray::segment_iterator_t end = bufferArray.endSegment();
    it = bufferArray.constructSegmentAfter(NULL, segment);
    EXPECT_TRUE((it == end)) << "constructSegmentAfter() function failed";
}
