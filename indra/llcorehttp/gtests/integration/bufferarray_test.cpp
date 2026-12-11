/**
 * @file bufferarray_test.cpp
 * @brief unit tests for the LLCore::BufferArray class
 *
 * $LicenseInfo:firstyear=2012&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2012, Linden Research, Inc.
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

#include "bufferarray.h"

#include <cstring>
#include <iostream>


using namespace LLCore;


TEST(BufferArray, Construction)
{
    // create a new ref counted object with an implicit reference
    BufferArray * ba = new BufferArray();
    EXPECT_EQ(ba->getRefCount(), 1) << "One ref on construction of BufferArray";
    EXPECT_EQ(0, ba->size()) << "Nothing in BA";

    // Try to read
    char buffer[20];
    size_t read_len(ba->read(0, buffer, sizeof(buffer)));
    EXPECT_EQ(0, read_len) << "Read returns empty";

    // release the implicit reference, causing the object to be released
    ba->release();
}

TEST(BufferArray, SingleWrite)
{
    // create a new ref counted object with an implicit reference
    BufferArray * ba = new BufferArray();

    // write some data to the buffer
    char str1[] = "abcdefghij";
    char buffer[256];

    size_t len = ba->write(0, str1, strlen(str1));
    EXPECT_EQ(strlen(str1), len) << "Wrote length correct";
    EXPECT_EQ(strlen(str1), ba->size()) << "Recorded size correct";

    // read some data back
    memset(buffer, 'X', sizeof(buffer));
    len = ba->read(2, buffer, 2);
    EXPECT_EQ(2, len) << "Read length correct";
    EXPECT_TRUE('c' == buffer[0] && 'd' == buffer[1]) << "Read content correct";
    EXPECT_EQ('X', buffer[2]) << "Read didn't overwrite";

    // release the implicit reference, causing the object to be released
    ba->release();
}


TEST(BufferArray, MultipleWrites)
{
    // create a new ref counted object with an implicit reference
    BufferArray * ba = new BufferArray();

    // write some data to the buffer
    char str1[] = "abcdefghij";
    size_t str1_len(strlen(str1));
    char buffer[256];

    size_t len = ba->write(0, str1, str1_len);
    EXPECT_EQ(str1_len, len) << "Wrote length correct";
    EXPECT_EQ(str1_len, ba->size()) << "Recorded size correct";

    // again...
    len = ba->write(str1_len, str1, strlen(str1));
    EXPECT_EQ(str1_len, len) << "Wrote length correct";
    EXPECT_EQ((2 * str1_len), ba->size()) << "Recorded size correct";

    // read some data back
    memset(buffer, 'X', sizeof(buffer));
    len = ba->read(8, buffer, 4);
    EXPECT_EQ(4, len) << "Read length correct";
    EXPECT_TRUE('i' == buffer[0] && 'j' == buffer[1]) << "Read content correct";
    EXPECT_TRUE('a' == buffer[2] && 'b' == buffer[3]) << "Read content correct";
    EXPECT_EQ('X', buffer[4]) << "Read didn't overwrite";

    // Read whole thing
    memset(buffer, 'X', sizeof(buffer));
    len = ba->read(0, buffer, sizeof(buffer));
    EXPECT_EQ((2 * str1_len), len) << "Read length correct";
    EXPECT_EQ(0, strncmp(buffer, str1, str1_len)) << "Read content correct (3)";
    EXPECT_EQ(0, strncmp(&buffer[str1_len], str1, str1_len)) << "Read content correct (4)";
    EXPECT_EQ('X', buffer[2 * str1_len]) << "Read didn't overwrite (5)";

    // release the implicit reference, causing the object to be released
    ba->release();
}

TEST(BufferArray, Overwriting)
{
    // create a new ref counted object with an implicit reference
    BufferArray * ba = new BufferArray();

    // write some data to the buffer
    char str1[] = "abcdefghij";
    size_t str1_len(strlen(str1));
    char str2[] = "ABCDEFGHIJ";
    char buffer[256];

    size_t len = ba->write(0, str1, str1_len);
    EXPECT_EQ(str1_len, len) << "Wrote length correct";
    EXPECT_EQ(str1_len, ba->size()) << "Recorded size correct";

    // again...
    len = ba->write(str1_len, str1, strlen(str1));
    EXPECT_EQ(str1_len, len) << "Wrote length correct";
    EXPECT_EQ((2 * str1_len), ba->size()) << "Recorded size correct";

    // reposition and overwrite
    len = ba->write(8, str2, 4);
    EXPECT_EQ(4, len) << "Overwrite length correct";

    // Leave position and read verifying content (stale really from seek() days)
    memset(buffer, 'X', sizeof(buffer));
    len = ba->read(12, buffer, 4);
    EXPECT_EQ(4, len) << "Read length correct";
    EXPECT_TRUE('c' == buffer[0] && 'd' == buffer[1]) << "Read content correct";
    EXPECT_TRUE('e' == buffer[2] && 'f' == buffer[3]) << "Read content correct.2";
    EXPECT_EQ('X', buffer[4]) << "Read didn't overwrite";

    // reposition and check
    len = ba->read(6, buffer, 8);
    EXPECT_EQ(8, len) << "Read length correct.2";
    EXPECT_TRUE('g' == buffer[0] && 'h' == buffer[1]) << "Read content correct.3";
    EXPECT_TRUE('A' == buffer[2] && 'B' == buffer[3]) << "Read content correct.4";
    EXPECT_TRUE('C' == buffer[4] && 'D' == buffer[5]) << "Read content correct.5";
    EXPECT_TRUE('c' == buffer[6] && 'd' == buffer[7]) << "Read content correct.6";
    EXPECT_EQ('X', buffer[8]) << "Read didn't overwrite.7";

    // release the implicit reference, causing the object to be released
    ba->release();
}

TEST(BufferArray, MultipleWritesSequentialReads)
{
    // create a new ref counted object with an implicit reference
    BufferArray * ba = new BufferArray();

    // write some data to the buffer
    char str1[] = "abcdefghij";
    size_t str1_len(strlen(str1));
    char buffer[256];

    size_t len = ba->write(0, str1, str1_len);
    EXPECT_EQ(str1_len, len) << "Wrote length correct";
    EXPECT_EQ(str1_len, ba->size()) << "Recorded size correct";

    // again...
    len = ba->write(str1_len, str1, str1_len);
    EXPECT_EQ(str1_len, len) << "Wrote length correct";
    EXPECT_EQ((2 * str1_len), ba->size()) << "Recorded size correct";

    // read some data back
    memset(buffer, 'X', sizeof(buffer));
    len = ba->read(8, buffer, 4);
    EXPECT_EQ(4, len) << "Read length correct";
    EXPECT_TRUE('i' == buffer[0] && 'j' == buffer[1]) << "Read content correct";
    EXPECT_TRUE('a' == buffer[2] && 'b' == buffer[3]) << "Read content correct.2";
    EXPECT_EQ('X', buffer[4]) << "Read didn't overwrite";

    // Read some more without repositioning
    memset(buffer, 'X', sizeof(buffer));
    len = ba->read(12, buffer, sizeof(buffer));
    EXPECT_EQ((str1_len - 2), len) << "Read length correct";
    EXPECT_EQ(0, strncmp(buffer, str1+2, str1_len-2)) << "Read content correct.3";
    EXPECT_EQ('X', buffer[str1_len-1]) << "Read didn't overwrite.2";

    // release the implicit reference, causing the object to be released
    ba->release();
}

TEST(BufferArray, OverwriteSpanningBlocksAndAppending)
{
    // create a new ref counted object with an implicit reference
    BufferArray * ba = new BufferArray();

    // write some data to the buffer
    char str1[] = "abcdefghij";
    size_t str1_len(strlen(str1));
    char str2[] = "ABCDEFGHIJKLMNOPQRST";
    size_t str2_len(strlen(str2));
    char buffer[256];

    size_t len = ba->write(0, str1, str1_len);
    EXPECT_EQ(str1_len, len) << "Wrote length correct";
    EXPECT_EQ(str1_len, ba->size()) << "Recorded size correct";

    // again...
    len = ba->write(str1_len, str1, strlen(str1));
    EXPECT_EQ(str1_len, len) << "Wrote length correct";
    EXPECT_EQ((2 * str1_len), ba->size()) << "Recorded size correct";

    // reposition and overwrite
    len = ba->write(8, str2, str2_len);
    EXPECT_EQ(str2_len, len) << "Overwrite length correct";

    // Leave position and read verifying content
    memset(buffer, 'X', sizeof(buffer));
    len = ba->read(8 + str2_len, buffer, 0);
    EXPECT_EQ(0, len) << "Read length correct";
    EXPECT_EQ('X', buffer[0]) << "Read didn't overwrite";

    // reposition and check
    len = ba->read(0, buffer, sizeof(buffer));
    EXPECT_EQ((str1_len + str2_len - 2), len) << "Read length correct.2";
    EXPECT_EQ(0, strncmp(buffer, str1, str1_len-2)) << "Read content correct";
    EXPECT_EQ(0, strncmp(buffer+str1_len-2, str2, str2_len)) << "Read content correct.2";
    EXPECT_EQ('X', buffer[str1_len + str2_len - 2]) << "Read didn't overwrite.2";

    // release the implicit reference, causing the object to be released
    ba->release();
}

TEST(BufferArray, OverwriteSpanningBlocksAndSequentialWrites)
{
    // create a new ref counted object with an implicit reference
    BufferArray * ba = new BufferArray();

    // write some data to the buffer
    char str1[] = "abcdefghij";
    size_t str1_len(strlen(str1));
    char str2[] = "ABCDEFGHIJKLMNOPQRST";
    size_t str2_len(strlen(str2));
    char buffer[256];

    // 2x str1
    size_t len = ba->write(0, str1, str1_len);
    len = ba->write(str1_len, str1, str1_len);

    // reposition and overwrite
    len = ba->write(6, str2, 2);
    EXPECT_EQ(2, len) << "Overwrite length correct";

    len = ba->write(8, str2, 2);
    EXPECT_EQ(2, len) << "Overwrite length correct.2";

    len = ba->write(10, str2, 2);
    EXPECT_EQ(2, len) << "Overwrite length correct.3";

    // append some data
    len = ba->append(str2, str2_len);
    EXPECT_EQ(str2_len, len) << "Append length correct";

    // append some more
    void * out_buf(ba->appendBufferAlloc(str1_len));
    memcpy(out_buf, str1, str1_len);

    // And some final writes
    len = ba->write(3 * str1_len + str2_len, str2, 2);
    EXPECT_EQ(2, len) << "Write length correct.2";

    // Check contents
    memset(buffer, 'X', sizeof(buffer));
    len = ba->read(0, buffer, sizeof(buffer));
    EXPECT_EQ((3 * str1_len + str2_len + 2), len) << "Final buffer length correct";
    EXPECT_EQ(0, strncmp(buffer, str1, 6)) << "Read content correct";
    EXPECT_EQ(0, strncmp(buffer + 6, str2, 2)) << "Read content correct.2";
    EXPECT_EQ(0, strncmp(buffer + 8, str2, 2)) << "Read content correct.3";
    EXPECT_EQ(0, strncmp(buffer + 10, str2, 2)) << "Read content correct.4";
    EXPECT_EQ(0, strncmp(buffer + str1_len + 2, str1 + 2, str1_len - 2)) << "Read content correct.5";
    EXPECT_EQ(0, strncmp(buffer + str1_len + str1_len, str2, str2_len)) << "Read content correct.6";
    EXPECT_EQ(0, strncmp(buffer + str1_len + str1_len + str2_len, str1, str1_len)) << "Read content correct.7";
    EXPECT_EQ(0, strncmp(buffer + str1_len + str1_len + str2_len + str1_len, str2, 2)) << "Read content correct.8";
    EXPECT_EQ('X', buffer[str1_len + str1_len + str2_len + str1_len + 2]) << "Read didn't overwrite";

    // release the implicit reference, causing the object to be released
    ba->release();
}

TEST(BufferArray, ZeroLengthAppendBufferAlloc)
{
    // create a new ref counted object with an implicit reference
    BufferArray * ba = new BufferArray();

    // write some data to the buffer
    char str1[] = "abcdefghij";
    size_t str1_len(strlen(str1));
    char str2[] = "ABCDEFGHIJKLMNOPQRST";
    size_t str2_len(strlen(str2));
    char buffer[256];

    // 2x str1
    size_t len = ba->write(0, str1, str1_len);
    len = ba->write(str1_len, str1, str1_len);

    // zero-length allocate (we allow this with a valid pointer returned)
    void * out_buf(ba->appendBufferAlloc(0));
    EXPECT_NE(nullptr, out_buf) << "Buffer from zero-length appendBufferAlloc non-NULL";

    // Do it again
    void * out_buf2(ba->appendBufferAlloc(0));
    EXPECT_NE(nullptr, out_buf2) << "Buffer from zero-length appendBufferAlloc non-NULL.2";
    EXPECT_NE(out_buf, out_buf2) << "Two zero-length appendBufferAlloc buffers distinct";

    // And some final writes
    len = ba->write(2 * str1_len, str2, str2_len);

    // Check contents
    memset(buffer, 'X', sizeof(buffer));
    len = ba->read(0, buffer, sizeof(buffer));
    EXPECT_EQ((2 * str1_len + str2_len), len) << "Final buffer length correct";
    EXPECT_EQ(0, strncmp(buffer, str1, str1_len)) << "Read content correct.1";
    EXPECT_EQ(0, strncmp(buffer + str1_len, str1, str1_len)) << "Read content correct.2";
    EXPECT_EQ(0, strncmp(buffer + str1_len + str1_len, str2, str2_len)) << "Read content correct.3";
    EXPECT_EQ('X', buffer[str1_len + str1_len + str2_len]) << "Read didn't overwrite";

    // release the implicit reference, causing the object to be released
    ba->release();
}
