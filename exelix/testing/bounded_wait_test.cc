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

#include <atomic>
#include <chrono>
#include <thread>

#include "gtest/gtest.h"

#include "exelix/testing/bounded_wait.h"

namespace exelix::testing
{
    namespace
    {

        TEST(BoundedWaitTest, AConditionThatHoldsEndsTheWaitAtOnce)
        {
            int asked = 0;

            EXPECT_TRUE(wait_until([&asked]
            {
                ++asked;
                return true;
            }, std::chrono::milliseconds(1000)));

            EXPECT_EQ(asked, 1);
        }

        TEST(BoundedWaitTest, AConditionThatNeverHoldsEndsTheWaitAtItsBound)
        {
            int asked = 0;

            EXPECT_FALSE(wait_until([&asked]
            {
                ++asked;
                return false;
            }, std::chrono::milliseconds(5)));

            EXPECT_EQ(asked, 6);
        }

        TEST(BoundedWaitTest, AConditionAnotherThreadMakesTrueIsSeen)
        {
            std::atomic<bool> done = false;
            const std::jthread setter([&done]
            {
                done = true;
            });

            EXPECT_TRUE(wait_until([&done]
            {
                return done.load();
            }, std::chrono::milliseconds(2000)));
        }

    } // namespace
} // namespace exelix::testing
