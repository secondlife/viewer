/**
 * @file lldatapacker_test.cpp
 * @author Adroit
 * @date 2007-02
 * @brief LLDataPacker test cases.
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

#include "lldatapacker.h"
#include "v4color.h"
#include "v4coloru.h"
#include "v2math.h"
#include "v3math.h"
#include "v4math.h"
#include "llsdserialize.h"

#include <cstring>
#include <sstream>

#define TEST_FILE_NAME  "datapacker_test.txt"

namespace
{

// Removes TEST_FILE_NAME when the test ends, pass or fail.
struct TestFileRemover
{
    ~TestFileRemover()
    {
        LLFile::remove(TEST_FILE_NAME);
    }
};

} // namespace

//*********LLDataPackerBinaryBuffer
TEST(LLDataPackerBinaryBuffer, PackFixed)
{
    U8 packbuf[128];
    F32 f_val1 = 44.44f, f_unpkval1;
    F32 f_val2 = 12344.443232f, f_unpkval2;
    F32 f_val3 = 44.4456789f, f_unpkval3;
    LLDataPackerBinaryBuffer lldp(packbuf,128);
    lldp.packFixed( f_val1, "linden_lab", FALSE, 8, 8);
    lldp.packFixed( f_val2, "linden_lab", FALSE, 14, 16);
    lldp.packFixed( f_val3, "linden_lab", FALSE, 8, 23);

    LLDataPackerBinaryBuffer lldp1(packbuf, lldp.getCurrentSize());
    lldp1.unpackFixed(f_unpkval1, "linden_lab", FALSE, 8, 8);
    lldp1.unpackFixed(f_unpkval2, "linden_lab", FALSE, 14, 16);
    lldp1.unpackFixed(f_unpkval3, "linden_lab", FALSE, 8, 23);
    EXPECT_APPROX_FRACTION(f_val1, f_unpkval1, 8) << "LLDataPackerBinaryBuffer::packFixed 8 failed";
    EXPECT_APPROX_FRACTION(f_val2, f_unpkval2, 16) << "LLDataPackerBinaryBuffer::packFixed 16 failed";
    EXPECT_APPROX_FRACTION(f_val3, f_unpkval3, 31) << "LLDataPackerBinaryBuffer::packFixed 23 failed";
}

TEST(LLDataPackerBinaryBuffer, PackUnpackAllTypes)
{
    U8 packbuf[1024];

    char str[] = "SecondLife is virtual World\0";
    char strBinary[] = "SecondLife is virtual World";
    char strBinaryFixed[] = "Fixed Data";
    S32 sizeBinaryFixed = sizeof(strBinaryFixed);
    U8 valU8 = 'C';
    U16 valU16 = 0xFFFF;
    U32 valU32 = 0xFFFFFFFF;
    S32 valS32 = -94967295;
    F32 valF32 = 4354355.44f ;
    LLColor4 llcol4(3.3f, 0, 4.4f, 5.5f);
    LLColor4U llcol4u(3, 128, 24, 33);
    LLVector2 llvec2(333.33f, 444.44f);
    LLVector3 llvec3(333.33f, 444.44f, 555.55f);
    LLVector4 llvec4(333.33f, 444.44f, 555.55f, 666.66f);
    LLUUID uuid;

    std::string unpkstr;
    char unpkstrBinary[256];
    char unpkstrBinaryFixed[256];
    S32 unpksizeBinary;
    U8 unpkvalU8;
    U16 unpkvalU16;
    U32 unpkvalU32;
    S32 unpkvalS32;
    F32 unpkvalF32;
    LLColor4 unpkllcol4;
    LLColor4U unpkllcol4u;
    LLVector2 unpkllvec2;
    LLVector3 unpkllvec3;
    LLVector4 unpkllvec4;
    LLUUID unpkuuid;

    LLDataPackerBinaryBuffer lldp(packbuf,1024);
    lldp.packString(str , "linden_lab_str");
    lldp.packBinaryData((U8*)strBinary, sizeof(strBinary), "linden_lab_bd");
    lldp.packBinaryDataFixed((U8*)strBinaryFixed, sizeBinaryFixed, "linden_lab_bdf");
    lldp.packU8(valU8,"linden_lab_u8");
    lldp.packU16(valU16,"linden_lab_u16");
    lldp.packU32(valU32, "linden_lab_u32");
    lldp.packS32(valS32, "linden_lab_s32");
    lldp.packF32(valF32, "linden_lab_f32");
    lldp.packColor4(llcol4, "linden_lab_col4");
    lldp.packColor4U(llcol4u, "linden_lab_col4u");
    lldp.packVector2(llvec2, "linden_lab_vec2");
    lldp.packVector3(llvec3, "linden_lab_vec3");
    lldp.packVector4(llvec4, "linden_lab_vec4");
    uuid.generate();
    lldp.packUUID(uuid, "linden_lab_uuid");

    S32 cur_size = lldp.getCurrentSize();

    LLDataPackerBinaryBuffer lldp1(packbuf, cur_size);
    lldp1.unpackString(unpkstr , "linden_lab_str");
    lldp1.unpackBinaryData((U8*)unpkstrBinary, 256, unpksizeBinary, "linden_lab_bd");
    lldp1.unpackBinaryDataFixed((U8*)unpkstrBinaryFixed, sizeBinaryFixed, "linden_lab_bdf");
    lldp1.unpackU8(unpkvalU8,"linden_lab_u8");
    lldp1.unpackU16(unpkvalU16,"linden_lab_u16");
    lldp1.unpackU32(unpkvalU32, "linden_lab_u32");
    lldp1.unpackS32(unpkvalS32, "linden_lab_s32");
    lldp1.unpackF32(unpkvalF32, "linden_lab_f32");
    lldp1.unpackColor4(unpkllcol4, "linden_lab_col4");
    lldp1.unpackColor4U(unpkllcol4u, "linden_lab_col4u");
    lldp1.unpackVector2(unpkllvec2, "linden_lab_vec2");
    lldp1.unpackVector3(unpkllvec3, "linden_lab_vec3");
    lldp1.unpackVector4(unpkllvec4, "linden_lab_vec4");
    lldp1.unpackUUID(unpkuuid, "linden_lab_uuid");

    EXPECT_STREQ(str, unpkstr.c_str()) << "LLDataPackerBinaryBuffer::packString failed";
    EXPECT_STREQ(strBinary, unpkstrBinary) << "LLDataPackerBinaryBuffer::packBinaryData failed";
    EXPECT_STREQ(strBinaryFixed, unpkstrBinaryFixed) << "LLDataPackerBinaryBuffer::packBinaryDataFixed failed";
    EXPECT_EQ(valU8, unpkvalU8) << "LLDataPackerBinaryBuffer::packU8 failed";
    EXPECT_EQ(valU16, unpkvalU16) << "LLDataPackerBinaryBuffer::packU16 failed";
    EXPECT_EQ(valU32, unpkvalU32) << "LLDataPackerBinaryBuffer::packU32 failed";
    EXPECT_EQ(valS32, unpkvalS32) << "LLDataPackerBinaryBuffer::packS32 failed";
    EXPECT_TRUE(is_approx_equal(valF32, unpkvalF32)) << "LLDataPackerBinaryBuffer::packF32 failed";
    EXPECT_EQ(llcol4, unpkllcol4) << "LLDataPackerBinaryBuffer::packColor4 failed";
    EXPECT_EQ(llcol4u, unpkllcol4u) << "LLDataPackerBinaryBuffer::packColor4U failed";
    EXPECT_EQ(llvec2, unpkllvec2) << "LLDataPackerBinaryBuffer::packVector2 failed";
    EXPECT_EQ(llvec3, unpkllvec3) << "LLDataPackerBinaryBuffer::packVector3 failed";
    EXPECT_EQ(llvec4, unpkllvec4) << "LLDataPackerBinaryBuffer::packVector4 failed";
    EXPECT_EQ(uuid, unpkuuid) << "LLDataPackerBinaryBuffer::packUUID failed";
}

TEST(LLDataPackerBinaryBuffer, CurrentSizeBufferSizeAndReset)
{
    U8 packbuf[128];
    char str[] = "SecondLife is virtual World";
    S32 strSize = sizeof(str); // include '\0'
    LLDataPackerBinaryBuffer lldp(packbuf, 128);
    lldp.packString(str , "linden_lab");

    EXPECT_EQ(strSize, lldp.getCurrentSize()) << "LLDataPackerBinaryBuffer: current size is wrong";
    EXPECT_EQ(128, lldp.getBufferSize()) << "LLDataPackerBinaryBuffer: buffer size is wrong";

    lldp.reset();
    EXPECT_EQ(0, lldp.getCurrentSize()) << "LLDataPackerBinaryBuffer::reset failed";
}

TEST(LLDataPackerBinaryBuffer, FreeBuffer)
{
    U8* packbuf = new U8[128];
    char str[] = "SecondLife is virtual World";
    LLDataPackerBinaryBuffer lldp(packbuf, 128);
    lldp.packString(str , "linden_lab");
    lldp.freeBuffer();
    EXPECT_EQ(0, lldp.getBufferSize()) << "LLDataPackerBinaryBuffer.freeBuffer failed";

}

TEST(LLDataPackerBinaryBuffer, AssignBuffer)
{
    U8* buf = new U8[]("SecondLife is virtual World");
    S32 size = sizeof(buf);
    LLDataPackerBinaryBuffer lldp(buf, size);
    U8* new_buf = new U8[]("Its Amazing");
    size = sizeof(new_buf)-1;
    lldp.assignBuffer(new_buf, size);
    EXPECT_TRUE(((lldp.getBufferSize() == size) && (0 == lldp.getCurrentSize()))) << "LLDataPackerBinaryBuffer::assignBuffer failed";
}

TEST(LLDataPackerBinaryBuffer, AssignmentOperator)
{
    U8 packbuf[128];
    char str[] = "SecondLife is virtual World";
    LLDataPackerBinaryBuffer lldp(packbuf, 128);
    lldp.packString(str , "linden_lab");
    U8 new_buffer[128];
    std::string unpkbuf;
    LLDataPackerBinaryBuffer lldp1(new_buffer,128);
    lldp1 = lldp;
    lldp1.unpackString(unpkbuf, "linden_lab");
    EXPECT_EQ(lldp1.getBufferSize(), lldp.getBufferSize()) << "1. LLDataPackerBinaryBuffer::operator= failed";
    EXPECT_EQ(str, unpkbuf) << "2.LLDataPackerBinaryBuffer::operator= failed";
}

//*********LLDataPackerAsciiBuffer

TEST(LLDataPackerAsciiBuffer, PackFixed)
{
    char packbuf[128];
    F32 f_val = 44.44f, f_unpkval;
    LLDataPackerAsciiBuffer lldp(packbuf,128);
    lldp.packFixed( f_val, "linden_lab", FALSE, 8, 8);

    LLDataPackerAsciiBuffer lldp1(packbuf, lldp.getCurrentSize());
    lldp1.unpackFixed(f_unpkval, "linden_lab", FALSE, 8, 8);
    EXPECT_APPROX_FRACTION(f_val, f_unpkval, 8) << "LLDataPackerAsciiBuffer::packFixed failed";
}

TEST(LLDataPackerAsciiBuffer, PackUnpackAllTypes)
{
    char packbuf[1024];

    char str[] = "SecondLife is virtual World\0";
    char strBinary[] = "SecondLife is virtual World";
    char strBinaryFixed[] = "Fixed Data";
    S32 sizeBinaryFixed = sizeof(strBinaryFixed);
    U8 valU8 = 'C';
    U16 valU16 = 0xFFFF;
    U32 valU32 = 0xFFFFFFFF;
    S32 valS32 = -94967295;
    F32 valF32 = 4354355.44f ;
    LLColor4 llcol4(3.3f, 0, 4.4f, 5.5f);
    LLColor4U llcol4u(3, 128, 24, 33);
    LLVector2 llvec2(333.33f, 444.44f);
    LLVector3 llvec3(333.33f, 444.44f, 555.55f);
    LLVector4 llvec4(4354355.44f, 444.44f, 555.55f, 666.66f);
    LLUUID uuid;

    std::string unpkstr;
    char unpkstrBinary[256];
    char unpkstrBinaryFixed[256];
    S32 unpksizeBinary;
    U8 unpkvalU8;
    U16 unpkvalU16;
    U32 unpkvalU32;
    S32 unpkvalS32;
    F32 unpkvalF32;
    LLColor4 unpkllcol4;
    LLColor4U unpkllcol4u;
    LLVector2 unpkllvec2;
    LLVector3 unpkllvec3;
    LLVector4 unpkllvec4;
    LLUUID unpkuuid;

    LLDataPackerAsciiBuffer lldp(packbuf,1024);
    lldp.packString(str , "linden_lab_str");
    lldp.packBinaryData((U8*)strBinary, sizeof(strBinary), "linden_lab_bd");
    lldp.packBinaryDataFixed((U8*)strBinaryFixed, sizeBinaryFixed, "linden_lab_bdf");
    lldp.packU8(valU8,"linden_lab_u8");
    lldp.packU16(valU16,"linden_lab_u16");
    lldp.packU32(valU32, "linden_lab_u32");
    lldp.packS32(valS32, "linden_lab_s32");
    lldp.packF32(valF32, "linden_lab_f32");
    lldp.packColor4(llcol4, "linden_lab_col4");
    lldp.packColor4U(llcol4u, "linden_lab_col4u");
    lldp.packVector2(llvec2, "linden_lab_vec2");
    lldp.packVector3(llvec3, "linden_lab_vec3");
    lldp.packVector4(llvec4, "linden_lab_vec4");
    uuid.generate();
    lldp.packUUID(uuid, "linden_lab_uuid");

    S32 cur_size = lldp.getCurrentSize();

    LLDataPackerAsciiBuffer lldp1(packbuf, cur_size);
    lldp1.unpackString(unpkstr , "linden_lab_str");
    lldp1.unpackBinaryData((U8*)unpkstrBinary, 256, unpksizeBinary, "linden_lab_bd");
    lldp1.unpackBinaryDataFixed((U8*)unpkstrBinaryFixed, sizeBinaryFixed, "linden_lab_bdf");
    lldp1.unpackU8(unpkvalU8,"linden_lab_u8");
    lldp1.unpackU16(unpkvalU16,"linden_lab_u16");
    lldp1.unpackU32(unpkvalU32, "linden_lab_u32");
    lldp1.unpackS32(unpkvalS32, "linden_lab_s32");
    lldp1.unpackF32(unpkvalF32, "linden_lab_f32");
    lldp1.unpackColor4(unpkllcol4, "linden_lab_col4");
    lldp1.unpackColor4U(unpkllcol4u, "linden_lab_col4u");
    lldp1.unpackVector2(unpkllvec2, "linden_lab_vec2");
    lldp1.unpackVector3(unpkllvec3, "linden_lab_vec3");
    lldp1.unpackVector4(unpkllvec4, "linden_lab_vec4");
    lldp1.unpackUUID(unpkuuid, "linden_lab_uuid");

    EXPECT_STREQ(str, unpkstr.c_str()) << "LLDataPackerAsciiBuffer::packString failed";
    EXPECT_STREQ(strBinary, unpkstrBinary) << "LLDataPackerAsciiBuffer::packBinaryData failed";
    EXPECT_STREQ(strBinaryFixed, unpkstrBinaryFixed) << "LLDataPackerAsciiBuffer::packBinaryDataFixed failed";
    EXPECT_EQ(valU8, unpkvalU8) << "LLDataPackerAsciiBuffer::packU8 failed";
    EXPECT_EQ(valU16, unpkvalU16) << "LLDataPackerAsciiBuffer::packU16 failed";
    EXPECT_EQ(valU32, unpkvalU32) << "LLDataPackerAsciiBuffer::packU32 failed";
    EXPECT_EQ(valS32, unpkvalS32) << "LLDataPackerAsciiBuffer::packS32 failed";
    EXPECT_TRUE(is_approx_equal(valF32, unpkvalF32)) << "LLDataPackerAsciiBuffer::packF32 failed";
    EXPECT_EQ(llcol4, unpkllcol4) << "LLDataPackerAsciiBuffer::packColor4 failed";
    EXPECT_EQ(llcol4u, unpkllcol4u) << "LLDataPackerAsciiBuffer::packColor4U failed";
    EXPECT_EQ(llvec2, unpkllvec2) << "LLDataPackerAsciiBuffer::packVector2 failed";
    EXPECT_EQ(llvec3, unpkllvec3) << "LLDataPackerAsciiBuffer::packVector3 failed";
    EXPECT_EQ(llvec4, unpkllvec4) << "LLDataPackerAsciiBuffer::packVector4 failed";
    EXPECT_EQ(uuid, unpkuuid) << "LLDataPackerAsciiBuffer::packUUID failed";
}

TEST(LLDataPackerAsciiBuffer, FreeBuffer)
{
    char* packbuf = new char[128];
    char str[] = "SecondLife is virtual World";
    LLDataPackerAsciiBuffer lldp(packbuf, 128);
    lldp.packString(str , "linden_lab");
    lldp.freeBuffer();
    EXPECT_EQ(0, lldp.getBufferSize()) << "LLDataPackerAsciiBuffer::freeBuffer failed";
}

TEST(LLDataPackerAsciiBuffer, AssignBuffer)
{
    char buf[] = "SecondLife is virtual World";
    S32 size = sizeof(buf);
    LLDataPackerAsciiBuffer lldp(buf, size);
    char new_buf[] = "Its Amazing";
    size = sizeof(new_buf);
    lldp.assignBuffer(new_buf, size);
    EXPECT_TRUE(((lldp.getBufferSize() == size) && (1 == lldp.getCurrentSize()))) << "LLDataPackerAsciiBuffer::assignBuffer failed";
}

//*********LLDataPackerAsciiFile

TEST(LLDataPackerAsciiFile, PackFixedFile)
{
    TestFileRemover remove_test_file;

    F32 f_val = 44.44f, f_unpkval;

    LLFILE* fp = LLFile::fopen(TEST_FILE_NAME, LLFILE_MODE("w+"));
    if(!fp)
    {
        LL_ERRS() << "File couldnt be open" << LL_ENDL;
        return;
    }

    LLDataPackerAsciiFile lldp(fp,2);
    lldp.packFixed( f_val, "linden_lab", FALSE, 8, 8);

    fflush(fp);
    fseek(fp,0,SEEK_SET);
    LLDataPackerAsciiFile lldp1(fp,2);

    lldp1.unpackFixed(f_unpkval, "linden_lab", FALSE, 8, 8);
    fclose(fp);

    EXPECT_APPROX_FRACTION(f_val, f_unpkval, 8) << "LLDataPackerAsciiFile::packFixed failed";
}

TEST(LLDataPackerAsciiFile, PackUnpackAllTypesFile)
{
    TestFileRemover remove_test_file;

    char str[] = "SecondLife is virtual World\0";
    char strBinary[] = "SecondLife is virtual World";
    char strBinaryFixed[] = "Fixed Data";
    S32 sizeBinaryFixed = sizeof(strBinaryFixed);
    U8 valU8 = 'C';
    U16 valU16 = 0xFFFF;
    U32 valU32 = 0xFFFFFFFF;
    S32 valS32 = -94967295;
    F32 valF32 = 4354355.44f ;
    LLColor4 llcol4(3.3f, 0, 4.4f, 5.5f);
    LLColor4U llcol4u(3, 128, 24, 33);
    LLVector2 llvec2(333.33f, 444.44f);
    LLVector3 llvec3(333.33f, 444.44f, 555.55f);
    LLVector4 llvec4(333.33f, 444.44f, 555.55f, 666.66f);
    LLUUID uuid;

    std::string unpkstr;
    char unpkstrBinary[256];
    char unpkstrBinaryFixed[256];
    S32 unpksizeBinary;
    U8 unpkvalU8;
    U16 unpkvalU16;
    U32 unpkvalU32;
    S32 unpkvalS32;
    F32 unpkvalF32;
    LLColor4 unpkllcol4;
    LLColor4U unpkllcol4u;
    LLVector2 unpkllvec2;
    LLVector3 unpkllvec3;
    LLVector4 unpkllvec4;
    LLUUID unpkuuid;

    LLFILE* fp = LLFile::fopen(TEST_FILE_NAME, LLFILE_MODE("w+"));
    if(!fp)
    {
        LL_ERRS() << "File couldnt be open" << LL_ENDL;
        return;
    }

    LLDataPackerAsciiFile lldp(fp,2);

    lldp.packString(str , "linden_lab_str");
    lldp.packBinaryData((U8*)strBinary, sizeof(strBinary), "linden_lab_bd");
    lldp.packBinaryDataFixed((U8*)strBinaryFixed, sizeBinaryFixed, "linden_lab_bdf");
    lldp.packU8(valU8,"linden_lab_u8");
    lldp.packU16(valU16,"linden_lab_u16");
    lldp.packU32(valU32, "linden_lab_u32");
    lldp.packS32(valS32, "linden_lab_s32");
    lldp.packF32(valF32, "linden_lab_f32");
    lldp.packColor4(llcol4, "linden_lab_col4");
    lldp.packColor4U(llcol4u, "linden_lab_col4u");
    lldp.packVector2(llvec2, "linden_lab_vec2");
    lldp.packVector3(llvec3, "linden_lab_vec3");
    lldp.packVector4(llvec4, "linden_lab_vec4");
    uuid.generate();
    lldp.packUUID(uuid, "linden_lab_uuid");

    fflush(fp);
    fseek(fp,0,SEEK_SET);
    LLDataPackerAsciiFile lldp1(fp,2);

    lldp1.unpackString(unpkstr , "linden_lab_str");
    lldp1.unpackBinaryData((U8*)unpkstrBinary, 256, unpksizeBinary, "linden_lab_bd");
    lldp1.unpackBinaryDataFixed((U8*)unpkstrBinaryFixed, sizeBinaryFixed, "linden_lab_bdf");
    lldp1.unpackU8(unpkvalU8,"linden_lab_u8");
    lldp1.unpackU16(unpkvalU16,"linden_lab_u16");
    lldp1.unpackU32(unpkvalU32, "linden_lab_u32");
    lldp1.unpackS32(unpkvalS32, "linden_lab_s32");
    lldp1.unpackF32(unpkvalF32, "linden_lab_f32");
    lldp1.unpackColor4(unpkllcol4, "linden_lab_col4");
    lldp1.unpackColor4U(unpkllcol4u, "linden_lab_col4u");
    lldp1.unpackVector2(unpkllvec2, "linden_lab_vec2");
    lldp1.unpackVector3(unpkllvec3, "linden_lab_vec3");
    lldp1.unpackVector4(unpkllvec4, "linden_lab_vec4");
    lldp1.unpackUUID(unpkuuid, "linden_lab_uuid");

    fclose(fp);

    EXPECT_STREQ(str, unpkstr.c_str()) << "LLDataPackerAsciiFile::packString failed";
    EXPECT_STREQ(strBinary, unpkstrBinary) << "LLDataPackerAsciiFile::packBinaryData failed";
    EXPECT_STREQ(strBinaryFixed, unpkstrBinaryFixed) << "LLDataPackerAsciiFile::packBinaryDataFixed failed";
    EXPECT_EQ(valU8, unpkvalU8) << "LLDataPackerAsciiFile::packU8 failed";
    EXPECT_EQ(valU16, unpkvalU16) << "LLDataPackerAsciiFile::packU16 failed";
    EXPECT_EQ(valU32, unpkvalU32) << "LLDataPackerAsciiFile::packU32 failed";
    EXPECT_EQ(valS32, unpkvalS32) << "LLDataPackerAsciiFile::packS32 failed";
    EXPECT_TRUE(is_approx_equal(valF32, unpkvalF32)) << "LLDataPackerAsciiFile::packF32 failed";
    EXPECT_EQ(llcol4, unpkllcol4) << "LLDataPackerAsciiFile::packColor4 failed";
    EXPECT_EQ(llcol4u, unpkllcol4u) << "LLDataPackerAsciiFile::packColor4U failed";
    EXPECT_EQ(llvec2, unpkllvec2) << "LLDataPackerAsciiFile::packVector2 failed";
    EXPECT_EQ(llvec3, unpkllvec3) << "LLDataPackerAsciiFile::packVector3 failed";
    EXPECT_EQ(llvec4, unpkllvec4) << "LLDataPackerAsciiFile::packVector4 failed";
    EXPECT_EQ(uuid, unpkuuid) << "LLDataPackerAsciiFile::packUUID failed";
}

TEST(LLDataPackerAsciiFile, PackFixedStream)
{
    F32 f_val = 44.44f, f_unpkval;

    std::ostringstream ostr;
    LLDataPackerAsciiFile lldp(ostr,2);
    lldp.packFixed( f_val, "linden_lab", FALSE, 8, 8);

    std::istringstream istr(ostr.str());
    LLDataPackerAsciiFile lldp1(istr,2);

    lldp1.unpackFixed(f_unpkval, "linden_lab", FALSE, 8, 8);

    EXPECT_APPROX_FRACTION(f_val, f_unpkval, 8) << "LLDataPackerAsciiFile::packFixed (iostring) failed";
}

TEST(LLDataPackerAsciiFile, PackUnpackAllTypesStream)
{
    char str[] = "SecondLife is virtual World\0";
    char strBinary[] = "SecondLife is virtual World";
    char strBinaryFixed[] = "Fixed Data";
    S32 sizeBinaryFixed = sizeof(strBinaryFixed);
    U8 valU8 = 'C';
    U16 valU16 = 0xFFFF;
    U32 valU32 = 0xFFFFFFFF;
    S32 valS32 = -94967295;
    F32 valF32 = 4354355.44f ;
    LLColor4 llcol4(3.3f, 0, 4.4f, 5.5f);
    LLColor4U llcol4u(3, 128, 24, 33);
    LLVector2 llvec2(3333333.33f, 444.333344f);
    LLVector3 llvec3(3323233.33f, 444.4324f, 555.553232f);
    LLVector4 llvec4(333.33233f, 444.4323234f, 55323225.55f, 6323236.66f);
    LLUUID uuid;

    std::string unpkstr;
    char unpkstrBinary[256];
    char unpkstrBinaryFixed[256];
    S32 unpksizeBinary;
    U8 unpkvalU8;
    U16 unpkvalU16;
    U32 unpkvalU32;
    S32 unpkvalS32;
    F32 unpkvalF32;
    LLColor4 unpkllcol4;
    LLColor4U unpkllcol4u;
    LLVector2 unpkllvec2;
    LLVector3 unpkllvec3;
    LLVector4 unpkllvec4;
    LLUUID unpkuuid;

    std::ostringstream ostr;
    LLDataPackerAsciiFile lldp(ostr,2);

    lldp.packString(str , "linden_lab_str");
    lldp.packBinaryData((U8*)strBinary, sizeof(strBinary), "linden_lab_bd");
    lldp.packBinaryDataFixed((U8*)strBinaryFixed, sizeBinaryFixed, "linden_lab_bdf");
    lldp.packU8(valU8,"linden_lab_u8");
    lldp.packU16(valU16,"linden_lab_u16");
    lldp.packU32(valU32, "linden_lab_u32");
    lldp.packS32(valS32, "linden_lab_s32");
    lldp.packF32(valF32, "linden_lab_f32");
    lldp.packColor4(llcol4, "linden_lab_col4");
    lldp.packColor4U(llcol4u, "linden_lab_col4u");
    lldp.packVector2(llvec2, "linden_lab_vec2");
    lldp.packVector3(llvec3, "linden_lab_vec3");
    lldp.packVector4(llvec4, "linden_lab_vec4");
    uuid.generate();
    lldp.packUUID(uuid, "linden_lab_uuid");

    std::istringstream istr(ostr.str());
    LLDataPackerAsciiFile lldp1(istr,2);

    lldp1.unpackString(unpkstr , "linden_lab_str");
    lldp1.unpackBinaryData((U8*)unpkstrBinary, 256, unpksizeBinary, "linden_lab_bd");
    lldp1.unpackBinaryDataFixed((U8*)unpkstrBinaryFixed, sizeBinaryFixed, "linden_lab_bdf");
    lldp1.unpackU8(unpkvalU8,"linden_lab_u8");
    lldp1.unpackU16(unpkvalU16,"linden_lab_u16");
    lldp1.unpackU32(unpkvalU32, "linden_lab_u32");
    lldp1.unpackS32(unpkvalS32, "linden_lab_s32");
    lldp1.unpackF32(unpkvalF32, "linden_lab_f32");
    lldp1.unpackColor4(unpkllcol4, "linden_lab_col4");
    lldp1.unpackColor4U(unpkllcol4u, "linden_lab_col4u");
    lldp1.unpackVector2(unpkllvec2, "linden_lab_vec2");
    lldp1.unpackVector3(unpkllvec3, "linden_lab_vec3");
    lldp1.unpackVector4(unpkllvec4, "linden_lab_vec4");
    lldp1.unpackUUID(unpkuuid, "linden_lab_uuid");

    EXPECT_STREQ(str, unpkstr.c_str()) << "LLDataPackerAsciiFile::packString (iostring) failed";
    EXPECT_STREQ(strBinary, unpkstrBinary) << "LLDataPackerAsciiFile::packBinaryData (iostring) failed";
    EXPECT_STREQ(strBinaryFixed, unpkstrBinaryFixed) << "LLDataPackerAsciiFile::packBinaryDataFixed (iostring) failed";
    EXPECT_EQ(valU8, unpkvalU8) << "LLDataPackerAsciiFile::packU8 (iostring) failed";
    EXPECT_EQ(valU16, unpkvalU16) << "LLDataPackerAsciiFile::packU16 (iostring) failed";
    EXPECT_EQ(valU32, unpkvalU32) << "LLDataPackerAsciiFile::packU32 (iostring) failed";
    EXPECT_EQ(valS32, unpkvalS32) << "LLDataPackerAsciiFile::packS32 (iostring) failed";
    EXPECT_TRUE(is_approx_equal(valF32, unpkvalF32)) << "LLDataPackerAsciiFile::packF32 (iostring) failed";
    EXPECT_EQ(llcol4, unpkllcol4) << "LLDataPackerAsciiFile::packColor4 (iostring) failed";
    EXPECT_EQ(llcol4u, unpkllcol4u) << "LLDataPackerAsciiFile::packColor4U (iostring) failed";
    EXPECT_EQ(llvec2, unpkllvec2) << "LLDataPackerAsciiFile::packVector2 (iostring) failed";
    EXPECT_EQ(llvec3, unpkllvec3) << "LLDataPackerAsciiFile::packVector3 (iostring) failed";
    EXPECT_EQ(llvec4, unpkllvec4) << "LLDataPackerAsciiFile::packVector4 (iostring) failed";
    EXPECT_EQ(uuid, unpkuuid) << "LLDataPackerAsciiFile::packUUID (iostring) failed";
}
