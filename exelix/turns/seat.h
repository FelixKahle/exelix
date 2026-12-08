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
/// A worker's place in a run, `Seat`, and the seats of a run, `seats_of`.
///
/// A seat is a worker's id and the address of its state. A run makes one seat per worker and never a second, and a
/// seat cannot be copied, so whoever holds a worker's seat is the only one who can reach its state: a seat is the
/// worker's right to its next turn. It is with a turn under way, in a line for its next turn or its exchange, or
/// resting in the table.
///
/// The file uses `attributes.h`, `execution.h`, `halt.h`, `status.h`, `turn.h` and `worker_id.h` of the library, and
/// Abseil's checks. The table and the drivers of a run use it.

#ifndef EXELIX_TURNS_SEAT_H_947AD0AD_0909_4DE9_B64E_D217BC0B5D13
#define EXELIX_TURNS_SEAT_H_947AD0AD_0909_4DE9_B64E_D217BC0B5D13

#include <cstddef>
#include <memory>
#include <ranges>
#include <span>

#include "absl/log/check.h"

#include "exelix/base/attributes.h"
#include "exelix/parallel/execution.h"
#include "exelix/turns/halt.h"
#include "exelix/turns/status.h"
#include "exelix/turns/turn.h"
#include "exelix/turns/worker_id.h"

namespace exelix
{
    /// A worker's place in a run: its id, and its state, which is reached through the seat alone.
    ///
    /// It writes through its pointer, so it is movable and not copyable. A seat that was moved from is only
    /// destroyed or assigned to.
    ///
    /// @tparam State The type of a worker's own state.
    /// @invariant It points to the state of its worker among the states the run was handed, never null. The caller
    ///     of the run owns the states, which outlive the run, and nothing else reads or writes the worker's state
    ///     while the run is under way.
    template<typename State>
        requires(WorkerState<State>)
    class Seat
    {
    public:
        /// The seat of `worker`, whose state is `state`.
        ///
        /// @param worker The id of the worker.
        /// @param state The worker's own state.
        Seat(const WorkerId worker, State& state EXELIX_LIFETIME_BOUND)
            : worker_(worker)
            , state_(std::addressof(state))
        {
        }

        /// Not copyable: a worker has one seat.
        Seat(const Seat&) = delete;

        /// Not copyable: a worker has one seat.
        ///
        /// @return This seat.
        Seat& operator=(const Seat&) = delete;

        /// Moves the seat. The seat moved from is only destroyed or assigned to.
        Seat(Seat&&) noexcept = default;

        /// Moves the seat. The seat moved from is only destroyed or assigned to.
        ///
        /// @return This seat.
        Seat& operator=(Seat&&) noexcept = default;

        /// Leaves the state as it is.
        ~Seat() = default;

        /// The worker whose seat this is.
        ///
        /// @return The id of the worker.
        [[nodiscard]] WorkerId worker() const
        {
            return worker_;
        }

        /// Takes the step of one turn: calls `step` on the worker's state, with the turn of the worker.
        ///
        /// @tparam Step The type of the step.
        /// @param step The step of the run.
        /// @param execution The execution of the run, which the turn lends the step.
        /// @param halt The halt flag of the run, which the turn lets the step poll.
        template<typename Step>
            requires(WorkerStep<Step, State>)
        void take_step(const Step& step, const Execution execution, const Halt& halt)
        {
            step(*state_, Turn(worker_, execution, halt));
        }

        /// Makes the exchange of one turn: calls `exchange` on the worker's state, its id and `shared`.
        ///
        /// @tparam Shared The type of the state the workers share.
        /// @tparam Exchange The type of the exchange.
        /// @param exchange The exchange of the run.
        /// @param shared The state the workers share.
        /// @return What the worker answers.
        template<typename Shared, typename Exchange>
            requires(WorkerExchange<Exchange, State, Shared>)
        [[nodiscard]] Status make_exchange(const Exchange& exchange, Shared& shared)
        {
            return exchange(*state_, worker_, shared);
        }

    private:
        /// The id of the worker.
        WorkerId worker_;

        /// The worker's own state.
        State* state_;
    };

    /// The seats of a run, one per state, in worker order: the seat of worker `i` is that of the state at place `i`.
    ///
    /// @tparam State The type of a worker's own state.
    /// @param states The states the run was handed, which outlive the seats.
    /// @return A view that makes each seat as it is read: random access and sized. A run reads each seat once.
    template<typename State>
        requires(WorkerState<State>)
    [[nodiscard]] std::ranges::random_access_range auto seats_of(const std::span<State> states)
    {
        return std::views::iota(std::size_t{0}, states.size()) |
            std::views::transform([states](const std::size_t place)
        {
            DCHECK(place < states.size()) << "the seats of " << states.size() << " states should end before " << place;
            return Seat<State>(WorkerId{place}, states[place]);
        });
    }
} // namespace exelix

#endif // EXELIX_TURNS_SEAT_H_947AD0AD_0909_4DE9_B64E_D217BC0B5D13
