/**
 * @file llfile_test.cpp
 * @author Frederick Martian
 * @date 2025-11
 * @brief LLFile test cases.
 *
 * $LicenseInfo:firstyear=2025&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2025, Linden Research, Inc.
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
#include "llfile.h"

#include "support/llcommontest.h"

namespace
{
    static void clear_entire_dir(const std::filesystem::path& dir_path)
    {
        std::error_code ec;
        std::filesystem::remove_all(dir_path, ec);
    }

    static std::filesystem::path append_filename(const std::filesystem::path& dir, const std::u8string& element)
    {
        std::filesystem::path path = dir;
        return path.append(element);
    }

    static std::filesystem::path get_testdir(const std::filesystem::path& tempdir)
    {
        return append_filename(tempdir, std::u8string(u8"test_dir"));
    }

    static std::filesystem::path get_testdir_unicode(const std::filesystem::path& tempdir)
    {
        // Example Unicode directory name: "test_ユニコード_dir"
        return append_filename(tempdir, std::u8string(u8"test_\xE3\x83\xA6\xE3\x83\x8B\xE3\x82\xB3\xE3\x83\xBC\xE3\x83\x89_dir"));
    }
} // anonymous namespace

class LLFileTest : public ::testing::Test
{
protected:
    std::filesystem::path tempdir = LLFile::tmpdir();
    std::filesystem::path testdir = get_testdir(tempdir);
};

TEST_F(LLFileTest, CreateRemoveAndStatus)
{
    // Test creating directories and files and deleting them and checking if the
    // relevant status functions work as expected
    ASSERT_TRUE(!tempdir.empty()) << "LLFile::tmpdir() empty";
    ASSERT_TRUE(LLFile::exists(tempdir)) << "LLFile::tmpdir() doesn't exist";
    ASSERT_TRUE(LLFile::isdir(tempdir)) << "LLFile::tmpdir() is not a directory";
    ASSERT_TRUE(!LLFile::isfile(tempdir)) << "LLFile::tmpdir() should not be a file";

    // Make sure there is nothing left from a previous test run
    clear_entire_dir(testdir);
    ASSERT_TRUE(!LLFile::exists(testdir)) << "llfile_test should not exist anymore";

    int rc = LLFile::mkdir(testdir);
    ASSERT_TRUE(rc == 0) << "LLFile::mkdir() failed";
    ASSERT_TRUE(LLFile::isdir(testdir)) << "llfile_test should be a directory";
    rc = LLFile::mkdir(testdir);
    ASSERT_TRUE(rc == 0) << "LLFile::mkdir() should not fail when the directory already exists";

    std::filesystem::path testfile1 = testdir;
    testfile1.append("llfile_test.dat");
    ASSERT_TRUE(!LLFile::exists(testfile1)) << "llfile_test1.dat should not yet exist";

    const char* testdata = "testdata";
    S64 bytes = LLFile::write(testfile1, testdata, 0, sizeof(testdata));
    ASSERT_TRUE(bytes == sizeof(testdata)) << "LLFile::write() did not write correctly";

    rc = LLFile::remove(testfile1);
    ASSERT_TRUE(rc == 0) << "LLFile::remove() for file test_file.dat";
    ASSERT_TRUE(!LLFile::exists(testfile1)) << "llfile_test.dat should not exist anymore";
    ASSERT_TRUE(!LLFile::isfile(testfile1)) << "llfile_test.dat should not be a file";
    ASSERT_TRUE(!LLFile::isdir(testfile1)) << "llfile_test.dat should not be a directory";
    ASSERT_TRUE(!LLFile::islink(testfile1)) << "llfile_test.dat should not be a symlink";

    rc = LLFile::remove(testdir);
    ASSERT_TRUE(rc == 0) << "LLFile::remove() for directory llfile_test failed";
    ASSERT_TRUE(!LLFile::exists(testdir)) << "llfile_test should not exist anymore";
}

TEST_F(LLFileTest, StaticReadWrite)
{
    // High level static file IO functions to read and write data files
    LLFile::mkdir(testdir);
    ASSERT_TRUE(LLFile::isdir(testdir)) << "llfile_test should exist";

    std::filesystem::path testfile1 = testdir;
    testfile1.append("llfile_test.dat");

    std::string testdata1("testdata");
    std::string testdata2("datateststuff");
    std::time_t current = time(nullptr);
    S64 bytes = LLFile::write(testfile1, testdata1.c_str(), 0, testdata1.length());
    ASSERT_TRUE(bytes == testdata1.length()) << "LLFile::write() did not write correctly";
    ASSERT_TRUE(LLFile::exists(testfile1)) << "llfile_test.dat should exist";
    ASSERT_TRUE(LLFile::isfile(testfile1)) << "llfile_test.dat should be a file";
    ASSERT_TRUE(!LLFile::isdir(testfile1)) << "llfile_test.dat should not be a directory";

    bytes = LLFile::size(testfile1);
    ASSERT_TRUE(bytes == testdata1.length()) << "LLFile::size() did not return the correct size";

    std::string data = LLFile::getContents(testfile1);
    ASSERT_TRUE(data.length() == testdata1.length()) << "LLFile::getContents() did not return the correct size data";
    ASSERT_TRUE(llgtest::MemoryMatches(testdata1.c_str(), (U32)testdata1.length(), data.c_str(), (U32)data.length())) << "LLFile::getContents() did not read correct data";

    char buffer[1024];
    bytes = LLFile::read(testfile1, buffer, 0, testdata1.length());
    ASSERT_TRUE(bytes == testdata1.length()) << "LLFile:read() did not return the correct size";
    ASSERT_TRUE(llgtest::MemoryMatches(testdata1.c_str(), (U32)bytes, buffer, (U32)bytes)) << "LLFile::read() did not read correct data";

    // What if we try to read more data than there is in the file?
    bytes = LLFile::read(testfile1, buffer, 0, bytes + 10);
    ASSERT_TRUE(bytes == testdata1.length()) << "LLFile:read() did not correctly stop on eof";
    ASSERT_TRUE(llgtest::MemoryMatches(testdata1.c_str(), (U32)bytes, buffer, (U32)bytes)) << "LLFile::read() did not read correct data";

    // Let's append more data
    bytes = LLFile::write(testfile1, testdata2.c_str(), -1, testdata2.length());
    ASSERT_TRUE(bytes == testdata2.length()) << "LLFile::write() did not write correctly";

    bytes = LLFile::size(testfile1);
    ASSERT_TRUE(bytes == testdata1.length() + testdata2.length()) << "LLFile::size() did not return the correct size";
    bytes = LLFile::read(testfile1, buffer, 0, bytes);
    ASSERT_TRUE(bytes == testdata1.length() + testdata2.length()) << "LLFile:read() did not read correct number of bytes";
    ASSERT_TRUE(llgtest::MemoryMatches(testdata1.c_str(), (U32)testdata1.length(), buffer, (U32)testdata1.length())) << "LLFile:read() did not read correct testdata1";
    ASSERT_TRUE(llgtest::MemoryMatches(testdata2.c_str(), (U32)testdata2.length(), buffer + testdata1.length(), (U32)testdata2.length())) << "LLFile:read() did not read correct testdata2";
}

TEST_F(LLFileTest, LLFileClassReadWriteSeek)
{
    const size_t numints = 1024;

    // Testing the LLFile class implementation
    std::filesystem::path testfile = testdir;
    testfile.append("llfile_test.bin");

    int data[numints];
    for (int &t : data)
    {
        t = rand();
    }

    std::error_code ec;
    LLFile fileout(testfile, LLFile::out, ec);
    ASSERT_TRUE((bool)fileout) << "LLFile constructor did not open correctly";
    ASSERT_TRUE(!ec) << "error_code from LLFile constructor should not indicate an error";
    if (fileout)
    {
        S64 length = fileout.size(ec);
        ASSERT_TRUE(length == 0) << "freshly created file should be empty";
        ASSERT_TRUE(!ec) << "error_code from LLFile::size() should not indicate an error";
        S64 bytes = fileout.write(data, sizeof(data), ec);
        ASSERT_TRUE(bytes == sizeof(data)) << "LLFile::write() did not write correctly";
        ASSERT_TRUE(!ec) << "error_code from LLFile::write() should not indicate an error";
        bytes = fileout.write(data, sizeof(data), ec);
        ASSERT_TRUE(bytes == sizeof(data)) << "LLFile::write() did not write correctly";
        ASSERT_TRUE(!ec) << "error_code from LLFile::write() should not indicate an error";
        bytes = fileout.size(ec);
        ASSERT_TRUE(bytes == 2 * sizeof(data)) << "LLFile::size() returned wrong size";
        ASSERT_TRUE(!ec) << "error_code from LLFile::size() should not indicate an error";
        fileout.close();
    }

    LLFile filein(testfile, LLFile::in, ec);
    ASSERT_TRUE((bool)filein) << "LLFile constructor did not open correctly";
    ASSERT_TRUE(!ec) << "error_code from LLFile constructor should not indicate an error";
    if (filein)
    {
        S64 length = filein.size(ec);
        ASSERT_TRUE(length == 2 * sizeof(data)) << "LLFile::size() returned wrong size";
        ASSERT_TRUE(!ec) << "error_code from LLFile::size() should not indicate an error";
        char* buffer = (char*)malloc(length);
        S64 bytes  = filein.read(buffer, length, ec);
        ASSERT_TRUE(bytes == length) << "LLFile::read() did not read correctly";
        ASSERT_TRUE(!ec) << "error_code from LLFile::read() should not indicate an error";
        ASSERT_TRUE(llgtest::MemoryMatches(data, (U32)sizeof(data), buffer, (U32)sizeof(data))) << "LLFile:read() did not read correct data1";
        ASSERT_TRUE(llgtest::MemoryMatches(data, (U32)sizeof(data), buffer + sizeof(data), (U32)sizeof(data))) << "LLFile:read() did not read correct data2";
        S64 offset = filein.tell(ec);
        ASSERT_TRUE(offset == length) << "LLFile::tell() returned a bad offset";
        ASSERT_TRUE(!ec) << "error_code from LLFile::read() should not indicate an error";
        offset = sizeof(data) / 2;
        int rc = filein.seek(offset, ec);
        ASSERT_TRUE(rc == 0) << "LLFile::seek() indicated an error";
        ASSERT_TRUE(!ec) << "error_code from LLFile::seek() should not indicate an error";
        bytes = filein.read(buffer, 2 * sizeof(data), ec);
        ASSERT_TRUE(bytes == sizeof(data) + offset) << "LLFile::read() did not read correctly";
        ASSERT_TRUE(!ec) << "error_code from LLFile::read() should not indicate an error";
        ASSERT_TRUE(llgtest::MemoryMatches((char*)data + offset, (U32)offset, buffer, (U32)offset)) << "LLFile:read() did not read correct data3";
        ASSERT_TRUE(llgtest::MemoryMatches((char*)data, (U32)sizeof(data), buffer + offset, (U32)sizeof(data))) << "LLFile:read() did not read correct data4";
        filein.close();

        free(buffer);
    }
}

TEST_F(LLFileTest, LLFileClassBadPathsAndFlags)
{
    // Testing the LLFile class implementation with wrong paths and parameters
    std::filesystem::path testfile = testdir;
    testfile.append("llfile_test.bin");

    std::error_code ec;
    LLFile file(testfile, LLFile::out | LLFile::noreplace, ec);
    ASSERT_TRUE(!file) << "LLFile constructor should not have opened the already existing file";
    ASSERT_TRUE((bool)ec) << "error_code from LLFile constructor should indicate an error";

    LLFile::remove(testfile);
    file = LLFile(testfile, LLFile::out | LLFile::app | LLFile::trunc, ec);
    ASSERT_TRUE(!file) << "LLFile constructor should not have opened the file with conflicting flags";
    ASSERT_TRUE((bool)ec) << "error_code from LLFile constructor should indicate an error";

    file = LLFile(testfile, LLFile::out | LLFile::app | LLFile::noreplace, ec);
    ASSERT_TRUE(!file) << "LLFile constructor should not have opened the file with conflicting flags";
    ASSERT_TRUE((bool)ec) << "error_code from LLFile constructor should indicate an error";

    testfile = testdir;
    testfile.append("llfile_test");
    testfile.append("llfile_test.bin");

    file = LLFile(testfile, LLFile::in, ec);
    ASSERT_TRUE(!file) << "LLFile constructor should not have been able to open the file in the non-existing directory";
    ASSERT_TRUE((bool)ec) << "error_code from LLFile constructor should indicate an error";
}

TEST_F(LLFileTest, UnicodePaths)
{
    // Test file and directory operations with Unicode paths and filenames
    std::filesystem::path testdir_unicode = get_testdir_unicode(tempdir);

    // Unicode filename: "ファイル_テスト.bin" (means "file_test.bin" in Japanese)
    std::string unicode_filename = "\xE3\x83\x95\xE3\x82\xA1\xE3\x82\xA4\xE3\x83\xAB_\xE3\x83\x86\xE3\x82\xB9\xE3\x83\x88.bin";
    std::filesystem::path testfile_unicode = testdir_unicode;
    testfile_unicode.append(unicode_filename);

    // Clean up any previous test artifacts
    clear_entire_dir(testdir_unicode);
    ASSERT_TRUE(!LLFile::exists(testdir_unicode)) << "Unicode test directory should not exist";

    // Create the Unicode directory
    int rc = LLFile::mkdir(testdir_unicode);
    ASSERT_TRUE(rc == 0) << "LLFile::mkdir() failed for Unicode directory";
    ASSERT_TRUE(LLFile::isdir(testdir_unicode)) << "Unicode test directory should exist";


    ASSERT_TRUE(!LLFile::exists(testfile_unicode)) << "Unicode test file should not exist";

    // Write to the Unicode file
    const char* testdata = "unicode_testdata";
    S64 bytes = LLFile::write(testfile_unicode, testdata, 0, strlen(testdata));
    ASSERT_TRUE(LLFile::exists(testfile_unicode)) << "Unicode test file should exist";
    ASSERT_TRUE(LLFile::isfile(testfile_unicode)) << "Unicode test file should be a file";
    ASSERT_TRUE(bytes == (S64)strlen(testdata)) << "LLFile::write() did not write correctly to Unicode file";

    // Read back the data
    char buffer[64] = {};
    bytes = LLFile::read(testfile_unicode, buffer, 0, sizeof(buffer));
    ASSERT_TRUE(bytes == (S64)strlen(testdata)) << "LLFile::read() did not read correctly from Unicode file";
    ASSERT_TRUE(llgtest::MemoryMatches(testdata, (U32)bytes, buffer, (U32)bytes)) << "LLFile::read() did not read correct Unicode data";

    // Remove the file and directory
    rc = LLFile::remove(testfile_unicode);
    ASSERT_TRUE(rc == 0) << "LLFile::remove() failed for Unicode file";
    ASSERT_TRUE(!LLFile::exists(testfile_unicode)) << "Unicode test file should not exist after removal";

    rc = LLFile::remove(testdir_unicode);
    ASSERT_TRUE(rc == 0) << "LLFile::remove() failed for Unicode directory";
    ASSERT_TRUE(!LLFile::exists(testdir_unicode)) << "Unicode test directory should not exist after removal";
}
