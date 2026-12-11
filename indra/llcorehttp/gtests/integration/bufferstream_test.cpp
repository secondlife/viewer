/**
 * @file bufferstream_test.cpp
 * @brief unit tests for the LLCore::BufferArrayStreamBuf/BufferArrayStream classes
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

#include "bufferstream.h"

#include <cstring>
#include <iostream>

#include "llsd.h"
#include "llsdserialize.h"


using namespace LLCore;


namespace
{

typedef BufferArrayStreamBuf::traits_type tst_traits_t;

} // namespace


TEST(BufferStream, BufferArrayStreamBufConstructionWithNullBufferArray)
{
    // create a new ref counted object with an implicit reference
    BufferArrayStreamBuf * bsb = new BufferArrayStreamBuf(NULL);

    // Not much will work with a NULL
    EXPECT_EQ(tst_traits_t::eof(), bsb->underflow()) << "underflow() on NULL fails";
    EXPECT_EQ(tst_traits_t::eof(), bsb->uflow()) << "uflow() on NULL fails";
    EXPECT_EQ(tst_traits_t::eof(), bsb->pbackfail('c')) << "pbackfail() on NULL fails";
    EXPECT_EQ(bsb->showmanyc(), -1) << "showmanyc() on NULL fails";
    EXPECT_EQ(tst_traits_t::eof(), bsb->overflow('c')) << "overflow() on NULL fails";
    EXPECT_EQ(bsb->xsputn("blah", 4), 0) << "xsputn() on NULL fails";
    EXPECT_TRUE(bsb->seekoff(0, std::ios_base::beg, std::ios_base::in) == std::streampos(-1)) << "seekoff() on NULL fails";

    // release the implicit reference, causing the object to be released
    delete bsb;
    bsb = NULL;
}


TEST(BufferStream, BufferArrayStreamConstructionWithNullBufferArray)
{
    // create a new ref counted object with an implicit reference
    BufferArrayStream * bas = new BufferArrayStream(NULL);

    // Not much will work with a NULL here
    EXPECT_FALSE(bas->eof()) << "eof() is false on NULL";
    EXPECT_FALSE(bas->fail()) << "fail() is false on NULL";
    EXPECT_TRUE(bas->good()) << "good() on NULL";

    // release the implicit reference, causing the object to be released
    delete bas;
    bas = NULL;
}


TEST(BufferStream, BufferArrayStreamBufConstructionWithEmptyBufferArray)
{
    // create a new ref counted BufferArray with implicit reference
    BufferArray * ba = new BufferArray;
    BufferArrayStreamBuf * bsb = new BufferArrayStreamBuf(ba);

    // I can release my ref on the BA
    ba->release();
    ba = NULL;

    // release the implicit reference, causing the object to be released
    delete bsb;
    bsb = NULL;
}


TEST(BufferStream, BufferArrayStreamConstructionWithEmptyBufferArray)
{
    // create a new ref counted BufferArray with implicit reference
    BufferArray * ba = new BufferArray;

    {
        // create a new ref counted object with an implicit reference
        BufferArrayStream bas(ba);
    }

    // release the implicit reference, causing the object to be released
    ba->release();
    ba = NULL;
}


TEST(BufferStream, BufferArrayStreamBufConstructionWithRealBufferArray)
{
    // create a new ref counted BufferArray with implicit reference
    BufferArray * ba = new BufferArray;
    const char * content("This is a string.  A fragment.");
    const size_t c_len(strlen(content));
    ba->append(content, c_len);

    // Creat an adapter for the BufferArray
    BufferArrayStreamBuf * bsb = new BufferArrayStreamBuf(ba);

    // I can release my ref on the BA
    ba->release();
    ba = NULL;

    // Various static state
    EXPECT_EQ(bsb->underflow(), 'T') << "underflow() returns 'T'";
    EXPECT_EQ(bsb->underflow(), 'T') << "underflow() returns 'T' again";
    EXPECT_EQ(bsb->uflow(), 'T') << "uflow() returns 'T'";
    EXPECT_EQ(bsb->uflow(), 'h') << "uflow() returns 'h'";
    EXPECT_EQ(tst_traits_t::eof(), bsb->pbackfail('i')) << "pbackfail('i') fails";
    EXPECT_EQ(tst_traits_t::eof(), bsb->pbackfail('T')) << "pbackfail('T') fails";
    EXPECT_EQ(bsb->pbackfail('h'), 'h') << "pbackfail('h') succeeds";
    EXPECT_TRUE(bsb->showmanyc() == (c_len - 1)) << "showmanyc() is everything but the 'T'";
    EXPECT_EQ(bsb->overflow('c'), 'c') << "overflow() appends";
    EXPECT_TRUE(bsb->showmanyc() == (c_len - 1 + 1)) << "showmanyc() reflects append";
    EXPECT_EQ(bsb->xsputn("bla!", 4), 4) << "xsputn() appends some more";
    EXPECT_TRUE(bsb->showmanyc() == (c_len - 1 + 5)) << "showmanyc() reflects 2nd append";
    EXPECT_TRUE(bsb->seekoff(0, std::ios_base::beg, std::ios_base::in) == std::streampos(0)) << "seekoff() succeeds";
    EXPECT_TRUE(bsb->seekoff(4, std::ios_base::cur, std::ios_base::in) == std::streampos(4)) << "seekoff() succeeds 2";
    EXPECT_TRUE(bsb->showmanyc() == (c_len + 5 - 4)) << "showmanyc() picks up seekoff";
    EXPECT_TRUE(bsb->seekoff(0, std::ios_base::end, std::ios_base::in) == std::streampos(c_len + 4)) << "seekoff() succeeds 3";
    EXPECT_EQ(tst_traits_t::eof(), bsb->pbackfail('!')) << "pbackfail('!') succeeds";

    // release the implicit reference, causing the object to be released
    delete bsb;
    bsb = NULL;
}


TEST(BufferStream, BufferArrayStreamConstructionWithRealBufferArray)
{
    // create a new ref counted BufferArray with implicit reference
    BufferArray * ba = new BufferArray;
    //const char * content("This is a string.  A fragment.");
    //const size_t c_len(strlen(content));
    //ba->append(content, strlen(content));

    {
        // Creat an adapter for the BufferArray
        BufferArrayStream bas(ba);

        // Basic operations
        bas << "Hello" << 27 << ".";
        EXPECT_EQ(ba->size(), 8) << "BA length 8";

        std::string str;
        bas >> str;
        EXPECT_EQ(str, "Hello27.") << "reads correctly";
    }

    // release the implicit reference, causing the object to be released
    ba->release();
    ba = NULL;
}


TEST(BufferStream, BufferArrayStreamWithLLSDSerialization)
{
    // create a new ref counted BufferArray with implicit reference
    BufferArray * ba = new BufferArray;

    {
        // Creat an adapter for the BufferArray
        BufferArrayStream bas(ba);

        // LLSD
        LLSD llsd = LLSD::emptyMap();

        llsd["int"] = LLSD::Integer(3);
        llsd["float"] = LLSD::Real(923289.28992);
        llsd["string"] = LLSD::String("aksjdl;ajsdgfjgfal;sdgjakl;sdfjkl;ajsdfkl;ajsdfkl;jaskl;dfj");

        LLSD llsd_map = LLSD::emptyMap();
        llsd_map["int"] = LLSD::Integer(-2889);
        llsd_map["float"] = LLSD::Real(2.37829e32);
        llsd_map["string"] = LLSD::String("OHIGODHSPDGHOSDHGOPSHDGP");

        llsd["map"] = llsd_map;

        // Serialize it
        LLSDSerialize::toXML(llsd, bas);

        std::string str;
        bas >> str;
        // std::cout << "SERIALIZED LLSD:  " << str << std::endl;
        EXPECT_GT(str.size(), 60) << "Extracted string has reasonable length";
    }

    // release the implicit reference, causing the object to be released
    ba->release();
    ba = NULL;
}
