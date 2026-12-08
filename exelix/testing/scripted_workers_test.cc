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
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "exelix/parallel/execution.h"
#include "exelix/testing/scripted_workers.h"
#include "exelix/turns/halt.h"
#include "exelix/turns/seat.h"
#include "exelix/turns/status.h"
#include "exelix/turns/turn.h"
#include "exelix/turns/worker_id.h"

namespace exelix::testing
{
    namespace
    {

        using ::testing::ElementsAre;

        static_assert(WorkerStep<decltype(kScriptedStep), ScriptedWorker>);
        static_assert(WorkerExchange<decltype(kScriptedExchange), ScriptedWorker, ExchangeOrder>);

        TEST(ScriptedWorkersTest, AWorkerAnswersItsScriptAndThenIdle)
        {
            std::vector<ScriptedWorker> workers = scripted_workers({{Status::kBusy, Status::kRouse}, {}});
            ExchangeOrder order;

            ASSERT_EQ(workers.size(), std::size_t{2});
            EXPECT_EQ(kScriptedExchange(workers[0], WorkerId{0}, order), Status::kBusy);
            EXPECT_EQ(kScriptedExchange(workers[1], WorkerId{1}, order), Status::kIdle);
            EXPECT_EQ(kScriptedExchange(workers[0], WorkerId{0}, order), Status::kRouse);
            EXPECT_EQ(kScriptedExchange(workers[0], WorkerId{0}, order), Status::kIdle);

            EXPECT_THAT(order, ElementsAre(0, 1, 0, 0));
            EXPECT_EQ(workers[0].exchanges, std::size_t{3});
            EXPECT_EQ(workers[1].exchanges, std::size_t{1});
        }

        TEST(ScriptedWorkersTest, AStepIsCountedAndSoIsAHaltedTurn)
        {
            std::vector<ScriptedWorker> workers = scripted_workers({{}});
            Halt halt;

            Seat<ScriptedWorker>(WorkerId{0}, workers[0]).take_step(kScriptedStep, Execution::serial(), halt);
            halt.set();
            Seat<ScriptedWorker>(WorkerId{0}, workers[0]).take_step(kScriptedStep, Execution::serial(), halt);

            EXPECT_EQ(workers[0].steps, std::size_t{2});
            EXPECT_EQ(workers[0].halted_steps, std::size_t{1});
        }

        TEST(ScriptedWorkersTest, AStepBeforeTheFirstExchangeIsCountedApart)
        {
            std::vector<ScriptedWorker> workers = scripted_workers({{}});
            ExchangeOrder order;

            kScriptedStep(workers[0], Turn::outside_run(WorkerId{0}, Execution::serial()));
            static_cast<void>(kScriptedExchange(workers[0], WorkerId{0}, order));
            kScriptedStep(workers[0], Turn::outside_run(WorkerId{0}, Execution::serial()));

            EXPECT_EQ(workers[0].steps, std::size_t{2});
            EXPECT_EQ(workers[0].steps_before_an_exchange, std::size_t{1});
        }

    } // namespace
} // namespace exelix::testing
