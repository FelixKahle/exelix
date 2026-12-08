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
/// The driver of the deterministic schedule: `run_deterministic`, which runs the workers in rounds.
///
/// In a round every worker that has a turn takes its step, the steps side by side on the run's execution; then the
/// workers of the round make their exchanges one after another, in the order of their ids. A run that opens with an
/// exchange makes one round of exchanges alone first, in the order of the ids. Nothing of that depends on
/// which thread ran which step or on which step ended first, so a run gives the same states, the same shared state
/// and the same end on every execution.
///
/// The file uses `execution.h`, `halt.h`, `run.h`, `seat.h`, `status.h` and `table.h` of the library, and Abseil's
/// checks. `workers.h` uses it.

#ifndef EXELIX_TURNS_DETERMINISTIC_H_5D11E169_CCF1_4E39_B21F_A4FA7FBAAE26
#define EXELIX_TURNS_DETERMINISTIC_H_5D11E169_CCF1_4E39_B21F_A4FA7FBAAE26

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <ranges>
#include <utility>
#include <vector>

#include "absl/log/check.h"

#include "exelix/parallel/execution.h"
#include "exelix/turns/halt.h"
#include "exelix/turns/run.h"
#include "exelix/turns/seat.h"
#include "exelix/turns/status.h"
#include "exelix/turns/table.h"

namespace exelix
{
    /// Puts `seats` in the order of their workers' ids, which a round takes its exchanges in.
    ///
    /// @tparam State The type of a worker's own state.
    /// @param seats The seats of a round, each of another worker.
    template<typename State>
        requires(WorkerState<State>)
    void sort_by_worker(std::vector<Seat<State>>& seats)
    {
        // A rouse puts the workers it woke behind its own worker, whatever their ids are.
        // A projection by a lambda, not by a pointer to a member function, through which GCC's release build warns
        // of a read past an array that its own code for a virtual member makes.
        std::ranges::sort(seats, std::ranges::less{}, [](const Seat<State>& seat)
        {
            return seat.worker();
        });
    }

    /// Runs the workers of `run` in rounds until none has a turn, a worker stops the run, or the bound is passed.
    ///
    /// A round is the steps of every worker that has a turn, as one loop of the run's execution over them, and then
    /// their exchanges in the order of the workers' ids. Under `Opening::kExchange` the run opens with the exchanges
    /// of every worker in the order of their ids, with no step before them, and the first round is of the workers
    /// those exchanges give a turn. A worker that answers busy or rouse has a turn in the next round, and so has every
    /// worker a rouse woke. The round in which a worker stops the run, or passes the bound, is made to its end: every
    /// worker of it makes its exchange, and no round follows. So no step of a deterministic run finds its turn
    /// halted.
    ///
    /// It allocates four blocks, each for one seat per worker, before the first round, and nothing in a round.
    ///
    /// @tparam State The type of a worker's own state.
    /// @tparam Shared The type of the state the workers share.
    /// @tparam Step The type of the step.
    /// @tparam Exchange The type of the exchange.
    /// @param run What the run is made of.
    /// @return How the run ended.
    template<typename State, typename Shared, typename Step, typename Exchange>
        requires(RunnableWorkers<State, Shared, Step, Exchange>)
    [[nodiscard]] End run_deterministic(const Run<State, Shared, Step, Exchange>& run)
    {
        Halt halt;
        Table<State, Shared> table(run.states.size(), run.busy_turn_bound, *run.shared, halt);

        std::vector<Seat<State>> round;
        round.reserve(run.states.size());
        table.hand_out_first_turns(run.states, run.opening, *run.exchange, round);
        sort_by_worker(round);
        std::vector<Seat<State>> next;
        next.reserve(run.states.size());

        // A round that is followed by another held a busy or a rouse answer the bound allowed, and so did the opening
        // exchanges before a first round, if the run opens with them; there are at most `busy_turn_bound.count()`
        // such answers: so many rounds have been made, at most, when a round begins.
        std::size_t rounds_made = 0;
        while (!round.empty() && table.is_open())
        {
            DCHECK(rounds_made <= run.busy_turn_bound.count())
                << "a run under a bound of " << run.busy_turn_bound << " should make no round after " << rounds_made;
            ++rounds_made;

            run.execution.for_each(round, [&run, &halt](const std::size_t /*place*/, Seat<State>& seat)
            {
                seat.take_step(*run.step, run.execution, halt);
            });

            for (Seat<State>& seat : round)
            {
                std::ranges::move(table.make_exchange(std::move(seat), *run.exchange), std::back_inserter(next));
            }
            round.clear();

            sort_by_worker(next);
            round.swap(next);
        }

        return table.end();
    }
} // namespace exelix

#endif // EXELIX_TURNS_DETERMINISTIC_H_5D11E169_CCF1_4E39_B21F_A4FA7FBAAE26
