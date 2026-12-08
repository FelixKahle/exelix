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
/// Workers for tests of a run, which answer what a script says: `ScriptedWorker`, its step and its exchange.
///
/// A test of a driver wants to say which worker answers what in which turn, and then to read which exchanges were
/// made in which order. A scripted worker answers the statuses of its script one after another and rests when the
/// script has ended; its exchange writes the worker's id into the shared state, which is the order of the exchanges.
///
/// The file uses `status.h`, `turn.h` and `worker_id.h` of the library. The tests of the drivers use it.

#ifndef EXELIX_TESTING_SCRIPTED_WORKERS_H_A66A8098_8831_42F5_8F00_3EEFD723397A
#define EXELIX_TESTING_SCRIPTED_WORKERS_H_A66A8098_8831_42F5_8F00_3EEFD723397A

#include <cstddef>
#include <initializer_list>
#include <vector>

#include "exelix/turns/status.h"
#include "exelix/turns/turn.h"
#include "exelix/turns/worker_id.h"

namespace exelix::testing
{
    /// A worker that answers what its script says, exchange by exchange, and counts its steps and exchanges.
    struct ScriptedWorker
    {
        /// Whether two workers have the same script and have taken the same steps and exchanges.
        [[nodiscard]] friend bool operator==(const ScriptedWorker&, const ScriptedWorker&) = default;

        /// What the worker answers in its exchanges, in their order. After the last it answers idle.
        std::vector<Status> answers;

        /// The number of steps the worker has taken.
        std::size_t steps = 0;

        /// The number of exchanges the worker has made.
        std::size_t exchanges = 0;

        /// The number of steps that found their turn halted.
        std::size_t halted_steps = 0;

        /// The number of steps taken before the worker's first exchange.
        std::size_t steps_before_an_exchange = 0;
    };

    /// The ids of the workers in the order their exchanges were made: the shared state of scripted workers.
    using ExchangeOrder = std::vector<std::size_t>;

    /// One worker per script, in the order of the scripts.
    ///
    /// @param scripts The answers of each worker.
    /// @return The workers, none of which has taken a step.
    [[nodiscard]] inline std::vector<ScriptedWorker>
    scripted_workers(const std::initializer_list<std::vector<Status>> scripts)
    {
        std::vector<ScriptedWorker> workers;
        workers.reserve(scripts.size());
        for (const std::vector<Status>& answers : scripts)
        {
            workers.push_back(ScriptedWorker{
                .answers = answers,
            });
        }
        return workers;
    }

    /// The step of a scripted worker: it counts the step, whether the turn was halted, and whether no exchange came
    /// before it.
    inline constexpr auto kScriptedStep = [](ScriptedWorker& worker, const Turn& turn)
    {
        ++worker.steps;
        if (worker.exchanges == 0)
        {
            ++worker.steps_before_an_exchange;
        }
        if (turn.is_halted())
        {
            ++worker.halted_steps;
        }
    };

    /// The exchange of a scripted worker: it writes the worker's id behind the ids in `order` and answers the next
    /// status of the script, or idle after the last.
    inline constexpr auto kScriptedExchange = [](ScriptedWorker& worker, const WorkerId id, ExchangeOrder& order)
    {
        order.push_back(id.value());
        const Status answer =
            worker.exchanges < worker.answers.size() ? worker.answers[worker.exchanges] : Status::kIdle;
        ++worker.exchanges;
        return answer;
    };
} // namespace exelix::testing

#endif // EXELIX_TESTING_SCRIPTED_WORKERS_H_A66A8098_8831_42F5_8F00_3EEFD723397A
