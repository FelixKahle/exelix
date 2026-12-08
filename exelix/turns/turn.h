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
/// A turn of a worker as its step sees it, `Turn`; what a worker's own state is, `WorkerState`; and what a step
/// is, `WorkerStep`.
///
/// A step works on its worker's own state and on nothing else of the run. What it may ask of the run it asks its
/// turn: which worker it serves, where work of its own runs, and whether the run is halted. A run makes the turns of
/// its steps; a test of a step on its own hands it a turn outside a run, `Turn::outside_run`.
///
/// The file uses `attributes.h`, `execution.h`, `halt.h` and `worker_id.h` of the library. The
/// seat of a worker makes a turn for each step, and `workers.h` lends it.

#ifndef EXELIX_TURNS_TURN_H_7A04EE0A_57A1_4BA9_8C08_8AF9FB40DB37
#define EXELIX_TURNS_TURN_H_7A04EE0A_57A1_4BA9_8C08_8AF9FB40DB37

#include <concepts>
#include <memory>
#include <type_traits>

#include "exelix/base/attributes.h"
#include "exelix/parallel/execution.h"
#include "exelix/turns/halt.h"
#include "exelix/turns/worker_id.h"

namespace exelix
{
    /// A type that a worker's own state can have: an object type, not `const`, since the step of its worker writes
    /// it.
    ///
    /// @tparam State The type of a worker's own state.
    template<typename State>
    concept WorkerState = std::is_object_v<State> && !std::is_const_v<State>;

    /// A worker's place in a run, which makes the turn of each of its steps.
    ///
    /// @tparam State The type of a worker's own state.
    template<typename State>
        requires(WorkerState<State>)
    class Seat;

    // A turn outside a run points to a flag of static storage that no thread sets, which is allowed for a flag whose
    // destructor does nothing.
    static_assert(std::is_trivially_destructible_v<Halt>);

    /// A turn of a worker, as its step sees it.
    ///
    /// A step reads which worker it serves, runs work of its own on the execution of the run, and polls whether the
    /// run is halted: a run halts when a worker stops it, or when its workers pass the bound on busy turns. A step
    /// that sees the halt should end early; what it leaves is still exchanged.
    ///
    /// A run makes the turns of its steps; `outside_run` makes a turn that no run halts, so that a step can be
    /// called and tested on its own. It only reads, so it is copyable.
    ///
    /// @invariant It points to the halt flag of the run it is a turn of, never null, which the run owns and which
    ///     outlives every step of the run; or, for a turn outside a run, to a flag of static storage that is never
    ///     set. A turn of a run is used only during the step it was handed to.
    class Turn
    {
    public:
        /// The turn of `worker` outside any run: its step runs work of its own on `execution`, and the turn is
        /// never halted. For a test of a step, or a step called on its own.
        ///
        /// @param worker The worker whose turn this is.
        /// @param execution The execution work of the step runs on.
        /// @return The turn, whose `is_halted()` answers `false` for good.
        [[nodiscard]] static constexpr Turn outside_run(const WorkerId worker, const Execution execution)
        {
            return Turn(worker, execution, kNeverHalted);
        }

        /// The worker whose turn this is.
        ///
        /// @return The id of the worker.
        [[nodiscard]] constexpr WorkerId worker() const
        {
            return worker_;
        }

        /// The execution of the run, on which the step may run work of its own.
        ///
        /// @return The execution the run was started on.
        [[nodiscard]] constexpr Execution execution() const
        {
            return execution_;
        }

        /// Whether the run is halted and the step should end early.
        ///
        /// The answer may come late: a step that has seen `false` may find the run halted a moment later. One load
        /// of an atomic flag.
        ///
        /// @return `true` once the run is stopped or past its bound.
        [[nodiscard]] bool is_halted() const
        {
            return halt_->is_set();
        }

    private:
        template<typename State>
            requires(WorkerState<State>)
        friend class Seat;

        /// The turn of `worker` in a run whose steps run work of their own on `execution` and poll `halt`. Only a
        /// seat of a run makes one.
        ///
        /// @param worker The worker whose turn this is.
        /// @param execution The execution of the run.
        /// @param halt The halt flag of the run.
        constexpr Turn(const WorkerId worker, const Execution execution, const Halt& halt EXELIX_LIFETIME_BOUND)
            : worker_(worker)
            , execution_(execution)
            , halt_(std::addressof(halt))
        {
        }

        /// The flag of every turn outside a run, which no thread sets.
        static constexpr Halt kNeverHalted{};

        /// The worker whose turn this is.
        WorkerId worker_;

        /// The execution of the run.
        Execution execution_;

        /// The halt flag of the run.
        const Halt* halt_;
    };

    /// The step of a worker: called as `step(state, turn)` with the worker's own state and its turn, it does the
    /// worker's work of one turn.
    ///
    /// The steps of different workers may run at the same time, so a step is called through a reference to `const`
    /// and writes its worker's state alone. A step returns nothing: what a worker answers is the exchange's to say,
    /// and a value a step returned would be dropped.
    ///
    /// @tparam Step The type of the step.
    /// @tparam State The type of a worker's own state.
    template<typename Step, typename State>
    concept WorkerStep = std::invocable<const Step&, State&, const Turn&> &&
        std::is_void_v<std::invoke_result_t<const Step&, State&, const Turn&>>;
} // namespace exelix

#endif // EXELIX_TURNS_TURN_H_7A04EE0A_57A1_4BA9_8C08_8AF9FB40DB37
