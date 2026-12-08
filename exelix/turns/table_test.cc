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

#include <array>
#include <concepts>
#include <cstddef>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "exelix/base/attributes.h"
#include "exelix/testing/counting_new.h"
#include "exelix/turns/busy_turn_bound.h"
#include "exelix/turns/halt.h"
#include "exelix/turns/opening.h"
#include "exelix/turns/seat.h"
#include "exelix/turns/status.h"
#include "exelix/turns/table.h"
#include "exelix/turns/worker_id.h"

namespace exelix
{
    namespace
    {

        using ::testing::ElementsAre;
        using ::testing::IsEmpty;

        static_assert(!std::copy_constructible<Table<int, int>>);
        static_assert(std::is_nothrow_move_constructible_v<Table<int, int>>);

        // A worker's state in these tests is the answer its next exchange gives.
        using Answer = Status;

        // The exchange of these tests: a worker answers what its state says, and the shared state counts the
        // exchanges made.
        constexpr auto kAnswerOwnState = [](Answer& answer, const WorkerId /*worker*/, int& exchanges)
        {
            ++exchanges;
            return answer;
        };

        // The ids of the workers whose seats `turns` holds, in their order.
        [[nodiscard]] std::vector<std::size_t> workers_of(const std::span<Seat<Answer>> turns)
        {
            std::vector<std::size_t> workers;
            for (const Seat<Answer>& seat : turns)
            {
                workers.push_back(seat.worker().value());
            }
            return workers;
        }

        // The seat of worker `worker` among `answers`.
        [[nodiscard]] Seat<Answer> seat_of(std::span<Answer> answers, const std::size_t worker)
        {
            return Seat<Answer>(WorkerId{worker}, answers[worker]);
        }

        TEST(TableTest, ATableIsOpenWhenItIsMade)
        {
            int exchanges = 0;
            Halt halt;

            const Table<Answer, int> table(3, BusyTurnBound::of(10), exchanges, halt);

            EXPECT_TRUE(table.is_open());
            EXPECT_FALSE(halt.is_set());
        }

        TEST(TableTest, ABusyWorkerTakesTheNextTurnItself)
        {
            std::array<Answer, 2> answers{Status::kBusy, Status::kBusy};
            int exchanges = 0;
            Halt halt;
            Table<Answer, int> table(2, BusyTurnBound::of(10), exchanges, halt);

            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 1), kAnswerOwnState)), ElementsAre(1));
            EXPECT_EQ(exchanges, 1);
            EXPECT_TRUE(table.is_open());
        }

        TEST(TableTest, AnIdleWorkerRestsAndTakesNoTurn)
        {
            std::array<Answer, 2> answers{Status::kIdle, Status::kIdle};
            int exchanges = 0;
            Halt halt;
            Table<Answer, int> table(2, BusyTurnBound::of(10), exchanges, halt);

            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 0), kAnswerOwnState)), IsEmpty());
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 1), kAnswerOwnState)), IsEmpty());

            EXPECT_TRUE(table.is_open());
            EXPECT_EQ(table.end(), End::kExhausted);
            EXPECT_FALSE(halt.is_set());
        }

        TEST(TableTest, ARouseGivesATurnToItsWorkerAndThenToTheRestingInTheOrderTheyCameToRest)
        {
            std::array<Answer, 4> answers{Status::kIdle, Status::kRouse, Status::kIdle, Status::kIdle};
            int exchanges = 0;
            Halt halt;
            Table<Answer, int> table(4, BusyTurnBound::of(10), exchanges, halt);

            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 3), kAnswerOwnState)), IsEmpty());
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 0), kAnswerOwnState)), IsEmpty());
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 2), kAnswerOwnState)), IsEmpty());

            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 1), kAnswerOwnState)), ElementsAre(1, 3, 0, 2));
        }

        TEST(TableTest, AWorkerThatWasRousedRestsNoMore)
        {
            std::array<Answer, 2> answers{Status::kIdle, Status::kRouse};
            int exchanges = 0;
            Halt halt;
            Table<Answer, int> table(2, BusyTurnBound::of(10), exchanges, halt);

            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 0), kAnswerOwnState)), IsEmpty());
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 1), kAnswerOwnState)), ElementsAre(1, 0));

            // The second rouse finds no worker resting.
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 1), kAnswerOwnState)), ElementsAre(1));
        }

        TEST(TableTest, AStopClosesTheTableAndSetsTheHaltFlag)
        {
            std::array<Answer, 2> answers{Status::kStop, Status::kBusy};
            int exchanges = 0;
            Halt halt;
            Table<Answer, int> table(2, BusyTurnBound::of(10), exchanges, halt);

            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 0), kAnswerOwnState)), IsEmpty());

            EXPECT_FALSE(table.is_open());
            EXPECT_TRUE(halt.is_set());
            EXPECT_EQ(table.end(), End::kStopped);
        }

        TEST(TableTest, AClosedTableStillMakesTheExchangeAndGivesNoTurn)
        {
            std::array<Answer, 3> answers{Status::kStop, Status::kBusy, Status::kRouse};
            int exchanges = 0;
            Halt halt;
            Table<Answer, int> table(3, BusyTurnBound::of(10), exchanges, halt);
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 0), kAnswerOwnState)), IsEmpty());

            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 1), kAnswerOwnState)), IsEmpty());
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 2), kAnswerOwnState)), IsEmpty());

            EXPECT_EQ(exchanges, 3);
            EXPECT_EQ(table.end(), End::kStopped);
        }

        TEST(TableTest, TheAnswerPastTheBoundClosesTheTable)
        {
            std::array<Answer, 2> answers{Status::kBusy, Status::kRouse};
            int exchanges = 0;
            Halt halt;
            Table<Answer, int> table(2, BusyTurnBound::of(3), exchanges, halt);

            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 0), kAnswerOwnState)), ElementsAre(0));
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 1), kAnswerOwnState)), ElementsAre(1));
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 0), kAnswerOwnState)), ElementsAre(0));
            EXPECT_TRUE(table.is_open());
            EXPECT_FALSE(halt.is_set());

            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 1), kAnswerOwnState)), IsEmpty());

            EXPECT_FALSE(table.is_open());
            EXPECT_TRUE(halt.is_set());
            EXPECT_EQ(table.end(), End::kBoundPassed);
        }

        TEST(TableTest, AnIdleAnswerAndAStopTakeNothingOfTheBound)
        {
            std::array<Answer, 3> answers{Status::kIdle, Status::kIdle, Status::kStop};
            int exchanges = 0;
            Halt halt;
            Table<Answer, int> table(3, BusyTurnBound::of(0), exchanges, halt);

            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 0), kAnswerOwnState)), IsEmpty());
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 1), kAnswerOwnState)), IsEmpty());
            EXPECT_TRUE(table.is_open());

            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 2), kAnswerOwnState)), IsEmpty());
            EXPECT_EQ(table.end(), End::kStopped);
        }

        TEST(TableTest, UnderABoundOfZeroTheFirstBusyAnswerClosesTheTable)
        {
            std::array<Answer, 2> answers{Status::kBusy, Status::kRouse};
            int exchanges = 0;
            Halt halt;
            Table<Answer, int> busy(2, BusyTurnBound::of(0), exchanges, halt);

            EXPECT_THAT(workers_of(busy.make_exchange(seat_of(answers, 0), kAnswerOwnState)), IsEmpty());

            EXPECT_EQ(busy.end(), End::kBoundPassed);
            EXPECT_TRUE(halt.is_set());

            Halt other_halt;
            Table<Answer, int> rousing(2, BusyTurnBound::of(0), exchanges, other_halt);

            EXPECT_THAT(workers_of(rousing.make_exchange(seat_of(answers, 1), kAnswerOwnState)), IsEmpty());

            EXPECT_EQ(rousing.end(), End::kBoundPassed);
            EXPECT_TRUE(other_halt.is_set());
        }

        TEST(TableTest, ARousePastTheBoundWakesNoWorker)
        {
            std::array<Answer, 3> answers{Status::kIdle, Status::kIdle, Status::kRouse};
            int exchanges = 0;
            Halt halt;
            Table<Answer, int> table(3, BusyTurnBound::of(1), exchanges, halt);
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 0), kAnswerOwnState)), IsEmpty());
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 2), kAnswerOwnState)), ElementsAre(2, 0));
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 1), kAnswerOwnState)), IsEmpty());

            // The second rouse is past the bound of one: worker 1 rests, and stays at rest.
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 2), kAnswerOwnState)), IsEmpty());

            EXPECT_FALSE(table.is_open());
            EXPECT_EQ(table.end(), End::kBoundPassed);
        }

        TEST(TableTest, AStopAfterEveryOtherWorkerRestsEndsTheRunAsStopped)
        {
            std::array<Answer, 3> answers{Status::kIdle, Status::kIdle, Status::kStop};
            int exchanges = 0;
            Halt halt;
            Table<Answer, int> table(3, BusyTurnBound::of(10), exchanges, halt);
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 0), kAnswerOwnState)), IsEmpty());
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 1), kAnswerOwnState)), IsEmpty());

            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 2), kAnswerOwnState)), IsEmpty());

            EXPECT_EQ(table.end(), End::kStopped);
            EXPECT_TRUE(halt.is_set());
        }

        TEST(TableTest, ATableThatIsMovedKeepsItsRestingWorkersAndItsBound)
        {
            std::array<Answer, 3> answers{Status::kIdle, Status::kBusy, Status::kRouse};
            int exchanges = 0;
            Halt halt;
            Table<Answer, int> table(3, BusyTurnBound::of(2), exchanges, halt);
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 0), kAnswerOwnState)), IsEmpty());
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 1), kAnswerOwnState)), ElementsAre(1));

            Table<Answer, int> moved(std::move(table));

            EXPECT_THAT(workers_of(moved.make_exchange(seat_of(answers, 2), kAnswerOwnState)), ElementsAre(2, 0));
            EXPECT_THAT(workers_of(moved.make_exchange(seat_of(answers, 1), kAnswerOwnState)), IsEmpty());
            EXPECT_EQ(moved.end(), End::kBoundPassed);
            EXPECT_EQ(exchanges, 4);
        }

        TEST(TableTest, ATableOfNoWorkerIsExhausted)
        {
            int exchanges = 0;
            Halt halt;

            const Table<Answer, int> table(0, BusyTurnBound::of(5), exchanges, halt);

            EXPECT_EQ(table.end(), End::kExhausted);
        }

        TEST(TableTest, AnExchangeAllocatesNothing)
        {
            std::array<Answer, 4> answers{Status::kIdle, Status::kRouse, Status::kIdle, Status::kBusy};
            int exchanges = 0;
            Halt halt;
            Table<Answer, int> table(4, BusyTurnBound::of(1000), exchanges, halt);
            std::size_t turns = 0;

            const testing::Allocations before = testing::allocations_on_this_thread();
            for (int pass = 0; pass < 100; ++pass)
            {
                turns += table.make_exchange(seat_of(answers, 0), kAnswerOwnState).size();
                turns += table.make_exchange(seat_of(answers, 2), kAnswerOwnState).size();
                turns += table.make_exchange(seat_of(answers, 3), kAnswerOwnState).size();
                turns += table.make_exchange(seat_of(answers, 1), kAnswerOwnState).size();
            }
            const testing::Allocations after = testing::allocations_on_this_thread();

            EXPECT_EQ(after - before, testing::Allocations{});
            EXPECT_EQ(turns, std::size_t{400});
        }

#if EXELIX_ASSERTIONS_ON
        TEST(TableDeathTest, TheEndOfAnOpenTableWithAWorkerThatDoesNotRestIsRefused)
        {
            std::array<Answer, 2> answers{Status::kIdle, Status::kBusy};
            int exchanges = 0;
            Halt halt;
            Table<Answer, int> table(2, BusyTurnBound::of(10), exchanges, halt);
            EXPECT_THAT(workers_of(table.make_exchange(seat_of(answers, 0), kAnswerOwnState)), IsEmpty());

            EXPECT_DEATH(static_cast<void>(table.end()),
                         "called `Table::end` on an open table with 1 of 2 workers resting");
        }

        TEST(TableDeathTest, FirstTurnsHandedOutForStatesOfAnotherCountAreRefused)
        {
            std::array<Answer, 3> answers{Status::kIdle, Status::kIdle, Status::kIdle};
            int exchanges = 0;
            Halt halt;
            Table<Answer, int> table(2, BusyTurnBound::of(10), exchanges, halt);
            std::vector<Seat<Answer>> first;
            first.reserve(answers.size());

            EXPECT_DEATH(table.hand_out_first_turns(std::span<Answer>(answers), Opening::kStep, kAnswerOwnState, first),
                         "called `Table::hand_out_first_turns` with 3 states, on a table of 2 workers");
        }
#endif

    } // namespace
} // namespace exelix
