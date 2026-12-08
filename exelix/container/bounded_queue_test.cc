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
#include <memory>
#include <type_traits>
#include <utility>

#include "gtest/gtest.h"

#include "exelix/base/attributes.h"
#include "exelix/container/bounded_queue.h"
#include "exelix/testing/counting_new.h"

namespace exelix
{
    namespace
    {

        static_assert(!std::copy_constructible<BoundedQueue<int>>);
        static_assert(std::is_nothrow_move_constructible_v<BoundedQueue<int>>);
        static_assert(std::is_nothrow_move_assignable_v<BoundedQueue<int>>);
        static_assert(!std::convertible_to<std::size_t, BoundedQueue<int>>);

        // Whether a queue of `T` can be named: an element is moved in and out.
        template<typename T>
        concept QueueElement = requires { typename BoundedQueue<T>; };

        static_assert(QueueElement<int>);
        static_assert(QueueElement<std::unique_ptr<int>>);
        static_assert(!QueueElement<const int>);
        static_assert(!QueueElement<int&>);

        TEST(BoundedQueueTest, AQueueIsEmptyWhenItIsMade)
        {
            const BoundedQueue<int> queue(3);

            EXPECT_EQ(queue.capacity(), std::size_t{3});
            EXPECT_EQ(queue.size(), std::size_t{0});
            EXPECT_TRUE(queue.is_empty());
            EXPECT_FALSE(queue.is_full());
        }

        TEST(BoundedQueueTest, ElementsComeOutInTheOrderTheyWentIn)
        {
            BoundedQueue<int> queue(3);

            queue.push_back(7);
            queue.push_back(8);
            queue.push_back(9);

            EXPECT_TRUE(queue.is_full());
            EXPECT_EQ(queue.pop_front(), 7);
            EXPECT_EQ(queue.pop_front(), 8);
            EXPECT_EQ(queue.size(), std::size_t{1});
            EXPECT_EQ(queue.pop_front(), 9);
            EXPECT_TRUE(queue.is_empty());
        }

        TEST(BoundedQueueTest, TheRoomIsUsedAgainAfterItWasEmptied)
        {
            BoundedQueue<int> queue(3);

            // Two in, one out, over and over: the first element walks around the ring many times.
            int next_in = 0;
            int next_out = 0;
            queue.push_back(next_in++);
            for (int pass = 0; pass < 20; ++pass)
            {
                queue.push_back(next_in++);
                EXPECT_EQ(queue.pop_front(), next_out++);
                queue.push_back(next_in++);
                EXPECT_EQ(queue.pop_front(), next_out++);
            }

            EXPECT_EQ(queue.size(), std::size_t{1});
            EXPECT_EQ(queue.pop_front(), next_out);
        }

        TEST(BoundedQueueTest, AQueueHoldsElementsThatAreOnlyMoved)
        {
            BoundedQueue<std::unique_ptr<int>> queue(2);

            queue.push_back(std::make_unique<int>(4));
            queue.push_back(std::make_unique<int>(5));

            EXPECT_EQ(*queue.pop_front(), 4);
            EXPECT_EQ(*queue.pop_front(), 5);
        }

        TEST(BoundedQueueTest, AQueueThatIsMovedKeepsItsElements)
        {
            BoundedQueue<int> queue(2);
            queue.push_back(1);
            queue.push_back(2);

            BoundedQueue<int> moved(std::move(queue));

            EXPECT_EQ(moved.capacity(), std::size_t{2});
            EXPECT_EQ(moved.pop_front(), 1);
            EXPECT_EQ(moved.pop_front(), 2);
        }

        TEST(BoundedQueueTest, AQueueMovedIntoAnotherReplacesItsElementsAndItsRoom)
        {
            BoundedQueue<int> queue(3);
            queue.push_back(1);
            queue.push_back(2);
            BoundedQueue<int> other(1);
            other.push_back(9);

            other = std::move(queue);

            EXPECT_EQ(other.capacity(), std::size_t{3});
            EXPECT_EQ(other.size(), std::size_t{2});
            EXPECT_EQ(other.pop_front(), 1);
            EXPECT_EQ(other.pop_front(), 2);
        }

        TEST(BoundedQueueTest, AQueueDestroysTheElementsItStillHolds)
        {
            const std::shared_ptr<int> shared = std::make_shared<int>(7);
            {
                BoundedQueue<std::shared_ptr<int>> queue(3);
                queue.push_back(shared);
                queue.push_back(shared);
                queue.push_back(shared);
                static_cast<void>(queue.pop_front());

                EXPECT_EQ(shared.use_count(), 3);
            }

            EXPECT_EQ(shared.use_count(), 1);
        }

        TEST(BoundedQueueTest, AnElementTakenOutLeavesNothingBehindInTheQueue)
        {
            const std::shared_ptr<int> shared = std::make_shared<int>(7);
            BoundedQueue<std::shared_ptr<int>> queue(2);
            queue.push_back(shared);

            const std::shared_ptr<int> taken = queue.pop_front();

            EXPECT_EQ(shared.use_count(), 2);
            EXPECT_TRUE(queue.is_empty());
        }

        TEST(BoundedQueueTest, AQueueWithNoRoomIsEmptyAndFull)
        {
            const BoundedQueue<int> queue(0);

            EXPECT_TRUE(queue.is_empty());
            EXPECT_TRUE(queue.is_full());
        }

        TEST(BoundedQueueTest, APushAndAPopAllocateNothing)
        {
            BoundedQueue<int> queue(4);

            const testing::Allocations before = testing::allocations_on_this_thread();
            int sum = 0;
            for (int pass = 0; pass < 100; ++pass)
            {
                queue.push_back(pass);
                queue.push_back(pass);
                sum += queue.pop_front();
                sum += queue.pop_front();
            }
            const testing::Allocations after = testing::allocations_on_this_thread();

            EXPECT_EQ(after - before, testing::Allocations{});
            EXPECT_EQ(sum, 9900);
        }

#if EXELIX_ASSERTIONS_ON
        TEST(BoundedQueueDeathTest, APushOntoAFullQueueIsRefused)
        {
            BoundedQueue<int> queue(1);
            queue.push_back(1);

            EXPECT_DEATH(queue.push_back(2),
                         "called `BoundedQueue::push_back` on a queue that holds its capacity of 1 elements");
        }

        TEST(BoundedQueueDeathTest, APopFromAnEmptyQueueIsRefused)
        {
            BoundedQueue<int> queue(1);

            EXPECT_DEATH(static_cast<void>(queue.pop_front()),
                         "called `BoundedQueue::pop_front` on a queue that holds no element");
        }
#endif

    } // namespace
} // namespace exelix
