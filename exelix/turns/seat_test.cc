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
#include <cstdint>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

#include "exelix/parallel/execution.h"
#include "exelix/turns/halt.h"
#include "exelix/turns/seat.h"
#include "exelix/turns/status.h"
#include "exelix/turns/turn.h"
#include "exelix/turns/worker_id.h"

namespace exelix
{
    namespace
    {

        static_assert(!std::copy_constructible<Seat<int>>);
        static_assert(std::is_nothrow_move_constructible_v<Seat<int>>);
        static_assert(std::is_nothrow_move_assignable_v<Seat<int>>);
        static_assert(std::movable<Seat<int>>);

        // Whether a worker of state `State` has a seat.
        template<typename State>
        concept Seated = requires { typename Seat<State>; };

        static_assert(Seated<int>);
        static_assert(Seated<std::vector<int>>);
        static_assert(!Seated<const int>);
        static_assert(!Seated<int&>);
        static_assert(!Seated<void>);

        static_assert(std::ranges::random_access_range<decltype(seats_of(std::span<int>()))>);
        static_assert(std::ranges::sized_range<decltype(seats_of(std::span<int>()))>);
        static_assert(std::same_as<std::ranges::range_reference_t<decltype(seats_of(std::span<int>()))>, Seat<int>>);

        TEST(SeatTest, ASeatNamesItsWorker)
        {
            int state = 0;

            const Seat<int> seat(WorkerId{6}, state);

            EXPECT_EQ(seat.worker(), WorkerId{6});
        }

        TEST(SeatTest, AStepIsCalledOnTheStateWithTheTurnOfTheWorker)
        {
            int state = 10;
            Halt halt;
            halt.set();
            Seat<int> seat(WorkerId{2}, state);
            WorkerId stepped{99};
            bool was_halted = false;
            bool was_serial = false;

            seat.take_step([&stepped, &was_halted, &was_serial](int& own, const Turn& turn)
            {
                own += 5;
                stepped = turn.worker();
                was_halted = turn.is_halted();
                was_serial = turn.execution().is_serial();
            }, Execution::serial(), halt);

            EXPECT_EQ(state, 15);
            EXPECT_EQ(stepped, WorkerId{2});
            EXPECT_TRUE(was_halted);
            EXPECT_TRUE(was_serial);
        }

        TEST(SeatTest, AnExchangeIsCalledOnTheStateTheIdAndTheSharedState)
        {
            int state = 3;
            std::int64_t shared = 100;
            Seat<int> seat(WorkerId{7}, state);
            WorkerId exchanged{99};

            const Status status = seat.make_exchange([&exchanged](int& own, const WorkerId worker, std::int64_t& all)
            {
                all += own;
                own = 0;
                exchanged = worker;
                return Status::kRouse;
            }, shared);

            EXPECT_EQ(status, Status::kRouse);
            EXPECT_EQ(shared, 103);
            EXPECT_EQ(state, 0);
            EXPECT_EQ(exchanged, WorkerId{7});
        }

        TEST(SeatTest, ASeatThatIsMovedKeepsItsWorkerAndItsState)
        {
            int state = 1;
            const Halt halt;
            Seat<int> seat(WorkerId{1}, state);

            Seat<int> moved(std::move(seat));
            moved.take_step([](int& own, const Turn& /*turn*/)
            {
                own = 2;
            }, Execution::serial(), halt);

            EXPECT_EQ(moved.worker(), WorkerId{1});
            EXPECT_EQ(state, 2);
        }

        TEST(SeatTest, TheSeatsOfARunAreOnePerStateInTheOrderOfTheStates)
        {
            std::array<int, 3> states{0, 0, 0};
            const Halt halt;
            std::size_t place = 0;

            for (Seat<int> seat : seats_of(std::span<int>(states)))
            {
                EXPECT_EQ(seat.worker(), WorkerId{place});
                seat.take_step([](int& own, const Turn& turn)
                {
                    own = static_cast<int>(turn.worker().value()) + 40;
                }, Execution::serial(), halt);
                ++place;
            }

            EXPECT_EQ(place, std::size_t{3});
            EXPECT_EQ(states[0], 40);
            EXPECT_EQ(states[1], 41);
            EXPECT_EQ(states[2], 42);
            EXPECT_TRUE(std::ranges::empty(seats_of(std::span<int>())));
        }

    } // namespace
} // namespace exelix
