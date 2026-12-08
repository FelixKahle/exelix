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

#include <chrono>
#include <concepts>
#include <thread>

#include "gtest/gtest.h"

#include "exelix/base/attributes.h"
#include "exelix/testing/bounded_wait.h"
#include "exelix/turns/halt.h"

namespace exelix
{
    namespace
    {

        static_assert(!std::copy_constructible<Halt>);
        static_assert(!std::move_constructible<Halt>);
        // A flag stands on lines of the cache of its own, and takes no more room than that.
        static_assert(alignof(Halt) == EXELIX_DESTRUCTIVE_INTERFERENCE_SIZE);
        static_assert(sizeof(Halt) == EXELIX_DESTRUCTIVE_INTERFERENCE_SIZE);

        TEST(HaltTest, AFlagIsNotSetWhenItIsMade)
        {
            const Halt halt;

            EXPECT_FALSE(halt.is_set());
        }

        TEST(HaltTest, AFlagThatWasSetStaysSet)
        {
            Halt halt;

            halt.set();

            EXPECT_TRUE(halt.is_set());
            halt.set();
            EXPECT_TRUE(halt.is_set());
        }

        TEST(HaltTest, AFlagSetByOneThreadIsSeenByAnother)
        {
            Halt halt;
            const std::jthread setter([&halt]
            {
                halt.set();
            });

            EXPECT_TRUE(testing::wait_until([&halt]
            {
                return halt.is_set();
            }, std::chrono::milliseconds(30'000)));
        }

    } // namespace
} // namespace exelix
