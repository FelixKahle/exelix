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

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "exelix/parallel/execution.h"
#include "exelix/pool/thread_count.h"
#include "exelix/pool/thread_pool.h"
#include "exelix/testing/bounded_wait.h"
#include "exelix/testing/counting_new.h"
#include "exelix/testing/executions.h"
#include "exelix/testing/scripted_workers.h"
#include "exelix/turns/busy_turn_bound.h"
#include "exelix/turns/opening.h"
#include "exelix/turns/opportunistic.h"
#include "exelix/turns/run.h"
#include "exelix/turns/status.h"
#include "exelix/turns/turn.h"
#include "exelix/turns/worker_id.h"

namespace exelix
{
    namespace
    {

        using ::testing::ElementsAre;
        using ::testing::IsEmpty;

        constexpr Status kBusy = Status::kBusy;
        constexpr Status kRouse = Status::kRouse;
        constexpr Status kStop = Status::kStop;
        constexpr Status kIdle = Status::kIdle;

        // How long a test waits for another thread before it fails: far above what a thread needs to arrive.
        constexpr std::chrono::milliseconds kArrivalBound(30'000);

        using ScriptedDesk = Desk<testing::ScriptedWorker, testing::ExchangeOrder, decltype(testing::kScriptedStep),
                                  decltype(testing::kScriptedExchange)>;

        static_assert(!std::copy_constructible<ScriptedDesk>);
        static_assert(!std::move_constructible<ScriptedDesk>);

        // What a run of scripted workers left.
        struct Scripted
        {
            End end;
            std::vector<testing::ScriptedWorker> workers;
            testing::ExchangeOrder order;
        };

        // Runs `workers` first come, first served on `execution`, under a bound of `busy_turn_bound`.
        [[nodiscard]] Scripted run_scripted(const Execution execution, std::vector<testing::ScriptedWorker> workers,
                                            const BusyTurnBound busy_turn_bound, const Opening opening)
        {
            testing::ExchangeOrder order;
            const exelix::Run<testing::ScriptedWorker, testing::ExchangeOrder, decltype(testing::kScriptedStep),
                              decltype(testing::kScriptedExchange)>
                run{
                    .execution = execution,
                    .states = std::span<testing::ScriptedWorker>(workers),
                    .shared = std::addressof(order),
                    .busy_turn_bound = busy_turn_bound,
                    .opening = opening,
                    .step = std::addressof(testing::kScriptedStep),
                    .exchange = std::addressof(testing::kScriptedExchange),
            };
            const End end = run_opportunistic(run);

            return Scripted{
                .end = end,
                .workers = std::move(workers),
                .order = std::move(order),
            };
        }

        TEST(OpportunisticTest, OnOneThreadTheWorkersTakeTheirTurnsInALine)
        {
            ThreadPool one(ThreadCount::one());

            for (const Execution execution : {Execution::serial(), Execution::on(one)})
            {
                const Scripted run = run_scripted(execution, testing::scripted_workers({{}, {kRouse}, {kBusy}}),
                                                  BusyTurnBound::of(10), Opening::kStep);

                // Worker 1 rouses worker 0 and goes to the back of the line before it; worker 2 stood in the line
                // already.
                EXPECT_EQ(run.end, End::kExhausted) << execution;
                EXPECT_THAT(run.order, ElementsAre(0, 1, 2, 1, 0, 2)) << execution;
            }
        }

        TEST(OpportunisticTest, OneWorkerTakesItsTurnsInALineOnAnyExecution)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted run = run_scripted(execution, testing::scripted_workers({{kBusy, kRouse, kBusy}}),
                                                  BusyTurnBound::of(10), Opening::kStep);

                EXPECT_EQ(run.end, End::kExhausted) << execution;
                EXPECT_THAT(run.order, ElementsAre(0, 0, 0, 0)) << execution;
            }
        }

        TEST(OpportunisticTest, InALineAStopEndsTheRunAtOnce)
        {
            const Scripted run =
                run_scripted(Execution::serial(), testing::scripted_workers({{kBusy}, {kStop}, {kBusy}}),
                             BusyTurnBound::of(10), Opening::kStep);

            // Worker 2 stands in the line when worker 1 stops the run, and takes no step.
            EXPECT_EQ(run.end, End::kStopped);
            EXPECT_THAT(run.order, ElementsAre(0, 1));
            EXPECT_EQ(run.workers[2].steps, std::size_t{0});
        }

        TEST(OpportunisticTest, InALineTheAnswerPastTheBoundEndsTheRun)
        {
            const std::vector<Status> always_busy(100, kBusy);

            const Scripted run =
                run_scripted(Execution::serial(), testing::scripted_workers({always_busy, always_busy}),
                             BusyTurnBound::of(3), Opening::kStep);

            EXPECT_EQ(run.end, End::kBoundPassed);
            EXPECT_THAT(run.order, ElementsAre(0, 1, 0, 1));
        }

        TEST(OpportunisticTest, ARunOfNoWorkerIsExhausted)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted run = run_scripted(execution, {}, BusyTurnBound::of(10), Opening::kStep);

                EXPECT_EQ(run.end, End::kExhausted) << execution;
                EXPECT_THAT(run.order, IsEmpty()) << execution;
            }
        }

        TEST(OpportunisticTest, EveryWorkerTakesTheTurnsOfItsScriptOnEveryExecution)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                for (int repetition = 0; repetition < 20; ++repetition)
                {
                    std::vector<testing::ScriptedWorker> workers;
                    std::size_t busy_turns = 0;
                    for (std::size_t worker = 0; worker < 11; ++worker)
                    {
                        workers.push_back(testing::ScriptedWorker{
                            .answers = std::vector<Status>(3 * worker, kBusy),
                        });
                        busy_turns += 3 * worker;
                    }

                    const Scripted run =
                        run_scripted(execution, std::move(workers), BusyTurnBound::of(busy_turns), Opening::kStep);

                    // No worker rouses another, so each makes one exchange per answer of its script and one more.
                    EXPECT_EQ(run.end, End::kExhausted) << execution;
                    EXPECT_EQ(run.order.size(), busy_turns + 11) << execution;
                    for (std::size_t worker = 0; worker < run.workers.size(); ++worker)
                    {
                        EXPECT_EQ(run.workers[worker].steps, 3 * worker + 1) << execution << ", worker " << worker;
                        EXPECT_EQ(run.workers[worker].exchanges, 3 * worker + 1) << execution << ", worker " << worker;
                    }
                }
            }
        }

        // A worker of the tests below: the steps it has taken and the exchanges it has made.
        struct Counter
        {
            std::size_t steps = 0;
            std::size_t exchanges = 0;
        };

        TEST(OpportunisticTest, NoTwoExchangesAreMadeAtATimeAndNoTurnIsLost)
        {
            const testing::Executions executions;
            constexpr std::size_t kWorkers = 64;
            constexpr std::size_t kTurns = 200;

            for (const Execution execution : executions.all())
            {
                std::vector<Counter> counters(kWorkers);
                std::size_t exchanges = 0;
                std::atomic<int> in_exchange = 0;
                std::atomic<int> overlaps = 0;
                const auto step = [](Counter& counter, const Turn& /*turn*/)
                {
                    ++counter.steps;
                };
                const auto exchange =
                    [&in_exchange, &overlaps](Counter& counter, const WorkerId worker, std::size_t& all)
                {
                    if (in_exchange.fetch_add(1) != 0)
                    {
                        ++overlaps;
                    }
                    ++counter.exchanges;
                    ++all;
                    in_exchange.fetch_sub(1);

                    // Workers rest and are roused all the time, so that the resting and the due are worked.
                    if (counter.steps >= kTurns)
                    {
                        return Status::kIdle;
                    }
                    return (counter.steps + worker.value()) % 7 == 0 ? Status::kRouse : Status::kBusy;
                };
                const exelix::Run<Counter, std::size_t, decltype(step), decltype(exchange)> run{
                    .execution = execution,
                    .states = std::span<Counter>(counters),
                    .shared = std::addressof(exchanges),
                    .busy_turn_bound = BusyTurnBound::of(kWorkers * kTurns),
                    .opening = Opening::kStep,
                    .step = std::addressof(step),
                    .exchange = std::addressof(exchange),
                };

                EXPECT_EQ(run_opportunistic(run), End::kExhausted) << execution;

                EXPECT_EQ(overlaps.load(), 0) << execution;
                std::size_t steps = 0;
                for (const Counter& counter : counters)
                {
                    EXPECT_GE(counter.steps, kTurns) << execution;
                    EXPECT_EQ(counter.exchanges, counter.steps) << execution;
                    steps += counter.steps;
                }
                EXPECT_EQ(exchanges, steps) << execution;
            }
        }

        TEST(OpportunisticTest, AStepMayRunALoopOnThePoolOfItsRunWhileOtherThreadsServeTheRun)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                // Each worker adds one to every item of its column in each of five turns, by a loop on the execution
                // of its run, while the threads that serve the run wait for a seat.
                constexpr std::size_t kTurns = 5;
                std::vector<std::vector<std::size_t>> columns(4, std::vector<std::size_t>(100, 0));
                int shared = 0;
                const auto step = [execution](std::vector<std::size_t>& column, const Turn& turn)
                {
                    EXPECT_EQ(turn.execution(), execution);
                    turn.execution().for_each(column, [](const std::size_t /*index*/, std::size_t& item)
                    {
                        ++item;
                    });
                };
                const auto exchange = [](std::vector<std::size_t>& column, const WorkerId /*worker*/, int& /*all*/)
                {
                    return column.front() < kTurns ? Status::kBusy : Status::kIdle;
                };
                const exelix::Run<std::vector<std::size_t>, int, decltype(step), decltype(exchange)> run{
                    .execution = execution,
                    .states = std::span<std::vector<std::size_t>>(columns),
                    .shared = std::addressof(shared),
                    .busy_turn_bound = BusyTurnBound::of(1000),
                    .opening = Opening::kStep,
                    .step = std::addressof(step),
                    .exchange = std::addressof(exchange),
                };

                EXPECT_EQ(run_opportunistic(run), End::kExhausted) << execution;
                for (const std::vector<std::size_t>& column : columns)
                {
                    EXPECT_THAT(column, ::testing::Each(kTurns)) << execution;
                }
            }
        }

        TEST(OpportunisticTest, OnAPoolTheStepsOfTwoWorkersRunAtTheSameTime)
        {
            for (const std::size_t threads : {std::size_t{2}, std::size_t{8}})
            {
                ThreadPool pool(ThreadCount::of(threads));
                std::vector<Counter> counters(2);
                int shared = 0;
                std::atomic<std::size_t> arrived = 0;
                std::atomic<std::size_t> met = 0;
                // Each step waits until both are under way, which only holds where two threads step at a time.
                const auto step = [&arrived, &met](Counter& counter, const Turn& /*turn*/)
                {
                    ++counter.steps;
                    ++arrived;
                    if (testing::wait_until([&arrived]
                    {
                        return arrived.load() == 2;
                    }, kArrivalBound))
                    {
                        ++met;
                    }
                };
                const auto exchange = [](Counter& /*counter*/, const WorkerId /*worker*/, int& /*all*/)
                {
                    return Status::kIdle;
                };
                const exelix::Run<Counter, int, decltype(step), decltype(exchange)> run{
                    .execution = Execution::on(pool),
                    .states = std::span<Counter>(counters),
                    .shared = std::addressof(shared),
                    .busy_turn_bound = BusyTurnBound::of(0),
                    .opening = Opening::kStep,
                    .step = std::addressof(step),
                    .exchange = std::addressof(exchange),
                };

                EXPECT_EQ(run_opportunistic(run), End::kExhausted) << threads << " threads";

                EXPECT_EQ(met.load(), std::size_t{2}) << threads << " threads";
            }
        }

        // A worker of the test below: whether its step saw the run halted.
        struct Waiter
        {
            std::size_t steps = 0;
            std::size_t exchanges = 0;
            bool saw_halt = false;
        };

        TEST(OpportunisticTest, OnAPoolAStepUnderWayWhenAWorkerStopsTheRunFindsItsTurnHalted)
        {
            for (const std::size_t threads : {std::size_t{2}, std::size_t{8}})
            {
                ThreadPool pool(ThreadCount::of(threads));
                std::vector<Waiter> waiters(4);
                int shared = 0;
                std::atomic<std::size_t> waiting = 0;
                // Worker 0 stops the run once another worker's step is under way; every other step waits for the
                // halt, which it is told of through its turn alone.
                const auto step = [&waiting](Waiter& waiter, const Turn& turn)
                {
                    ++waiter.steps;
                    if (turn.worker() == WorkerId{0})
                    {
                        EXPECT_TRUE(testing::wait_until([&waiting]
                        {
                            return waiting.load() > 0;
                        }, kArrivalBound));
                        return;
                    }

                    ++waiting;
                    waiter.saw_halt = testing::wait_until([&turn]
                    {
                        return turn.is_halted();
                    }, kArrivalBound);
                };
                const auto exchange = [](Waiter& waiter, const WorkerId worker, int& /*all*/)
                {
                    ++waiter.exchanges;
                    return worker == WorkerId{0} ? Status::kStop : Status::kBusy;
                };
                const exelix::Run<Waiter, int, decltype(step), decltype(exchange)> run{
                    .execution = Execution::on(pool),
                    .states = std::span<Waiter>(waiters),
                    .shared = std::addressof(shared),
                    .busy_turn_bound = BusyTurnBound::of(100),
                    .opening = Opening::kStep,
                    .step = std::addressof(step),
                    .exchange = std::addressof(exchange),
                };

                EXPECT_EQ(run_opportunistic(run), End::kStopped) << threads << " threads";

                EXPECT_EQ(waiters[0].steps, std::size_t{1}) << threads << " threads";
                for (const Waiter& waiter : waiters)
                {
                    // A step that was taken ended, saw the halt, and had its exchange; no worker stepped again.
                    EXPECT_LE(waiter.steps, std::size_t{1}) << threads << " threads";
                    EXPECT_EQ(waiter.exchanges, waiter.steps) << threads << " threads";
                }
                const std::size_t halted =
                    static_cast<std::size_t>(std::ranges::count_if(waiters, [](const Waiter& waiter)
                {
                    return waiter.saw_halt;
                }));
                EXPECT_GE(halted, std::size_t{1}) << threads << " threads";
                EXPECT_EQ(halted, waiting.load()) << threads << " threads";
            }
        }

        TEST(OpportunisticTest, OnEveryExecutionARunTakesNoMoreThanTheMostTurnsItsBoundAllows)
        {
            const testing::Executions executions;
            constexpr std::size_t kBound = 40;
            const std::vector<Status> always_rouse(1000, kRouse);

            for (const Execution execution : executions.all())
            {
                for (int repetition = 0; repetition < 10; ++repetition)
                {
                    const Scripted run = run_scripted(execution, testing::scripted_workers({{}, {}, {}, always_rouse}),
                                                      BusyTurnBound::of(kBound), Opening::kStep);

                    std::size_t steps = 0;
                    for (const testing::ScriptedWorker& worker : run.workers)
                    {
                        EXPECT_EQ(worker.exchanges, worker.steps) << execution;
                        steps += worker.steps;
                    }
                    EXPECT_EQ(run.end, End::kBoundPassed) << execution;
                    EXPECT_LE(steps, most_turns(4, BusyTurnBound::of(kBound), Opening::kStep)) << execution;
                    EXPECT_EQ(run.workers[3].steps, kBound + 1) << execution;
                }
            }
        }

        TEST(OpportunisticTest, UnderABoundOfZeroTheFirstTurnsAreAllARunTakes)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted resting = run_scripted(execution, testing::scripted_workers({{}, {}, {}}),
                                                      BusyTurnBound::of(0), Opening::kStep);
                const Scripted busy = run_scripted(execution, testing::scripted_workers({{kBusy}, {}, {}}),
                                                   BusyTurnBound::of(0), Opening::kStep);

                EXPECT_EQ(resting.end, End::kExhausted) << execution;
                EXPECT_EQ(resting.order.size(), std::size_t{3}) << execution;
                EXPECT_EQ(busy.end, End::kBoundPassed) << execution;
                EXPECT_EQ(busy.workers[0].steps, std::size_t{1}) << execution;
                for (const testing::ScriptedWorker& worker : busy.workers)
                {
                    EXPECT_LE(worker.steps, std::size_t{1}) << execution;
                    EXPECT_EQ(worker.exchanges, worker.steps) << execution;
                }
            }
        }

        // A worker of the tests of an answer made after every other worker rests.
        struct Closer
        {
            std::size_t steps = 0;
            std::size_t exchanges = 0;
        };

        // What a run of closers left.
        struct Closing
        {
            End end;
            std::vector<Closer> closers;
        };

        // Runs four workers on `execution`: workers 1 to 3 rest at each exchange; worker 0 answers busy, then, once
        // the others rest, `closing`, then idle. Its second step waits until the others rest, so that the run is the
        // same on every execution.
        [[nodiscard]] Closing close_after_the_others_rest(const Execution execution, const Status closing)
        {
            constexpr std::size_t kWorkers = 4;
            std::vector<Closer> closers(kWorkers);
            std::atomic<std::size_t> rested = 0;
            int shared = 0;
            const auto step = [&rested](Closer& closer, const Turn& turn)
            {
                ++closer.steps;
                if (turn.worker() == WorkerId{0} && closer.steps == 2)
                {
                    EXPECT_TRUE(testing::wait_until([&rested]
                    {
                        return rested.load() == kWorkers - 1;
                    }, kArrivalBound));
                }
            };
            const auto exchange = [closing, &rested](Closer& closer, const WorkerId worker, int& /*all*/)
            {
                ++closer.exchanges;
                if (worker != WorkerId{0})
                {
                    ++rested;
                    return kIdle;
                }
                switch (closer.exchanges)
                {
                case 1:
                    return kBusy;
                case 2:
                    return closing;
                default:
                    return kIdle;
                }
            };
            const exelix::Run<Closer, int, decltype(step), decltype(exchange)> run{
                .execution = execution,
                .states = std::span<Closer>(closers),
                .shared = std::addressof(shared),
                .busy_turn_bound = BusyTurnBound::of(10),
                .opening = Opening::kStep,
                .step = std::addressof(step),
                .exchange = std::addressof(exchange),
            };

            const End end = run_opportunistic(run);
            return Closing{
                .end = end,
                .closers = std::move(closers),
            };
        }

        TEST(OpportunisticTest, ARouseAfterEveryOtherWorkerRestsGivesEachOfThemATurnOnEveryExecution)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Closing run = close_after_the_others_rest(execution, kRouse);

                EXPECT_EQ(run.end, End::kExhausted) << execution;
                EXPECT_EQ(run.closers[0].steps, std::size_t{3}) << execution;
                for (std::size_t worker = 1; worker < run.closers.size(); ++worker)
                {
                    EXPECT_EQ(run.closers[worker].steps, std::size_t{2}) << execution << ", worker " << worker;
                    EXPECT_EQ(run.closers[worker].exchanges, std::size_t{2}) << execution << ", worker " << worker;
                }
            }
        }

        TEST(OpportunisticTest, AStopAfterEveryOtherWorkerRestsEndsTheRunAsStoppedOnEveryExecution)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Closing run = close_after_the_others_rest(execution, kStop);

                EXPECT_EQ(run.end, End::kStopped) << execution;
                EXPECT_EQ(run.closers[0].steps, std::size_t{2}) << execution;
                for (std::size_t worker = 1; worker < run.closers.size(); ++worker)
                {
                    EXPECT_EQ(run.closers[worker].steps, std::size_t{1}) << execution << ", worker " << worker;
                }
            }
        }

        // What a run of four workers of `turns` turns each allocates on the calling thread, from its start to its end.
        [[nodiscard]] testing::Allocations allocations_of_a_run(const Execution execution, const std::size_t turns,
                                                                const Opening opening)
        {
            std::vector<Counter> counters(4);
            std::size_t exchanges = 0;
            const auto step = [](Counter& counter, const Turn& /*turn*/)
            {
                ++counter.steps;
            };
            const auto exchange = [turns](Counter& counter, const WorkerId /*worker*/, std::size_t& all)
            {
                ++counter.exchanges;
                ++all;
                return counter.steps < turns ? kBusy : kIdle;
            };
            const exelix::Run<Counter, std::size_t, decltype(step), decltype(exchange)> run{
                .execution = execution,
                .states = std::span<Counter>(counters),
                .shared = std::addressof(exchanges),
                .busy_turn_bound = BusyTurnBound::of(counters.size() * turns),
                .opening = opening,
                .step = std::addressof(step),
                .exchange = std::addressof(exchange),
            };

            const testing::Allocations before = testing::allocations_on_this_thread();
            const End end = run_opportunistic(run);
            const testing::Allocations after = testing::allocations_on_this_thread();

            EXPECT_EQ(end, End::kExhausted) << execution;
            // An opening exchange is one more exchange of each worker.
            const std::size_t opening_exchanges = opening == Opening::kExchange ? counters.size() : 0;
            EXPECT_EQ(exchanges, counters.size() * turns + opening_exchanges) << execution << ", " << opening;
            return after - before;
        }

        TEST(OpportunisticTest, UnderEitherOpeningARunAllocatesItsBlocksBeforeItsFirstTurnAndNothingInATurn)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                // The first run lets every thread of a pool wait under its lock once.
                static_cast<void>(allocations_of_a_run(execution, 1, Opening::kStep));

                for (const Opening opening : {Opening::kStep, Opening::kExchange})
                {
                    const testing::Allocations one_turn = allocations_of_a_run(execution, 1, opening);
                    const testing::Allocations many_turns = allocations_of_a_run(execution, 300, opening);

                    // In a line: the table's two blocks and the line. On more than one thread: the table's two and
                    // the desk's two.
                    const std::uint64_t blocks = execution.thread_count().count() < 2 ? 3 : 4;
                    EXPECT_EQ(one_turn.blocks, blocks) << execution << ", " << opening;
                    EXPECT_EQ(many_turns, one_turn) << execution << ", " << opening;
                }
            }
        }

        TEST(OpportunisticTest, OnAPoolTheAnswerPastTheBoundEndsTheRunAndNoExchangeIsLost)
        {
            const testing::Executions executions;
            constexpr std::size_t kBound = 500;

            for (const Execution execution : executions.all())
            {
                std::vector<Counter> counters(16);
                std::size_t exchanges = 0;
                const auto step = [](Counter& counter, const Turn& /*turn*/)
                {
                    ++counter.steps;
                };
                const auto exchange = [](Counter& counter, const WorkerId /*worker*/, std::size_t& all)
                {
                    ++counter.exchanges;
                    ++all;
                    return Status::kBusy;
                };
                const exelix::Run<Counter, std::size_t, decltype(step), decltype(exchange)> run{
                    .execution = execution,
                    .states = std::span<Counter>(counters),
                    .shared = std::addressof(exchanges),
                    .busy_turn_bound = BusyTurnBound::of(kBound),
                    .opening = Opening::kStep,
                    .step = std::addressof(step),
                    .exchange = std::addressof(exchange),
                };

                EXPECT_EQ(run_opportunistic(run), End::kBoundPassed) << execution;

                // The bound allows 500 answers, and the next closes the run; a step that was under way then still
                // has its exchange.
                EXPECT_GT(exchanges, kBound) << execution;
                EXPECT_LE(exchanges, kBound + counters.size()) << execution;
                for (const Counter& counter : counters)
                {
                    EXPECT_EQ(counter.exchanges, counter.steps) << execution;
                }
            }
        }


        // What the workers of a relay share: how many rouses the first worker has left, and what it answers after its
        // last.
        struct Relay
        {
            std::size_t rouses_left;
            Status last;
        };

        // What a relay left: how it ended, and each worker's steps and exchanges.
        struct Relayed
        {
            End end;
            std::vector<Counter> counters;
        };

        // Runs a relay of `workers` workers on a pool of `threads` threads, under a bound of `busy_turn_bound`: every
        // worker but the first rests at each of its exchanges, and the first rouses them all at each of its own,
        // `rouses` times, and then answers `last`. So the threads that serve the run find no seat ready and sleep,
        // and are woken by the next rouse, over and over.
        [[nodiscard]] Relayed run_relay(const std::size_t threads, const std::size_t workers, const std::size_t rouses,
                                        const Status last, const BusyTurnBound busy_turn_bound)
        {
            ThreadPool pool(ThreadCount::of(threads));
            std::vector<Counter> counters(workers);
            Relay relay{
                .rouses_left = rouses,
                .last = last,
            };
            const auto step = [](Counter& counter, const Turn& /*turn*/)
            {
                ++counter.steps;
            };
            const auto exchange = [](Counter& counter, const WorkerId worker, Relay& shared)
            {
                ++counter.exchanges;
                if (worker != WorkerId{0})
                {
                    return Status::kIdle;
                }
                if (shared.rouses_left == 0)
                {
                    return shared.last;
                }
                --shared.rouses_left;
                return Status::kRouse;
            };
            const exelix::Run<Counter, Relay, decltype(step), decltype(exchange)> run{
                .execution = Execution::on(pool),
                .states = std::span<Counter>(counters),
                .shared = std::addressof(relay),
                .busy_turn_bound = busy_turn_bound,
                .opening = Opening::kStep,
                .step = std::addressof(step),
                .exchange = std::addressof(exchange),
            };
            const End end = run_opportunistic(run);

            return Relayed{
                .end = end,
                .counters = std::move(counters),
            };
        }

        // The pools, the workers and the repetitions of the relays below: enough that the threads of a pool sleep and
        // are woken many times in each run, and few enough that the runs take a few seconds under ThreadSanitizer.
        constexpr std::array<std::size_t, 2> kRelayThreadCounts{2, 8};
        constexpr std::size_t kRelayWorkers = 8;
        constexpr std::size_t kRelayRouses = 200;
        constexpr std::size_t kRelayRepetitions = 5;

        TEST(OpportunisticTest, OnAPoolThreadsThatRestAreRousedOverAndOverUntilEveryWorkerRests)
        {
            for (const std::size_t threads : kRelayThreadCounts)
            {
                for (std::size_t repetition = 0; repetition < kRelayRepetitions; ++repetition)
                {
                    const Relayed relay =
                        run_relay(threads, kRelayWorkers, kRelayRouses, kIdle, BusyTurnBound::of(2 * kRelayRouses));

                    EXPECT_EQ(relay.end, End::kExhausted) << threads << " threads";
                    EXPECT_EQ(relay.counters[0].steps, kRelayRouses + 1) << threads << " threads";
                    for (const Counter& counter : relay.counters)
                    {
                        EXPECT_EQ(counter.exchanges, counter.steps) << threads << " threads";
                    }
                }
            }
        }

        TEST(OpportunisticTest, OnAPoolThreadsThatRestAreRousedOverAndOverUntilAWorkerStopsTheRun)
        {
            for (const std::size_t threads : kRelayThreadCounts)
            {
                for (std::size_t repetition = 0; repetition < kRelayRepetitions; ++repetition)
                {
                    const Relayed relay =
                        run_relay(threads, kRelayWorkers, kRelayRouses, kStop, BusyTurnBound::of(2 * kRelayRouses));

                    EXPECT_EQ(relay.end, End::kStopped) << threads << " threads";
                    EXPECT_EQ(relay.counters[0].steps, kRelayRouses + 1) << threads << " threads";
                    for (const Counter& counter : relay.counters)
                    {
                        EXPECT_EQ(counter.exchanges, counter.steps) << threads << " threads";
                    }
                }
            }
        }

        TEST(OpportunisticTest, OnAPoolThreadsThatRestAreRousedOverAndOverUntilTheBoundEndsTheRun)
        {
            constexpr std::size_t kBound = kRelayRouses / 2;

            for (const std::size_t threads : kRelayThreadCounts)
            {
                for (std::size_t repetition = 0; repetition < kRelayRepetitions; ++repetition)
                {
                    const Relayed relay =
                        run_relay(threads, kRelayWorkers, kRelayRouses, kRouse, BusyTurnBound::of(kBound));

                    // The first worker alone answers a rouse: the bound allows `kBound` of them, and the next closes
                    // the run.
                    EXPECT_EQ(relay.end, End::kBoundPassed) << threads << " threads";
                    EXPECT_EQ(relay.counters[0].exchanges, kBound + 1) << threads << " threads";
                    for (const Counter& counter : relay.counters)
                    {
                        EXPECT_EQ(counter.exchanges, counter.steps) << threads << " threads";
                    }
                }
            }
        }

        TEST(OpportunisticTest, UnderAnOpeningExchangeEveryWorkerExchangesBeforeAnyStepOnEveryExecution)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                for (int repetition = 0; repetition < 10; ++repetition)
                {
                    const Scripted run = run_scripted(execution, testing::scripted_workers({{kBusy}, {kBusy}, {kBusy}}),
                                                      BusyTurnBound::of(10), Opening::kExchange);

                    EXPECT_EQ(run.end, End::kExhausted) << execution;
                    ASSERT_EQ(run.order.size(), std::size_t{6}) << execution;
                    EXPECT_THAT(std::span<const std::size_t>(run.order).first(3), ElementsAre(0, 1, 2)) << execution;
                    for (const testing::ScriptedWorker& worker : run.workers)
                    {
                        EXPECT_EQ(worker.steps_before_an_exchange, std::size_t{0}) << execution;
                        EXPECT_EQ(worker.steps, std::size_t{1}) << execution;
                        EXPECT_EQ(worker.exchanges, std::size_t{2}) << execution;
                    }
                }
            }
        }

        TEST(OpportunisticTest, AnIdleAnswerAtTheOpeningRestsWithoutEverSteppingOnEveryExecution)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted run = run_scripted(execution, testing::scripted_workers({{}, {}, {}}),
                                                  BusyTurnBound::of(10), Opening::kExchange);

                EXPECT_EQ(run.end, End::kExhausted) << execution;
                EXPECT_THAT(run.order, ElementsAre(0, 1, 2)) << execution;
                for (const testing::ScriptedWorker& worker : run.workers)
                {
                    EXPECT_EQ(worker.steps, std::size_t{0}) << execution;
                }
            }
        }

        TEST(OpportunisticTest, AStopAtTheOpeningEndsTheRunBeforeAnyStepOnEveryExecution)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                for (int repetition = 0; repetition < 10; ++repetition)
                {
                    const Scripted run = run_scripted(execution, testing::scripted_workers({{kBusy}, {kStop}, {kBusy}}),
                                                      BusyTurnBound::of(10), Opening::kExchange);

                    EXPECT_EQ(run.end, End::kStopped) << execution;
                    EXPECT_THAT(run.order, ElementsAre(0, 1, 2)) << execution;
                    for (const testing::ScriptedWorker& worker : run.workers)
                    {
                        EXPECT_EQ(worker.steps, std::size_t{0}) << execution;
                    }
                }
            }
        }

        TEST(OpportunisticTest, ARouseAtTheOpeningWakesTheWorkersThatRestBeforeItOnEveryExecution)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted run = run_scripted(execution, testing::scripted_workers({{}, {kRouse}, {}}),
                                                  BusyTurnBound::of(10), Opening::kExchange);

                EXPECT_EQ(run.end, End::kExhausted) << execution;
                ASSERT_EQ(run.order.size(), std::size_t{5}) << execution;
                EXPECT_THAT(std::span<const std::size_t>(run.order).first(3), ElementsAre(0, 1, 2)) << execution;
                EXPECT_EQ(run.workers[0].steps, std::size_t{1}) << execution;
                EXPECT_EQ(run.workers[1].steps, std::size_t{1}) << execution;
                EXPECT_EQ(run.workers[2].steps, std::size_t{0}) << execution;
            }
        }

        TEST(OpportunisticTest, UnderAnOpeningExchangeABoundOfZeroAllowsTheOpeningExchangesAlone)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted resting = run_scripted(execution, testing::scripted_workers({{}, {}, {}}),
                                                      BusyTurnBound::of(0), Opening::kExchange);
                const Scripted busy = run_scripted(execution, testing::scripted_workers({{}, {kBusy}, {}}),
                                                   BusyTurnBound::of(0), Opening::kExchange);

                EXPECT_EQ(resting.end, End::kExhausted) << execution;
                EXPECT_EQ(busy.end, End::kBoundPassed) << execution;
                EXPECT_THAT(busy.order, ElementsAre(0, 1, 2)) << execution;
                for (const testing::ScriptedWorker& worker : busy.workers)
                {
                    EXPECT_EQ(worker.steps, std::size_t{0}) << execution;
                }
            }
        }

        TEST(OpportunisticTest, UnderAnOpeningExchangeARunOfNoWorkerIsExhausted)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted run = run_scripted(execution, {}, BusyTurnBound::of(0), Opening::kExchange);

                EXPECT_EQ(run.end, End::kExhausted) << execution;
                EXPECT_THAT(run.order, IsEmpty()) << execution;
            }
        }

        TEST(OpportunisticTest, UnderAnOpeningExchangeARunTakesNoMoreThanTheMostTurnsItsBoundAllows)
        {
            const testing::Executions executions;
            constexpr std::size_t kBound = 40;
            const std::vector<Status> always_rouse(1000, kRouse);

            for (const Execution execution : executions.all())
            {
                for (int repetition = 0; repetition < 10; ++repetition)
                {
                    const Scripted run = run_scripted(execution, testing::scripted_workers({{}, {}, {}, always_rouse}),
                                                      BusyTurnBound::of(kBound), Opening::kExchange);

                    std::size_t steps = 0;
                    for (const testing::ScriptedWorker& worker : run.workers)
                    {
                        EXPECT_EQ(worker.exchanges, worker.steps + 1) << execution;
                        steps += worker.steps;
                    }
                    EXPECT_EQ(run.end, End::kBoundPassed) << execution;
                    EXPECT_LE(steps, most_turns(4, BusyTurnBound::of(kBound), Opening::kExchange)) << execution;
                    EXPECT_EQ(run.workers[3].steps, kBound) << execution;
                }
            }
        }
    } // namespace
} // namespace exelix
