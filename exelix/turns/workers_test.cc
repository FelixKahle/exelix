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
#include <list>
#include <span>
#include <type_traits>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "exelix/parallel/execution.h"
#include "exelix/pool/thread_count.h"
#include "exelix/pool/thread_pool.h"
#include "exelix/testing/executions.h"
#include "exelix/testing/scripted_workers.h"
#include "exelix/turns/busy_turn_bound.h"
#include "exelix/turns/opening.h"
#include "exelix/turns/schedule.h"
#include "exelix/turns/status.h"
#include "exelix/turns/turn.h"
#include "exelix/turns/worker_id.h"
#include "exelix/turns/workers.h"

namespace exelix
{
    namespace
    {

        using ::testing::ElementsAre;

        static_assert(std::is_trivially_copyable_v<Workers>);
        static_assert(!std::default_initializable<Workers>);
        static_assert(Workers(Execution::serial(), Schedule::kDeterministic).schedule() == Schedule::kDeterministic);
        static_assert(Workers(Execution::serial(), Schedule::kOpportunistic).execution().is_serial());
        static_assert(Workers(Execution::serial(), Schedule::kDeterministic) !=
                      Workers(Execution::serial(), Schedule::kOpportunistic));

        // Whether workers run on states of `States` and a shared state of `Shared` under a bound of `Bound`, opening
        // with `OpeningType`, with `Step` and `Exchange`.
        template<typename States, typename Shared, typename Step, typename Exchange, typename Bound = BusyTurnBound,
                 typename OpeningType = Opening>
        concept Runs = requires(const Workers workers, States states, Shared& shared, Bound bound, OpeningType opening,
                                Step step, Exchange exchange) {
            { workers.run(static_cast<States>(states), shared, bound, opening, step, exchange) } -> std::same_as<End>;
        };

        using IntStep = decltype([](int&, const Turn&)
        {
        });
        using IntExchange = decltype([](int&, WorkerId, std::int64_t&)
        {
            return Status::kIdle;
        });
        using DoubleStep = decltype([](double&, const Turn&)
        {
        });
        using NumberExchange = decltype([](int&, WorkerId, std::int64_t&)
        {
            return 0;
        });
        using OtherSharedExchange = decltype([](int&, WorkerId, double&)
        {
            return Status::kIdle;
        });

        static_assert(Runs<std::vector<int>&, std::int64_t, IntStep, IntExchange>);
        static_assert(Runs<std::array<int, 4>&, std::int64_t, IntStep, IntExchange>);
        static_assert(Runs<std::span<int>, std::int64_t, IntStep, IntExchange>);
        static_assert(!Runs<const std::vector<int>&, std::int64_t, IntStep, IntExchange>);
        static_assert(!Runs<std::vector<int>, std::int64_t, IntStep, IntExchange>);
        static_assert(!Runs<std::list<int>&, std::int64_t, IntStep, IntExchange>);
        static_assert(!Runs<std::vector<int>&, std::int64_t, DoubleStep, IntExchange>);
        static_assert(!Runs<std::vector<int>&, std::int64_t, IntStep, NumberExchange>);
        static_assert(!Runs<std::vector<int>&, std::int64_t, IntStep, OtherSharedExchange>);
        static_assert(!Runs<std::vector<int>&, std::int64_t, IntExchange, IntStep>);
        static_assert(Runs<std::vector<int>&, std::int64_t, IntStep, IntExchange, const BusyTurnBound&>);
        static_assert(!Runs<std::vector<int>&, std::int64_t, IntStep, IntExchange, std::size_t>);
        static_assert(!Runs<std::vector<int>&, std::int64_t, IntStep, IntExchange, int>);
        static_assert(!Runs<std::vector<int>&, std::int64_t, IntStep, IntExchange, BusyTurnBound, bool>);
        static_assert(!Runs<std::vector<int>&, std::int64_t, IntStep, IntExchange, BusyTurnBound, int>);
        static_assert(!Runs<std::vector<int>&, std::int64_t, IntExchange, IntStep, BusyTurnBound, Opening>);

        // A step and an exchange that are plain functions.
        void count_step(int& steps, const Turn& /*turn*/)
        {
            ++steps;
        }

        [[nodiscard]] Status add_to_total(const int& steps, const WorkerId /*worker*/, int& total)
        {
            total += 1;
            return steps < 3 ? Status::kBusy : Status::kIdle;
        }

        TEST(WorkersTest, WorkersHoldTheirExecutionAndTheirSchedule)
        {
            ThreadPool pool(ThreadCount::of(2));

            const Workers workers(Execution::on(pool), Schedule::kOpportunistic);

            EXPECT_EQ(workers.execution(), Execution::on(pool));
            EXPECT_EQ(workers.schedule(), Schedule::kOpportunistic);
            EXPECT_EQ(workers, Workers(Execution::on(pool), Schedule::kOpportunistic));
            EXPECT_NE(workers, Workers(Execution::serial(), Schedule::kOpportunistic));
        }

        TEST(WorkersTest, TheScheduleDecidesTheOrderOfTheExchanges)
        {
            // In rounds the roused worker 0 exchanges before worker 1 again; in a line it stands behind it.
            const auto order_under = [](const Schedule schedule)
            {
                std::vector<testing::ScriptedWorker> workers =
                    testing::scripted_workers({{}, {Status::kRouse}, {Status::kBusy}});
                testing::ExchangeOrder order;

                const End end = Workers(Execution::serial(), schedule)
                                    .run(workers, order, BusyTurnBound::of(10), Opening::kStep, testing::kScriptedStep,
                                         testing::kScriptedExchange);

                EXPECT_EQ(end, End::kExhausted);
                return order;
            };

            EXPECT_THAT(order_under(Schedule::kDeterministic), ElementsAre(0, 1, 2, 0, 1, 2));
            EXPECT_THAT(order_under(Schedule::kOpportunistic), ElementsAre(0, 1, 2, 1, 0, 2));
        }

        TEST(WorkersTest, ARunTakesItsStatesFromAnyColumnAndItsWorkFromPlainFunctions)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                for (const Schedule schedule : {Schedule::kDeterministic, Schedule::kOpportunistic})
                {
                    const Workers workers(execution, schedule);
                    std::vector<int> in_a_vector(5, 0);
                    std::array<int, 5> in_an_array{};
                    std::array<int, 5> behind_a_span{};
                    int total = 0;

                    EXPECT_EQ(workers.run(in_a_vector, total, BusyTurnBound::of(100), Opening::kStep, count_step,
                                          add_to_total),
                              End::kExhausted);
                    EXPECT_EQ(workers.run(in_an_array, total, BusyTurnBound::of(100), Opening::kStep, count_step,
                                          add_to_total),
                              End::kExhausted);
                    EXPECT_EQ(workers.run(std::span<int>(behind_a_span), total, BusyTurnBound::of(100), Opening::kStep,
                                          count_step, add_to_total),
                              End::kExhausted);

                    EXPECT_THAT(in_a_vector, ElementsAre(3, 3, 3, 3, 3)) << execution << ", " << schedule;
                    EXPECT_THAT(in_an_array, ElementsAre(3, 3, 3, 3, 3)) << execution << ", " << schedule;
                    EXPECT_THAT(behind_a_span, ElementsAre(3, 3, 3, 3, 3)) << execution << ", " << schedule;
                    EXPECT_EQ(total, 45) << execution << ", " << schedule;
                }
            }
        }

        TEST(WorkersTest, ARunEndsAsItsWorkersAnswer)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                for (const Schedule schedule : {Schedule::kDeterministic, Schedule::kOpportunistic})
                {
                    const Workers workers(execution, schedule);
                    std::array<int, 3> states{};
                    int shared = 0;
                    const auto answering = [](const Status answer)
                    {
                        return [answer](int& /*state*/, const WorkerId /*worker*/, int& /*all*/)
                        {
                            return answer;
                        };
                    };

                    EXPECT_EQ(workers.run(states, shared, BusyTurnBound::of(10), Opening::kStep, count_step,
                                          answering(Status::kIdle)),
                              End::kExhausted)
                        << execution << ", " << schedule;
                    EXPECT_EQ(workers.run(states, shared, BusyTurnBound::of(10), Opening::kStep, count_step,
                                          answering(Status::kStop)),
                              End::kStopped)
                        << execution << ", " << schedule;
                    EXPECT_EQ(workers.run(states, shared, BusyTurnBound::of(10), Opening::kStep, count_step,
                                          answering(Status::kBusy)),
                              End::kBoundPassed)
                        << execution << ", " << schedule;
                    EXPECT_EQ(workers.run(states, shared, BusyTurnBound::of(10), Opening::kStep, count_step,
                                          answering(Status::kRouse)),
                              End::kBoundPassed)
                        << execution << ", " << schedule;
                }
            }
        }

        TEST(WorkersTest, OneValueRunsSeveralRunsAtATimeOnOnePool)
        {
            ThreadPool pool(ThreadCount::of(4));
            const Execution execution = Execution::on(pool);

            for (const Schedule schedule : {Schedule::kDeterministic, Schedule::kOpportunistic})
            {
                const Workers workers(execution, schedule);
                std::array<std::array<int, 4>, 6> states{};
                std::array<int, 6> totals{};

                execution.for_each(states, [&workers, &totals](const std::size_t run, std::array<int, 4>& of_run)
                {
                    EXPECT_EQ(workers.run(of_run, totals[run], BusyTurnBound::of(100), Opening::kStep, count_step,
                                          add_to_total),
                              End::kExhausted);
                });

                for (std::size_t run = 0; run < states.size(); ++run)
                {
                    EXPECT_THAT(states[run], ElementsAre(3, 3, 3, 3)) << schedule;
                    EXPECT_EQ(totals[run], 12) << schedule;
                }
            }
        }


        TEST(WorkersTest, AnOpeningExchangeComesBeforeEveryStepUnderEitherSchedule)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                for (const Schedule schedule : {Schedule::kDeterministic, Schedule::kOpportunistic})
                {
                    std::vector<testing::ScriptedWorker> workers =
                        testing::scripted_workers({{Status::kBusy}, {}, {Status::kBusy}});
                    testing::ExchangeOrder order;

                    const End end = Workers(execution, schedule)
                                        .run(workers, order, BusyTurnBound::of(10), Opening::kExchange,
                                             testing::kScriptedStep, testing::kScriptedExchange);

                    EXPECT_EQ(end, End::kExhausted) << execution << ", " << schedule;
                    EXPECT_EQ(workers[0].steps, std::size_t{1}) << execution << ", " << schedule;
                    EXPECT_EQ(workers[1].steps, std::size_t{0}) << execution << ", " << schedule;
                    EXPECT_EQ(workers[2].steps, std::size_t{1}) << execution << ", " << schedule;
                    for (const testing::ScriptedWorker& worker : workers)
                    {
                        EXPECT_EQ(worker.steps_before_an_exchange, std::size_t{0}) << execution << ", " << schedule;
                    }
                }
            }
        }
    } // namespace
} // namespace exelix
