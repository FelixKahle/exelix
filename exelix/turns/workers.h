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
/// Workers that take turns: `Workers`, an execution and a schedule, which runs any number of workers to their end.
///
/// A worker is a state of its own. In a turn it takes a step on that state alone, beside the steps of the other
/// workers, and then makes an exchange with the state the workers share, alone: no two exchanges are made at a
/// time. What it answers in the exchange says whether it takes another turn. That is the shape of a search by
/// several walkers that share a best answer, of a race to the first result, of a tree search whose workers hand
/// each other nodes.
///
/// The file uses `attributes.h`, `execution.h`, `busy_turn_bound.h`, `opening.h`, `schedule.h`, `status.h`, `turn.h`,
/// `run.h` and the two drivers of the library. A program that runs workers uses it.

#ifndef EXELIX_TURNS_WORKERS_H_F5610916_DD26_4C8F_A2B5_DE5E87CD999E
#define EXELIX_TURNS_WORKERS_H_F5610916_DD26_4C8F_A2B5_DE5E87CD999E

#include <memory>
#include <span>
#include <type_traits>

#include "exelix/base/attributes.h"
#include "exelix/parallel/execution.h"
#include "exelix/turns/busy_turn_bound.h"
#include "exelix/turns/deterministic.h"
#include "exelix/turns/opening.h"
#include "exelix/turns/opportunistic.h"
#include "exelix/turns/run.h"
#include "exelix/turns/schedule.h"
#include "exelix/turns/status.h"
#include "exelix/turns/turn.h"

namespace exelix
{
    /// Where the steps of workers run and in which order their exchanges are made: an execution and a schedule.
    ///
    /// Trivially copyable, and handed on by value. One value runs any number of runs, one after another or, on a
    /// pool, at the same time.
    class Workers
    {
    public:
        /// The workers whose steps run on `execution` and whose exchanges are ordered by `schedule`.
        ///
        /// @param execution Where the steps run. On a pool, the pool outlives every run.
        /// @param schedule The order of the exchanges.
        constexpr Workers(const Execution execution, const Schedule schedule)
            : execution_(execution)
            , schedule_(schedule)
        {
        }

        /// Where the steps run.
        ///
        /// @return The execution the workers were made with.
        [[nodiscard]] constexpr Execution execution() const
        {
            return execution_;
        }

        /// The order of the exchanges.
        ///
        /// @return The schedule the workers were made with.
        [[nodiscard]] constexpr Schedule schedule() const
        {
            return schedule_;
        }

        /// Runs one worker per state of `states` until none has a turn, a worker stops the run, or the workers have
        /// answered busy or rouse more often than `busy_turn_bound` allows.
        ///
        /// Worker `i` is the state at place `i`. Under `Opening::kStep` every worker takes a first turn; under
        /// `Opening::kExchange` every worker first makes an exchange with no step before it, in the order of the
        /// workers' ids, and all of them are made before the first step. A turn is `step(state, turn)`,
        /// which runs beside the steps of other workers and touches the worker's own state alone, and then
        /// `exchange(state, worker, shared)`, which runs alone and is the only place the shared state is read or
        /// written. The exchange answers what the worker does next: `Status::kBusy` takes another turn,
        /// `Status::kRouse` takes another and gives every resting worker one too, `Status::kIdle` rests until a
        /// rouse, and `Status::kStop` ends the run for all.
        ///
        /// Under `Schedule::kDeterministic` the turns go in rounds and the exchanges of a round are made in the
        /// order of the workers' ids, so a run gives the same states, the same shared state and the same end on
        /// every execution. Under `Schedule::kOpportunistic` a worker exchanges as soon as its step has ended, so
        /// on more than one thread the order, and with it the result, may differ from run to run.
        ///
        /// A run allocates a few blocks of one seat per worker, a seat being an id and a pointer, before the first
        /// turn, and nothing after.
        ///
        /// @tparam States The type of the column of the workers' states.
        /// @tparam Shared The type of the state the workers share.
        /// @tparam Step The type of the step.
        /// @tparam Exchange The type of the exchange.
        /// @param states The workers' own states, one per worker, which the run writes.
        /// @param shared The state the workers share, which the exchanges write.
        /// @param busy_turn_bound The busy and rouse answers the run allows, `BusyTurnBound::of(20)`: the bound that
        ///     ends a run whose workers never rest. The answers of the opening exchanges count against it as any.
        /// @param opening What every worker does first: `Opening::kStep`, or `Opening::kExchange` where a worker
        ///     takes its first work from the shared state.
        /// @param step The step, called by several threads at a time, each call with a state of its own.
        /// @param exchange The exchange, called by one thread at a time.
        /// @return `End::kExhausted` where every worker rests, `End::kStopped` where a worker answered stop,
        ///     `End::kBoundPassed` where the bound ended the run.
        template<typename States, typename Shared, typename Step, typename Exchange>
            requires(Column<States> && RunnableWorkers<ColumnElement<States>, Shared, Step, Exchange>)
        [[nodiscard]] End run(States&& states, Shared& shared, const BusyTurnBound busy_turn_bound,
                              const Opening opening, const Step& step, const Exchange& exchange) const
        {
            const Run<ColumnElement<States>, Shared, Step, Exchange> parts{
                .execution = execution_,
                .states = std::span<ColumnElement<States>>(states),
                .shared = std::addressof(shared),
                .busy_turn_bound = busy_turn_bound,
                .opening = opening,
                .step = std::addressof(step),
                .exchange = std::addressof(exchange),
            };

            switch (schedule_)
            {
            case Schedule::kDeterministic:
                return run_deterministic(parts);
            case Schedule::kOpportunistic:
                return run_opportunistic(parts);
            }
            EXELIX_UNREACHABLE();
        }

        /// Whether two values run workers on the same execution under the same schedule.
        [[nodiscard]] friend constexpr bool operator==(const Workers&, const Workers&) = default;

    private:
        /// Where the steps run.
        Execution execution_;

        /// The order of the exchanges.
        Schedule schedule_;
    };

    static_assert(std::is_trivially_copyable_v<Workers>);
} // namespace exelix

#endif // EXELIX_TURNS_WORKERS_H_F5610916_DD26_4C8F_A2B5_DE5E87CD999E
