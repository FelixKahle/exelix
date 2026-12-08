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

#include <concepts>
#include <cstddef>
#include <format>
#include <sstream>
#include <type_traits>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "exelix/base/attributes.h"
#include "exelix/pool/thread_count.h"

namespace exelix
{
    namespace
    {

        static_assert(std::is_trivially_copyable_v<ThreadCount>);
        static_assert(!std::default_initializable<ThreadCount>);
        static_assert(!std::convertible_to<std::size_t, ThreadCount>);
        static_assert(!std::constructible_from<ThreadCount, std::size_t>);

        static_assert(ThreadCount::of(8).count() == 8);
        static_assert(ThreadCount::one().count() == 1);
        static_assert(ThreadCount::of(1) == ThreadCount::one());
        static_assert(ThreadCount::of(2) != ThreadCount::of(3));

        TEST(ThreadCountTest, ACountIsTheNumberItWasMadeWith)
        {
            EXPECT_EQ(ThreadCount::of(5).count(), std::size_t{5});
            EXPECT_EQ(ThreadCount::one().count(), std::size_t{1});
        }

        TEST(ThreadCountTest, TheCountOfTheMachineIsAtLeastOne)
        {
            EXPECT_GE(ThreadCount::hardware().count(), std::size_t{1});
        }

        TEST(ThreadCountTest, ACountPrintsWithItsNoun)
        {
            EXPECT_EQ(absl::StrCat(ThreadCount::of(8)), "8 threads");
            EXPECT_EQ(absl::StrCat(ThreadCount::one()), "1 thread");
        }

        TEST(ThreadCountTest, TheFormatterAndTheStreamPrintWhatTheHookPrints)
        {
            std::ostringstream stream;
            stream << ThreadCount::of(3);

            EXPECT_EQ(stream.str(), "3 threads");
            EXPECT_EQ(std::format("{}", ThreadCount::of(3)), "3 threads");
            EXPECT_EQ(std::format("[{:>10}]", ThreadCount::one()), "[  1 thread]");
        }

#if EXELIX_ASSERTIONS_ON
        TEST(ThreadCountDeathTest, ACountOfNoThreadIsRefused)
        {
            EXPECT_DEATH(static_cast<void>(ThreadCount::of(0)), "called `ThreadCount::of` with 0 threads");
        }
#endif

    } // namespace
} // namespace exelix
