// Copyright 2026 Felix Kahle
//
// Licensed under either of
//
// - Apache License, Version 2.0 (LICENSE-APACHE or http://www.apache.org/licenses/LICENSE-2.0)
// - MIT license (LICENSE-MIT or https://opensource.org/licenses/MIT)
//
// at your option. You may not use this file except in compliance with one of these licenses.
//
// Unless required by applicable law or agreed to in writing, software distributed under these licenses is
// distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the licenses for the specific language governing permissions and limitations under the licenses.
//
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <cstddef>
#include <cstdint>
#include <unordered_set>

#include "gtest/gtest.h"

#include "exelix/testing/scramble.h"

namespace exelix::testing
{
    namespace
    {

        // The first two outputs of SplitMix64 from the state 0, as its reference implementation gives them.
        static_assert(scramble(0) == 0xE220A8397B1DCDAFULL);
        static_assert(scramble(0x9E3779B97F4A7C15ULL) == 0x6E789E6AA1B965F4ULL);

        TEST(ScrambleTest, TheSameSeedGivesTheSameNumber)
        {
            EXPECT_EQ(scramble(42), scramble(42));
        }

        TEST(ScrambleTest, ConsecutiveSeedsGiveDifferentNumbers)
        {
            std::unordered_set<std::uint64_t> seen;
            for (std::uint64_t seed = 0; seed < 1000; ++seed)
            {
                seen.insert(scramble(seed));
            }

            EXPECT_EQ(seen.size(), std::size_t{1000});
        }

    } // namespace
} // namespace exelix::testing
