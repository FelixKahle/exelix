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
#include <limits>
#include <memory>
#include <span>
#include <type_traits>
#include <vector>

#include "gtest/gtest.h"

#include "exelix/parallel/execution.h"
#include "exelix/turns/busy_turn_bound.h"
#include "exelix/turns/opening.h"
#include "exelix/turns/run.h"
#include "exelix/turns/status.h"
#include "exelix/turns/turn.h"
#include "exelix/turns/worker_id.h"

namespace exelix
{
    namespace
    {

        constexpr std::size_t kLargest = std::numeric_limits<std::size_t>::max();

        using IntStep = decltype([](int&, const Turn&)
        {
        });
        using IntExchange = decltype([](int&, WorkerId, std::int64_t&)
        {
            return Status::kIdle;
        });
        using ReadingExchange = decltype([](const int&, WorkerId, const std::int64_t&)
        {
            return Status::kIdle;
        });
        using DoubleStep = decltype([](double&, const Turn&)
        {
        });
        using NumberExchange = decltype([](int&, WorkerId, std::int64_t&)
        {
            return 0;
        });

        static_assert(WorkerState<int>);
        static_assert(WorkerState<std::vector<int>>);
        static_assert(!WorkerState<const int>);
        static_assert(!WorkerState<int&>);
        static_assert(!WorkerState<void>);
        static_assert(!WorkerState<int()>);

        static_assert(RunnableWorkers<int, std::int64_t, IntStep, IntExchange>);
        static_assert(RunnableWorkers<int, const std::int64_t, IntStep, ReadingExchange>);
        static_assert(!RunnableWorkers<const int, std::int64_t, IntStep, IntExchange>);
        static_assert(!RunnableWorkers<int, std::int64_t&, IntStep, IntExchange>);
        static_assert(!RunnableWorkers<int, void, IntStep, IntExchange>);
        static_assert(!RunnableWorkers<int, std::int64_t, DoubleStep, IntExchange>);
        static_assert(!RunnableWorkers<int, std::int64_t, IntStep, NumberExchange>);
        static_assert(!RunnableWorkers<int, std::int64_t, IntExchange, IntStep>);

        // Whether a run of these types can be named.
        template<typename State, typename Shared, typename Step, typename Exchange>
        concept NamesARun = requires { typename Run<State, Shared, Step, Exchange>; };

        static_assert(NamesARun<int, std::int64_t, IntStep, IntExchange>);
        static_assert(!NamesARun<const int, std::int64_t, IntStep, IntExchange>);
        static_assert(!NamesARun<int, std::int64_t, DoubleStep, IntExchange>);
        static_assert(!NamesARun<int, std::int64_t, IntStep, NumberExchange>);

        using IntRun = Run<int, std::int64_t, IntStep, IntExchange>;
        static_assert(std::is_aggregate_v<IntRun>);
        static_assert(std::is_trivially_copyable_v<IntRun>);

        // Whether the most turns are counted under a bound of `Bound`.
        template<typename Bound>
        concept CountsTurnsUnder = requires(Bound bound) { most_turns(std::size_t{3}, bound, Opening::kStep); };

        static_assert(CountsTurnsUnder<BusyTurnBound>);
        static_assert(!CountsTurnsUnder<std::size_t>);
        static_assert(!CountsTurnsUnder<int>);

        static_assert(most_turns(1, BusyTurnBound::of(0), Opening::kStep) == 1);
        static_assert(most_turns(0, BusyTurnBound::of(0), Opening::kStep) == 0);
        static_assert(most_turns(0, BusyTurnBound::of(kLargest), Opening::kStep) == 0);
        static_assert(most_turns(kLargest, BusyTurnBound::of(0), Opening::kStep) == kLargest);
        static_assert(most_turns(kLargest, BusyTurnBound::of(1), Opening::kStep) == kLargest);
        static_assert(most_turns(2, BusyTurnBound::of(kLargest / 2 - 1), Opening::kStep) == kLargest - 1);

        static_assert(most_turns(3, BusyTurnBound::of(4), Opening::kExchange) == 12);
        static_assert(most_turns(3, BusyTurnBound::of(0), Opening::kExchange) == 0);
        static_assert(most_turns(0, BusyTurnBound::of(9), Opening::kExchange) == 0);
        static_assert(most_turns(kLargest, BusyTurnBound::of(1), Opening::kExchange) == kLargest);
        static_assert(most_turns(2, BusyTurnBound::of(kLargest / 2), Opening::kExchange) == kLargest - 1);
        static_assert(most_turns(2, BusyTurnBound::of(kLargest / 2 + 1), Opening::kExchange) == kLargest);

        TEST(RunTest, UnderAnOpeningExchangeTheMostTurnsAreOneTurnPerWorkerForEachBusyTurn)
        {
            for (std::size_t worker_count = 0; worker_count <= 20; ++worker_count)
            {
                for (std::size_t busy_turns = 0; busy_turns <= 30; ++busy_turns)
                {
                    EXPECT_EQ(most_turns(worker_count, BusyTurnBound::of(busy_turns), Opening::kExchange),
                              worker_count * busy_turns)
                        << worker_count << " workers, a bound of " << busy_turns;
                }
            }
        }

        TEST(RunTest, UnderAnOpeningExchangeTheMostTurnsStopAtTheLargestNumberWhereTheProductWouldWrap)
        {
            // From two workers on, a bound past the largest that fits is a number: for one, every bound fits.
            for (std::size_t worker_count = 2; worker_count <= 64; ++worker_count)
            {
                // The largest bound whose product does not wrap, and the one past it.
                const std::size_t fitting = kLargest / worker_count;

                EXPECT_EQ(most_turns(worker_count, BusyTurnBound::of(fitting), Opening::kExchange),
                          worker_count * fitting)
                    << worker_count;
                EXPECT_EQ(most_turns(worker_count, BusyTurnBound::of(fitting + 1), Opening::kExchange), kLargest)
                    << worker_count;
            }
        }

        TEST(RunTest, ARunHoldsWhatItWasMadeOf)
        {
            const IntStep step{};
            const IntExchange exchange{};
            std::vector<int> states(3, 0);
            std::int64_t shared = 0;

            const IntRun run{
                .execution = Execution::serial(),
                .states = std::span<int>(states),
                .shared = std::addressof(shared),
                .busy_turn_bound = BusyTurnBound::of(7),
                .opening = Opening::kStep,
                .step = std::addressof(step),
                .exchange = std::addressof(exchange),
            };

            EXPECT_TRUE(run.execution.is_serial());
            EXPECT_EQ(run.states.data(), states.data());
            EXPECT_EQ(run.states.size(), std::size_t{3});
            EXPECT_EQ(run.shared, std::addressof(shared));
            EXPECT_EQ(run.busy_turn_bound, BusyTurnBound::of(7));
        }

        TEST(RunTest, TheMostTurnsAreOneFirstTurnPerWorkerAndOneMorePerWorkerForEachBusyTurn)
        {
            for (std::size_t worker_count = 0; worker_count <= 20; ++worker_count)
            {
                for (std::size_t busy_turns = 0; busy_turns <= 30; ++busy_turns)
                {
                    EXPECT_EQ(most_turns(worker_count, BusyTurnBound::of(busy_turns), Opening::kStep),
                              worker_count * (busy_turns + 1))
                        << worker_count << " workers, a bound of " << busy_turns;
                }
            }
        }

        TEST(RunTest, TheMostTurnsStopAtTheLargestNumberWhereTheProductWouldWrap)
        {
            for (std::size_t worker_count = 1; worker_count <= 64; ++worker_count)
            {
                // The largest bound whose product does not wrap, and the one past it.
                const std::size_t fitting = kLargest / worker_count - 1;

                EXPECT_EQ(most_turns(worker_count, BusyTurnBound::of(fitting), Opening::kStep),
                          worker_count * (fitting + 1))
                    << worker_count;
                EXPECT_EQ(most_turns(worker_count, BusyTurnBound::of(fitting + 1), Opening::kStep), kLargest)
                    << worker_count;
                EXPECT_EQ(most_turns(worker_count, BusyTurnBound::of(kLargest), Opening::kStep), kLargest)
                    << worker_count;
            }
        }

    } // namespace
} // namespace exelix
