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

/// @file
/// The table of a run: `Table`, which hands out the first turns, makes the exchanges one at a time, keeps the resting
/// workers in the order they came to rest, and counts busy turns against the bound.
///
/// Both drivers of a run open it and make their exchanges through the table, so what an opening and an answer mean is
/// written once: which seats take a first turn, which take a turn after an answer, when the run is closed, and how it
/// ended.
///
/// The file uses `attributes.h`, `busy_turn_bound.h`, `halt.h`, `opening.h`, `seat.h` and `status.h` of the library,
/// and Abseil's checks. The drivers of a run use it.

#ifndef EXELIX_TURNS_TABLE_H_9CA50EC1_90E4_4DE4_BAFC_3C981B978940
#define EXELIX_TURNS_TABLE_H_9CA50EC1_90E4_4DE4_BAFC_3C981B978940

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "absl/log/check.h"

#include "exelix/base/attributes.h"
#include "exelix/turns/busy_turn_bound.h"
#include "exelix/turns/halt.h"
#include "exelix/turns/opening.h"
#include "exelix/turns/seat.h"
#include "exelix/turns/status.h"

namespace exelix
{
    /// A line of seats the first turns of a run are handed to, at its back: a `std::vector` or a `BoundedQueue` of
    /// seats.
    ///
    /// @tparam Seats The type of the line.
    /// @tparam State The type of a worker's own state.
    template<typename Seats, typename State>
    concept SeatLine =
        WorkerState<State> && requires(Seats& seats, Seat<State> seat) { seats.push_back(std::move(seat)); };

    /// Makes the exchanges of a run, one at a time, and decides which seats take the first turns and which take a
    /// turn after each exchange.
    ///
    /// The table is open until a worker stops the run or the workers pass the bound on busy turns. A table that is
    /// closed has set the halt flag of the run and gives no seat a turn. Its room is taken when it is made: an
    /// exchange allocates nothing of the table's own.
    ///
    /// It writes through its pointers, so it is movable and not copyable.
    ///
    /// @tparam State The type of a worker's own state.
    /// @tparam Shared The type of the state the workers share.
    /// @invariant It points to the shared state and to the halt flag of its run, neither null. The caller of the
    ///     run owns the shared state and the run its flag; both outlive the table. Nothing else reads or writes the
    ///     shared state while the run is under way, and one thread at a time uses the table.
    template<typename State, typename Shared>
        requires(WorkerState<State> && std::is_object_v<Shared>)
    class Table
    {
    public:
        /// The open table of a run of `worker_count` workers that may answer busy or rouse as often as
        /// `busy_turn_bound` allows. Two blocks are allocated, each for `worker_count` seats.
        ///
        /// @param worker_count The number of workers of the run.
        /// @param busy_turn_bound The busy and rouse answers the run allows.
        /// @param shared The state the workers share, which each exchange is handed.
        /// @param halt The halt flag of the run, which the table sets when it closes.
        Table(const std::size_t worker_count, const BusyTurnBound busy_turn_bound, Shared& shared EXELIX_LIFETIME_BOUND,
              Halt& halt EXELIX_LIFETIME_BOUND)
            : shared_(std::addressof(shared))
            , halt_(std::addressof(halt))
            , worker_count_(worker_count)
            , busy_turns_left_(busy_turn_bound.count())
        {
            resting_.reserve(worker_count);
            turns_.reserve(worker_count);
        }

        /// Not copyable: it writes through its pointers.
        Table(const Table&) = delete;

        /// Not copyable: it writes through its pointers.
        ///
        /// @return This table.
        Table& operator=(const Table&) = delete;

        /// Moves the table. The table moved from is only destroyed or assigned to.
        Table(Table&&) noexcept = default;

        /// Moves the table. The table moved from is only destroyed or assigned to.
        ///
        /// @return This table.
        Table& operator=(Table&&) noexcept = default;

        /// Leaves the shared state and the flag as they are.
        ~Table() = default;

        /// Whether the table still gives turns: no worker has stopped the run, and the bound is not passed.
        ///
        /// @return `true` until the table closes.
        [[nodiscard]] bool is_open() const
        {
            return standing_ == Standing::kOpen;
        }

        /// Hands the seats that take the first turns of the run, in their order, to the back of `first`.
        ///
        /// Under `Opening::kStep` that is the seat of every worker, in the order of the workers' ids. Under
        /// `Opening::kExchange` the table first makes the exchange of every worker, in the order of their ids, each
        /// as `make_exchange` makes it, and hands over the seats those exchanges give a turn, in the order they are
        /// given: every worker makes its opening exchange, also after one has stopped the run.
        ///
        /// @tparam Exchange The type of the exchange.
        /// @tparam Seats The type of the line the seats are handed to.
        /// @param states The states of the run, one per worker of the table.
        /// @param opening What every worker does first.
        /// @param exchange The exchange of the run.
        /// @param first The line of seats, which has room for one seat per worker.
        /// @pre `states` holds one state per worker of the table.
        template<typename Exchange, typename Seats>
            requires(WorkerExchange<Exchange, State, Shared> && SeatLine<Seats, State>)
        void hand_out_first_turns(const std::span<State> states, const Opening opening, const Exchange& exchange,
                                  Seats& first)
        {
            DCHECK(states.size() == worker_count_) << "called `Table::hand_out_first_turns` with " << states.size()
                                                   << " states, on a table of " << worker_count_ << " workers";

            switch (opening)
            {
            case Opening::kStep:
                for (Seat<State> seat : seats_of(states))
                {
                    first.push_back(std::move(seat));
                }
                return;
            case Opening::kExchange:
                for (Seat<State> seat : seats_of(states))
                {
                    for (Seat<State>& turn : make_exchange(std::move(seat), exchange))
                    {
                        first.push_back(std::move(turn));
                    }
                }
                return;
            }
            EXELIX_UNREACHABLE();
        }

        /// Makes the exchange of `seat` and returns the seats that take a turn after it: the worker that exchanged,
        /// if it goes on, then the workers its rouse woke, in the order they came to rest.
        ///
        /// A busy or a rouse answer takes one busy turn of the bound; the answer past the bound closes the table. An
        /// idle answer puts the seat to rest in the table, and a stop closes the table. On a closed table the
        /// exchange is still made, and its answer does nothing. A seat that is given no turn and does not rest is
        /// gone: its worker takes no part any more.
        ///
        /// @tparam Exchange The type of the exchange.
        /// @param seat The seat of the worker whose step has ended.
        /// @param exchange The exchange of the run.
        /// @return The seats that take a turn, each to be moved out; lent from the table until its next exchange.
        template<typename Exchange>
            requires(WorkerExchange<Exchange, State, Shared>)
        [[nodiscard]] std::span<Seat<State>> make_exchange(Seat<State> seat,
                                                           const Exchange& exchange) EXELIX_LIFETIME_BOUND
        {
            const Status status = seat.make_exchange(exchange, *shared_);

            turns_.clear();
            if (is_open())
            {
                settle(std::move(seat), status);
            }
            return turns_;
        }

        /// How the run ended, once no seat takes a turn any more.
        ///
        /// @return `End::kStopped` or `End::kBoundPassed` for a closed table, as it was closed; `End::kExhausted`
        ///     for an open one.
        /// @pre The table is closed, or every worker of the run rests in it.
        [[nodiscard]] End end() const
        {
            switch (standing_)
            {
            case Standing::kStopped:
                return End::kStopped;
            case Standing::kBoundPassed:
                return End::kBoundPassed;
            case Standing::kOpen:
                DCHECK(resting_.size() == worker_count_)
                    << "called `Table::end` on an open table with " << resting_.size() << " of " << worker_count_
                    << " workers resting";
                return End::kExhausted;
            }
            EXELIX_UNREACHABLE();
        }

    private:
        /// Whether the table gives turns, and why it does not.
        enum class Standing
        {
            /// The table gives turns.
            kOpen,

            /// A worker answered stop.
            kStopped,

            /// The workers answered busy or rouse more often than the bound allows.
            kBoundPassed,
        };

        /// Gives `seat` its place after the answer `status`, on an open table: a turn, with the turns of the workers
        /// a rouse wakes; a rest; or none, and the table closes.
        ///
        /// @param seat The seat of the worker that exchanged.
        /// @param status What the worker answered.
        /// @pre The table is open.
        void settle(Seat<State> seat, const Status status)
        {
            DCHECK(is_open()) << "called `Table::settle` on a closed table";

            switch (status)
            {
            case Status::kBusy:
            case Status::kRouse:
                if (busy_turns_left_ == 0)
                {
                    close(Standing::kBoundPassed);
                    return;
                }
                --busy_turns_left_;
                turns_.push_back(std::move(seat));
                if (status == Status::kRouse)
                {
                    std::ranges::move(resting_, std::back_inserter(turns_));
                    resting_.clear();
                }
                return;
            case Status::kIdle:
                resting_.push_back(std::move(seat));
                return;
            case Status::kStop:
                close(Standing::kStopped);
                return;
            }
            EXELIX_UNREACHABLE();
        }

        /// Closes the table as `closed` and sets the halt flag of the run.
        ///
        /// @param closed Why the table gives no more turns.
        /// @pre The table is open.
        /// @pre `closed` is not `kOpen`.
        void close(const Standing closed)
        {
            DCHECK(is_open()) << "called `Table::close` on a closed table";
            DCHECK(closed != Standing::kOpen) << "called `Table::close` to close a table as open";

            standing_ = closed;
            halt_->set();
        }

        /// The state the workers share.
        Shared* shared_;

        /// The halt flag of the run.
        Halt* halt_;

        /// The number of workers of the run.
        std::size_t worker_count_;

        /// The busy and rouse answers the bound still allows.
        std::size_t busy_turns_left_;

        /// Whether the table gives turns, and why it does not.
        Standing standing_ = Standing::kOpen;

        /// The seats of the workers that rest, in the order they came to rest.
        std::vector<Seat<State>> resting_;

        /// The seats the last exchange gave a turn, of which the caller has moved out those it took.
        std::vector<Seat<State>> turns_;
    };
} // namespace exelix

#endif // EXELIX_TURNS_TABLE_H_9CA50EC1_90E4_4DE4_BAFC_3C981B978940
