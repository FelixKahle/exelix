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
/// What a run of workers is made of: the types it takes, `RunnableWorkers`, the parts themselves, `Run`, and the most
/// turns one can take, `most_turns`.
///
/// `Workers::run` gathers what it was handed into a `Run` and hands that to the driver of its schedule, so both
/// drivers take the same one thing, and each states what it asks of its types by the one concept.
///
/// The file uses `execution.h`, `busy_turn_bound.h`, `opening.h`, `seat.h`, `status.h` and `turn.h` of the library. The
/// drivers of a run and `workers.h` use it.

#ifndef EXELIX_TURNS_RUN_H_3FF507FF_33E3_4D9F_A19E_606FC65D6D03
#define EXELIX_TURNS_RUN_H_3FF507FF_33E3_4D9F_A19E_606FC65D6D03

#include <cstddef>
#include <limits>
#include <span>
#include <type_traits>

#include "exelix/parallel/execution.h"
#include "exelix/turns/busy_turn_bound.h"
#include "exelix/turns/opening.h"
#include "exelix/turns/seat.h"
#include "exelix/turns/status.h"
#include "exelix/turns/turn.h"

namespace exelix
{
    /// The types of a run of workers: a worker's own state, which its step writes; a shared state, an object; a step
    /// on a worker's state; and an exchange of a worker's state with the shared state.
    ///
    /// @tparam State The type of a worker's own state.
    /// @tparam Shared The type of the state the workers share.
    /// @tparam Step The type of the step.
    /// @tparam Exchange The type of the exchange.
    template<typename State, typename Shared, typename Step, typename Exchange>
    concept RunnableWorkers = WorkerState<State> && std::is_object_v<Shared> && WorkerStep<Step, State> &&
        WorkerExchange<Exchange, State, Shared>;

    /// What a run of workers is made of: where the steps run, the workers' states, the state they share, the bound
    /// on busy turns, what every worker does first, the step and the exchange.
    ///
    /// Plain data, made by `Workers::run` from what it was handed and read by the driver of the schedule.
    ///
    /// @tparam State The type of a worker's own state.
    /// @tparam Shared The type of the state the workers share.
    /// @tparam Step The type of the step.
    /// @tparam Exchange The type of the exchange.
    /// @invariant The three pointers are never null. What they point to and the states are the caller's of
    ///     `Workers::run`, outlive the run, and are read and written by the run alone while it is under way.
    template<typename State, typename Shared, typename Step, typename Exchange>
        requires(RunnableWorkers<State, Shared, Step, Exchange>)
    struct Run
    {
        /// Where the steps of the workers run, and what each turn lends its step.
        Execution execution;

        /// The workers' own states, one per worker: the state at place `i` is that of worker `i`.
        std::span<State> states;

        /// The state the workers share, which the exchanges read and write one at a time.
        Shared* shared;

        /// The busy and rouse answers the run allows before it ends as `End::kBoundPassed`.
        BusyTurnBound busy_turn_bound;

        /// What every worker does first: a step, or an exchange.
        Opening opening;

        /// The step: what a worker does on its own in one turn.
        // A step may be a plain function, and the type of a function takes no `const`: the trait leaves such a type
        // as it is, where `const Step` would write a qualifier that means nothing, which a compiler may warn of.
        std::add_const_t<Step>* step;

        /// The exchange: what a worker does with the shared state after its step.
        // Written through the trait for the reason the step is.
        std::add_const_t<Exchange>* exchange;
    };

    /// The most turns, each a step and its exchange, a run of `worker_count` workers takes under the bound
    /// `busy_turn_bound` and the opening `opening`: the number a driver's loop cannot pass. The opening exchanges
    /// are no turns.
    ///
    /// Each of the answers the bound allows gives its worker a further turn, and a rouse among them one to each of
    /// the other workers at most: `worker_count` turns per answer. Under `Opening::kStep` every worker takes a first
    /// turn besides; under `Opening::kExchange` no turn is given but by an answer.
    ///
    /// @param worker_count The number of workers of the run.
    /// @param busy_turn_bound The busy and rouse answers the run allows.
    /// @param opening What every worker does first.
    /// @return `worker_count * (busy_turn_bound.count() + 1)` under `Opening::kStep`,
    ///     `worker_count * busy_turn_bound.count()` under `Opening::kExchange`, or the largest number where that is
    ///     larger.
    [[nodiscard]] constexpr std::size_t most_turns(const std::size_t worker_count, const BusyTurnBound busy_turn_bound,
                                                   const Opening opening)
    {
        constexpr std::size_t kLargest = std::numeric_limits<std::size_t>::max();
        if (worker_count == 0)
        {
            return 0;
        }

        const std::size_t first_turns = opening == Opening::kStep ? 1 : 0;
        // Below the quotient less the first turns, the bound and the first turns times the count is at most the
        // largest number, so neither the sum nor the product wraps; the quotient is at least 1, so the difference
        // does not wrap either.
        const std::size_t busy_turns = busy_turn_bound.count();
        return busy_turns <= kLargest / worker_count - first_turns ? worker_count * (busy_turns + first_turns)
                                                                   : kLargest;
    }

    static_assert(most_turns(0, BusyTurnBound::of(9), Opening::kStep) == 0);
    static_assert(most_turns(3, BusyTurnBound::of(0), Opening::kStep) == 3);
    static_assert(most_turns(3, BusyTurnBound::of(4), Opening::kStep) == 15);
    static_assert(most_turns(3, BusyTurnBound::of(4), Opening::kExchange) == 12);
    static_assert(most_turns(1, BusyTurnBound::of(std::numeric_limits<std::size_t>::max()), Opening::kStep) ==
                  std::numeric_limits<std::size_t>::max());
    static_assert(most_turns(2, BusyTurnBound::of(std::numeric_limits<std::size_t>::max() / 2), Opening::kStep) ==
                  std::numeric_limits<std::size_t>::max());
} // namespace exelix

#endif // EXELIX_TURNS_RUN_H_3FF507FF_33E3_4D9F_A19E_606FC65D6D03
