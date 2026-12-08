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
#include <type_traits>

#include "gtest/gtest.h"

#include "exelix/parallel/execution.h"
#include "exelix/pool/thread_count.h"
#include "exelix/pool/thread_pool.h"
#include "exelix/turns/halt.h"
#include "exelix/turns/seat.h"
#include "exelix/turns/turn.h"
#include "exelix/turns/worker_id.h"

namespace exelix
{
    namespace
    {

        using Stepping = decltype([](int&, const Turn&)
        {
        });
        using ReadingItsState = decltype([](const int&, const Turn&)
        {
        });
        using TakingTheTurnByValue = decltype([](int&, Turn)
        {
        });
        using WithoutTheTurn = decltype([](int&)
        {
        });
        using OfAnotherState = decltype([](double&, const Turn&)
        {
        });
        // A step that answers as an exchange does, whose answer a run would drop.
        using ReturningAnAnswer = decltype([](int&, const Turn&)
        {
            return 1;
        });

        // A step that changes itself when called, and so cannot be called by two threads at a time.
        struct CountingStep
        {
            void operator()(int& /*state*/, const Turn& /*turn*/)
            {
                ++calls;
            }

            int calls = 0;
        };

        static_assert(std::is_trivially_copyable_v<Turn>);
        static_assert(std::copyable<Turn>);
        static_assert(!std::default_initializable<Turn>);
        static_assert(WorkerStep<Stepping, int>);
        static_assert(WorkerStep<ReadingItsState, int>);
        static_assert(WorkerStep<TakingTheTurnByValue, int>);
        static_assert(!WorkerStep<WithoutTheTurn, int>);
        static_assert(!WorkerStep<OfAnotherState, int>);
        static_assert(!WorkerStep<ReturningAnAnswer, int>);
        static_assert(!WorkerStep<CountingStep, int>);
        static_assert(!WorkerStep<int, int>);

        // A turn of a run is made by the run alone; a turn outside a run by anyone, from a worker and an execution.
        static_assert(!std::constructible_from<Turn, WorkerId, Execution, const Halt&>);
        static_assert(!std::constructible_from<Turn, WorkerId, Execution>);
        static_assert(std::same_as<decltype(Turn::outside_run(WorkerId{0}, Execution::serial())), Turn>);

        // A turn outside a run is a constant where its execution is.
        constexpr Turn kOutside = Turn::outside_run(WorkerId{7}, Execution::serial());
        static_assert(kOutside.worker() == WorkerId{7});
        static_assert(kOutside.execution() == Execution::serial());

        // What a step saw of its turn.
        struct Seen
        {
            WorkerId worker{0};
            bool is_serial = false;
            bool is_halted = false;
            bool is_copy_halted = false;
        };

        // A step that writes what it sees of its turn, and of a copy of it, into its state.
        constexpr auto kSeeing = [](Seen& seen, const Turn& turn)
        {
            const Turn copy = turn;
            seen.worker = turn.worker();
            seen.is_serial = turn.execution().is_serial();
            seen.is_halted = turn.is_halted();
            seen.is_copy_halted = copy.is_halted();
        };

        TEST(TurnTest, ATurnNamesItsWorkerAndLendsItsExecution)
        {
            ThreadPool pool(ThreadCount::of(2));

            const Turn serial = Turn::outside_run(WorkerId{4}, Execution::serial());
            const Turn pooled = Turn::outside_run(WorkerId{5}, Execution::on(pool));

            EXPECT_EQ(serial.worker(), WorkerId{4});
            EXPECT_EQ(serial.execution(), Execution::serial());
            EXPECT_EQ(pooled.worker(), WorkerId{5});
            EXPECT_EQ(pooled.execution(), Execution::on(pool));
        }

        TEST(TurnTest, ATurnOutsideARunIsNeverHalted)
        {
            const Turn turn = Turn::outside_run(WorkerId{0}, Execution::serial());
            const Turn copy = turn;

            EXPECT_FALSE(turn.is_halted());
            EXPECT_FALSE(copy.is_halted());
            EXPECT_FALSE(kOutside.is_halted());
        }

        TEST(TurnTest, AStepIsCalledOnItsOwnWithATurnOutsideARun)
        {
            Seen seen;

            kSeeing(seen, Turn::outside_run(WorkerId{6}, Execution::serial()));

            EXPECT_EQ(seen.worker, WorkerId{6});
            EXPECT_TRUE(seen.is_serial);
            EXPECT_FALSE(seen.is_halted);
        }

        TEST(TurnTest, TheTurnOfARunIsHaltedOnceTheFlagOfItsRunIsSetAndSoIsACopy)
        {
            Halt halt;
            Seen before;
            Seen after;

            Seat<Seen>(WorkerId{3}, before).take_step(kSeeing, Execution::serial(), halt);
            halt.set();
            Seat<Seen>(WorkerId{3}, after).take_step(kSeeing, Execution::serial(), halt);

            EXPECT_EQ(before.worker, WorkerId{3});
            EXPECT_FALSE(before.is_halted);
            EXPECT_FALSE(before.is_copy_halted);
            EXPECT_EQ(after.worker, WorkerId{3});
            EXPECT_TRUE(after.is_halted);
            EXPECT_TRUE(after.is_copy_halted);
        }

    } // namespace
} // namespace exelix
