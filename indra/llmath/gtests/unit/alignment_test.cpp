/**
 * @file alignment_test.cpp
 * @brief Tests for allocating objects with alignment constraints,
 *        particularly for SSE support.
 *
 * $LicenseInfo:firstyear=2011&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2011, Linden Research, Inc.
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

#include "llgtest.h"

#include "llmath.h"
#include "llsimdmath.h"
#include "llvector4a.h"

#include <cstdint>

namespace
{

bool isAligned(const void* ptr, uintptr_t alignment)
{
    return reinterpret_cast<uintptr_t>(ptr) % alignment == 0;
}

class alignas(16) MyVector4a
{
public:
    void* operator new(size_t size)
    {
        return ll_aligned_malloc_16(size);
    }

    void operator delete(void* p)
    {
        ll_aligned_free_16(p);
    }

    void* operator new[](size_t count)
    {
        return ll_aligned_malloc_16(count);
    }

    void operator delete[](void* p)
    {
        ll_aligned_free_16(p);
    }

    LLQuad mQ;
};

} // namespace

// Aligned allocators return memory with the advertised alignment.
TEST(LLAlignment, AlignedAllocatorsReturnAlignedMemory)
{
    const int num_tests = 7;
    for (int i = 0; i < num_tests; i++)
    {
        void* align_ptr = ll_aligned_malloc_16(sizeof(MyVector4a));
        ASSERT_NE(align_ptr, nullptr);
        EXPECT_TRUE(isAligned(align_ptr, 16)) << "ll_aligned_malloc_16 returned " << align_ptr;

        align_ptr = ll_aligned_realloc_16(align_ptr, 2 * sizeof(MyVector4a), sizeof(MyVector4a));
        ASSERT_NE(align_ptr, nullptr);
        EXPECT_TRUE(isAligned(align_ptr, 16)) << "ll_aligned_realloc_16 returned " << align_ptr;

        ll_aligned_free_16(align_ptr);

        align_ptr = ll_aligned_malloc_32(sizeof(MyVector4a));
        ASSERT_NE(align_ptr, nullptr);
        EXPECT_TRUE(isAligned(align_ptr, 32)) << "ll_aligned_malloc_32 returned " << align_ptr;
        ll_aligned_free_32(align_ptr);
    }
}

// Objects and arrays on the stack are aligned.
TEST(LLAlignment, StackObjectsAndArraysAreAligned)
{
    MyVector4a vec1;
    EXPECT_TRUE(isAligned(&vec1, 16)) << "vec1 at " << &vec1;

    MyVector4a veca[12];
    EXPECT_TRUE(isAligned(veca, 16)) << "veca at " << veca;
}

// Objects and arrays on the heap are aligned.
TEST(LLAlignment, HeapObjectsAndArraysAreAligned)
{
    const int ARR_SIZE = 7;
    for (int i = 0; i < ARR_SIZE; i++)
    {
        MyVector4a* vecp = new MyVector4a;
        EXPECT_TRUE(isAligned(vecp, 16)) << "vecp at " << vecp;
        delete vecp;
    }

    MyVector4a* veca = new MyVector4a[ARR_SIZE];
    EXPECT_TRUE(isAligned(veca, 16)) << "veca base at " << veca;
    for (int i = 0; i < ARR_SIZE; i++)
    {
        EXPECT_TRUE(isAligned(&veca[i], 16)) << "veca[" << i << "] at " << &veca[i];
    }
    delete[] veca;
}
