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
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "exelix/parallel/execution.h"
#include "exelix/testing/counting_new.h"
#include "exelix/testing/executions.h"
#include "exelix/testing/scramble.h"
#include "exelix/testing/scripted_workers.h"
#include "exelix/turns/busy_turn_bound.h"
#include "exelix/turns/deterministic.h"
#include "exelix/turns/opening.h"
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

        // What a run of scripted workers left.
        struct Scripted
        {
            End end;
            std::vector<testing::ScriptedWorker> workers;
            testing::ExchangeOrder order;
        };

        // Runs `workers` in rounds on `execution`, under a bound of `busy_turn_bound`.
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
            const End end = run_deterministic(run);

            return Scripted{
                .end = end,
                .workers = std::move(workers),
                .order = std::move(order),
            };
        }

        TEST(DeterministicTest, EveryWorkerTakesAFirstTurnAndTheRunEndsWhenAllRest)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted run = run_scripted(execution, testing::scripted_workers({{}, {}, {}}),
                                                  BusyTurnBound::of(10), Opening::kStep);

                EXPECT_EQ(run.end, End::kExhausted) << execution;
                EXPECT_THAT(run.order, ElementsAre(0, 1, 2)) << execution;
                for (const testing::ScriptedWorker& worker : run.workers)
                {
                    EXPECT_EQ(worker.steps, std::size_t{1}) << execution;
                }
            }
        }

        TEST(DeterministicTest, TheExchangesOfARoundAreMadeInTheOrderOfTheIds)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted run =
                    run_scripted(execution, testing::scripted_workers({{kBusy}, {}, {kBusy, kBusy}, {kBusy}}),
                                 BusyTurnBound::of(10), Opening::kStep);

                // Three rounds: of all four, of the three that were busy, and of the one that was busy twice.
                EXPECT_EQ(run.end, End::kExhausted) << execution;
                EXPECT_THAT(run.order, ElementsAre(0, 1, 2, 3, 0, 2, 3, 2)) << execution;
            }
        }

        TEST(DeterministicTest, AWorkerThatWasRousedTakesItsTurnInTheNextRoundAtThePlaceOfItsId)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted run = run_scripted(execution, testing::scripted_workers({{}, {kRouse}, {}, {kBusy}}),
                                                  BusyTurnBound::of(10), Opening::kStep);

                // Worker 1 rouses worker 0, which rested before it in the round; worker 2 rests after the rouse and
                // stays at rest.
                EXPECT_EQ(run.end, End::kExhausted) << execution;
                EXPECT_THAT(run.order, ElementsAre(0, 1, 2, 3, 0, 1, 3)) << execution;
                EXPECT_EQ(run.workers[2].steps, std::size_t{1}) << execution;
            }
        }

        TEST(DeterministicTest, AStopEndsTheRunAfterItsRoundAndNoStepFindsItsTurnHalted)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted run =
                    run_scripted(execution, testing::scripted_workers({{kBusy, kBusy}, {kBusy, kStop}, {kBusy, kBusy}}),
                                 BusyTurnBound::of(10), Opening::kStep);

                EXPECT_EQ(run.end, End::kStopped) << execution;
                EXPECT_THAT(run.order, ElementsAre(0, 1, 2, 0, 1, 2)) << execution;
                for (const testing::ScriptedWorker& worker : run.workers)
                {
                    EXPECT_EQ(worker.steps, std::size_t{2}) << execution;
                    EXPECT_EQ(worker.halted_steps, std::size_t{0}) << execution;
                }
            }
        }

        TEST(DeterministicTest, TheAnswerPastTheBoundEndsTheRun)
        {
            const testing::Executions executions;
            const std::vector<Status> always_busy(100, kBusy);

            for (const Execution execution : executions.all())
            {
                const Scripted run = run_scripted(execution, testing::scripted_workers({always_busy, always_busy}),
                                                  BusyTurnBound::of(5), Opening::kStep);

                // Five answers are allowed; the sixth, of worker 1 in the third round, is past the bound.
                EXPECT_EQ(run.end, End::kBoundPassed) << execution;
                EXPECT_THAT(run.order, ElementsAre(0, 1, 0, 1, 0, 1)) << execution;
            }
        }

        TEST(DeterministicTest, ABoundOfNoBusyTurnAllowsTheFirstRoundAlone)
        {
            const Scripted resting = run_scripted(Execution::serial(), testing::scripted_workers({{}, {}}),
                                                  BusyTurnBound::of(0), Opening::kStep);
            const Scripted busy = run_scripted(Execution::serial(), testing::scripted_workers({{}, {kBusy}}),
                                               BusyTurnBound::of(0), Opening::kStep);

            EXPECT_EQ(resting.end, End::kExhausted);
            EXPECT_EQ(busy.end, End::kBoundPassed);
            EXPECT_THAT(busy.order, ElementsAre(0, 1));
        }

        TEST(DeterministicTest, TheLargestBoundIsABoundLikeAnyOther)
        {
            const Scripted run =
                run_scripted(Execution::serial(), testing::scripted_workers({{kBusy, kRouse}, {}}),
                             BusyTurnBound::of(std::numeric_limits<std::size_t>::max()), Opening::kStep);

            EXPECT_EQ(run.end, End::kExhausted);
            EXPECT_THAT(run.order, ElementsAre(0, 1, 0, 0, 1));
        }

        TEST(DeterministicTest, ARunOfNoWorkerIsExhausted)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted run = run_scripted(execution, {}, BusyTurnBound::of(10), Opening::kStep);

                EXPECT_EQ(run.end, End::kExhausted) << execution;
                EXPECT_THAT(run.order, IsEmpty()) << execution;
            }
        }

        TEST(DeterministicTest, ARunOfOneWorkerTakesItsTurnsOneRoundEach)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted run = run_scripted(execution, testing::scripted_workers({{kBusy, kRouse, kBusy}}),
                                                  BusyTurnBound::of(10), Opening::kStep);

                EXPECT_EQ(run.end, End::kExhausted) << execution;
                EXPECT_THAT(run.order, ElementsAre(0, 0, 0, 0)) << execution;
                EXPECT_EQ(run.workers[0].steps, std::size_t{4}) << execution;
            }
        }

        TEST(DeterministicTest, ARouseAfterEveryOtherWorkerRestsGivesEachOfThemATurn)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted run =
                    run_scripted(execution, testing::scripted_workers({{kBusy, kRouse}, {kIdle}, {kIdle}}),
                                 BusyTurnBound::of(10), Opening::kStep);

                EXPECT_EQ(run.end, End::kExhausted) << execution;
                EXPECT_THAT(run.order, ElementsAre(0, 1, 2, 0, 0, 1, 2)) << execution;
                EXPECT_EQ(run.workers[0].steps, std::size_t{3}) << execution;
                EXPECT_EQ(run.workers[1].steps, std::size_t{2}) << execution;
                EXPECT_EQ(run.workers[2].steps, std::size_t{2}) << execution;
            }
        }

        TEST(DeterministicTest, AStopAfterEveryOtherWorkerRestsEndsTheRunAsStopped)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted run =
                    run_scripted(execution, testing::scripted_workers({{kBusy, kStop}, {kIdle}, {kIdle}}),
                                 BusyTurnBound::of(10), Opening::kStep);

                EXPECT_EQ(run.end, End::kStopped) << execution;
                EXPECT_THAT(run.order, ElementsAre(0, 1, 2, 0)) << execution;
                EXPECT_EQ(run.workers[1].steps, std::size_t{1}) << execution;
                EXPECT_EQ(run.workers[2].steps, std::size_t{1}) << execution;
            }
        }

        TEST(DeterministicTest, AStopInTheRoundOfARouseEndsTheRunAndTheRouseWakesNoWorker)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted run =
                    run_scripted(execution, testing::scripted_workers({{kIdle}, {kRouse, kBusy}, {kStop}, {kRouse}}),
                                 BusyTurnBound::of(10), Opening::kStep);

                // Worker 1 rouses worker 0 before worker 2 stops the run; the round is made to its end, and no round
                // follows.
                EXPECT_EQ(run.end, End::kStopped) << execution;
                EXPECT_THAT(run.order, ElementsAre(0, 1, 2, 3)) << execution;
                for (const testing::ScriptedWorker& worker : run.workers)
                {
                    EXPECT_EQ(worker.steps, std::size_t{1}) << execution;
                }
            }
        }

        TEST(DeterministicTest, ARunTakesTheMostTurnsItsBoundAllowsWhereItsLastWorkerRousesEveryOther)
        {
            const testing::Executions executions;
            constexpr std::size_t kBound = 5;
            const std::vector<Status> always_rouse(100, kRouse);

            for (const Execution execution : executions.all())
            {
                // Every round the first three rest and the last wakes them, until its rouse passes the bound.
                const Scripted run = run_scripted(execution, testing::scripted_workers({{}, {}, {}, always_rouse}),
                                                  BusyTurnBound::of(kBound), Opening::kStep);

                std::size_t steps = 0;
                for (const testing::ScriptedWorker& worker : run.workers)
                {
                    EXPECT_EQ(worker.steps, kBound + 1) << execution;
                    steps += worker.steps;
                }
                EXPECT_EQ(run.end, End::kBoundPassed) << execution;
                EXPECT_EQ(steps, most_turns(4, BusyTurnBound::of(kBound), Opening::kStep)) << execution;
            }
        }

        // A worker of the test below: the steps it has taken.
        struct Counter
        {
            std::size_t steps = 0;
        };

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
            const auto exchange = [turns](const Counter& counter, const WorkerId /*worker*/, std::size_t& all)
            {
                ++all;
                return counter.steps < turns ? kBusy : kIdle;
            };
            const Run<Counter, std::size_t, decltype(step), decltype(exchange)> run{
                .execution = execution,
                .states = std::span<Counter>(counters),
                .shared = std::addressof(exchanges),
                .busy_turn_bound = BusyTurnBound::of(counters.size() * turns),
                .opening = opening,
                .step = std::addressof(step),
                .exchange = std::addressof(exchange),
            };

            const testing::Allocations before = testing::allocations_on_this_thread();
            const End end = run_deterministic(run);
            const testing::Allocations after = testing::allocations_on_this_thread();

            EXPECT_EQ(end, End::kExhausted) << execution;
            // An opening exchange is one more exchange of each worker.
            const std::size_t opening_exchanges = opening == Opening::kExchange ? counters.size() : 0;
            EXPECT_EQ(exchanges, counters.size() * turns + opening_exchanges) << execution << ", " << opening;
            return after - before;
        }

        TEST(DeterministicTest, UnderEitherOpeningARunAllocatesFourBlocksBeforeItsFirstRoundAndNothingInARound)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                // The first run lets every thread of a pool wait under its lock once.
                static_cast<void>(allocations_of_a_run(execution, 1, Opening::kStep));

                for (const Opening opening : {Opening::kStep, Opening::kExchange})
                {
                    const testing::Allocations one_round = allocations_of_a_run(execution, 1, opening);
                    const testing::Allocations many_rounds = allocations_of_a_run(execution, 300, opening);

                    EXPECT_EQ(one_round.blocks, std::uint64_t{4}) << execution << ", " << opening;
                    EXPECT_EQ(many_rounds, one_round) << execution << ", " << opening;
                }
            }
        }

        // A walker that scrambles a number of its own in each step and keeps the smallest it has seen.
        struct Walker
        {
            [[nodiscard]] friend bool operator==(const Walker&, const Walker&) = default;

            std::uint64_t at = 0;
            std::uint64_t smallest = std::numeric_limits<std::uint64_t>::max();
            std::size_t turns = 0;
        };

        // What the walkers share: the smallest number any has seen, and who saw it first.
        struct Best
        {
            [[nodiscard]] friend bool operator==(const Best&, const Best&) = default;

            std::uint64_t smallest = std::numeric_limits<std::uint64_t>::max();
            std::size_t finder = 0;
            std::size_t improvements = 0;
        };

        // What a run of walkers left.
        struct Walk
        {
            [[nodiscard]] friend bool operator==(const Walk&, const Walk&) = default;

            End end = End::kExhausted;
            std::vector<Walker> walkers;
            Best best;
        };

        constexpr std::size_t kWalkers = 13;
        constexpr std::size_t kWalkerTurns = 40;

        // Runs thirteen walkers in rounds on `execution`, forty turns each.
        [[nodiscard]] Walk walk_on(const Execution execution)
        {
            const auto step = [](Walker& walker, const Turn& turn)
            {
                // A walker's steps differ in length, so that on a pool they end in an order of their own.
                const std::uint64_t length = 1 + testing::scramble(walker.at + turn.worker().value()) % 200;
                for (std::uint64_t pass = 0; pass < length; ++pass)
                {
                    walker.at = testing::scramble(walker.at + turn.worker().value());
                    walker.smallest = std::min(walker.smallest, walker.at);
                }
                ++walker.turns;
            };
            const auto exchange = [](Walker& walker, const WorkerId worker, Best& best)
            {
                // Who finds the best first depends on the order of the exchanges.
                if (walker.smallest < best.smallest)
                {
                    best.smallest = walker.smallest;
                    best.finder = worker.value();
                    ++best.improvements;
                }
                walker.at ^= best.smallest;
                return walker.turns < kWalkerTurns ? Status::kBusy : Status::kIdle;
            };

            Walk walk{
                .walkers = std::vector<Walker>(kWalkers),
                .best = Best{},
            };
            const Run<Walker, Best, decltype(step), decltype(exchange)> run{
                .execution = execution,
                .states = std::span<Walker>(walk.walkers),
                .shared = std::addressof(walk.best),
                .busy_turn_bound = BusyTurnBound::of(kWalkers * kWalkerTurns),
                .opening = Opening::kStep,
                .step = std::addressof(step),
                .exchange = std::addressof(exchange),
            };
            walk.end = run_deterministic(run);
            return walk;
        }

        TEST(DeterministicTest, ARunLeavesTheSameStatesAndTheSameSharedStateOnEveryExecution)
        {
            const testing::Executions executions;
            const Walk serial = walk_on(Execution::serial());

            EXPECT_EQ(serial.end, End::kExhausted);
            EXPECT_GT(serial.best.improvements, std::size_t{1});
            for (const Execution execution : executions.all())
            {
                for (int repetition = 0; repetition < 5; ++repetition)
                {
                    EXPECT_TRUE(walk_on(execution) == serial) << execution;
                }
            }
        }

        TEST(DeterministicTest, AStepIsLentTheExecutionOfItsRun)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                std::vector<std::vector<std::size_t>> columns(4, std::vector<std::size_t>(100, 0));
                int shared = 0;
                const auto step = [execution](std::vector<std::size_t>& column, const Turn& turn)
                {
                    EXPECT_EQ(turn.execution(), execution);
                    turn.execution().for_each(column, [&turn](const std::size_t index, std::size_t& item)
                    {
                        item = index + turn.worker().value();
                    });
                };
                const auto exchange = [](std::vector<std::size_t>& /*column*/, const WorkerId /*worker*/, int& /*all*/)
                {
                    return Status::kIdle;
                };
                const exelix::Run<std::vector<std::size_t>, int, decltype(step), decltype(exchange)> run{
                    .execution = execution,
                    .states = std::span<std::vector<std::size_t>>(columns),
                    .shared = std::addressof(shared),
                    .busy_turn_bound = BusyTurnBound::of(0),
                    .opening = Opening::kStep,
                    .step = std::addressof(step),
                    .exchange = std::addressof(exchange),
                };

                EXPECT_EQ(run_deterministic(run), End::kExhausted) << execution;

                for (std::size_t worker = 0; worker < columns.size(); ++worker)
                {
                    for (std::size_t index = 0; index < columns[worker].size(); ++index)
                    {
                        EXPECT_EQ(columns[worker][index], index + worker) << execution;
                    }
                }
            }
        }


        TEST(DeterministicTest, UnderAnOpeningExchangeEveryWorkerExchangesBeforeAnyStep)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted run = run_scripted(execution, testing::scripted_workers({{kBusy}, {kBusy}, {kBusy}}),
                                                  BusyTurnBound::of(10), Opening::kExchange);

                EXPECT_EQ(run.end, End::kExhausted) << execution;
                EXPECT_THAT(run.order, ElementsAre(0, 1, 2, 0, 1, 2)) << execution;
                for (const testing::ScriptedWorker& worker : run.workers)
                {
                    EXPECT_EQ(worker.steps_before_an_exchange, std::size_t{0}) << execution;
                    EXPECT_EQ(worker.steps, std::size_t{1}) << execution;
                    EXPECT_EQ(worker.exchanges, std::size_t{2}) << execution;
                }
            }
        }

        TEST(DeterministicTest, UnderAnOpeningStepEveryWorkerStepsBeforeItsFirstExchange)
        {
            const Scripted run = run_scripted(Execution::serial(), testing::scripted_workers({{}, {}}),
                                              BusyTurnBound::of(10), Opening::kStep);

            for (const testing::ScriptedWorker& worker : run.workers)
            {
                EXPECT_EQ(worker.steps_before_an_exchange, std::size_t{1});
            }
        }

        TEST(DeterministicTest, AnIdleAnswerAtTheOpeningRestsWithoutEverStepping)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted run = run_scripted(execution, testing::scripted_workers({{}, {kBusy}, {}}),
                                                  BusyTurnBound::of(10), Opening::kExchange);

                EXPECT_EQ(run.end, End::kExhausted) << execution;
                EXPECT_THAT(run.order, ElementsAre(0, 1, 2, 1)) << execution;
                EXPECT_EQ(run.workers[0].steps, std::size_t{0}) << execution;
                EXPECT_EQ(run.workers[1].steps, std::size_t{1}) << execution;
                EXPECT_EQ(run.workers[2].steps, std::size_t{0}) << execution;
            }
        }

        TEST(DeterministicTest, AStopAtTheOpeningEndsTheRunBeforeAnyStepAfterEveryOpeningExchange)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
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

        TEST(DeterministicTest, ARouseAtTheOpeningWakesTheWorkersThatRestBeforeIt)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const Scripted run = run_scripted(execution, testing::scripted_workers({{}, {kRouse}, {}}),
                                                  BusyTurnBound::of(10), Opening::kExchange);

                // Worker 0 rests before worker 1 rouses; worker 2 comes to rest after the rouse and is not woken.
                EXPECT_EQ(run.end, End::kExhausted) << execution;
                EXPECT_THAT(run.order, ElementsAre(0, 1, 2, 0, 1)) << execution;
                EXPECT_EQ(run.workers[0].steps, std::size_t{1}) << execution;
                EXPECT_EQ(run.workers[1].steps, std::size_t{1}) << execution;
                EXPECT_EQ(run.workers[2].steps, std::size_t{0}) << execution;
            }
        }

        TEST(DeterministicTest, UnderAnOpeningExchangeABoundOfZeroAllowsTheOpeningExchangesAlone)
        {
            const Scripted resting = run_scripted(Execution::serial(), testing::scripted_workers({{}, {}, {}}),
                                                  BusyTurnBound::of(0), Opening::kExchange);
            const Scripted busy = run_scripted(Execution::serial(), testing::scripted_workers({{}, {kBusy}, {}}),
                                               BusyTurnBound::of(0), Opening::kExchange);

            EXPECT_EQ(resting.end, End::kExhausted);
            EXPECT_THAT(resting.order, ElementsAre(0, 1, 2));
            EXPECT_EQ(busy.end, End::kBoundPassed);
            EXPECT_THAT(busy.order, ElementsAre(0, 1, 2));
            for (const testing::ScriptedWorker& worker : busy.workers)
            {
                EXPECT_EQ(worker.steps, std::size_t{0});
            }
        }

        TEST(DeterministicTest, UnderAnOpeningExchangeTheBoundCountsTheOpeningAnswers)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                // The two opening answers take the bound of two; the busy answer after the first step passes it.
                const Scripted run = run_scripted(execution, testing::scripted_workers({{kBusy, kBusy}, {kBusy}}),
                                                  BusyTurnBound::of(2), Opening::kExchange);

                EXPECT_EQ(run.end, End::kBoundPassed) << execution;
                EXPECT_THAT(run.order, ElementsAre(0, 1, 0, 1)) << execution;
                EXPECT_EQ(run.workers[0].steps, std::size_t{1}) << execution;
                EXPECT_EQ(run.workers[1].steps, std::size_t{1}) << execution;
            }
        }

        TEST(DeterministicTest, UnderAnOpeningExchangeARunOfNoWorkerIsExhausted)
        {
            const Scripted run = run_scripted(Execution::serial(), {}, BusyTurnBound::of(0), Opening::kExchange);

            EXPECT_EQ(run.end, End::kExhausted);
            EXPECT_THAT(run.order, IsEmpty());
        }

        TEST(DeterministicTest, UnderAnOpeningExchangeARunTakesTheMostTurnsItsBoundAllows)
        {
            const testing::Executions executions;
            constexpr std::size_t kBound = 5;
            const std::vector<Status> always_rouse(100, kRouse);

            for (const Execution execution : executions.all())
            {
                // The opening and every round the first three rest and the last wakes them, until its rouse passes
                // the bound: no turn is free, so every worker steps once per rouse the bound allows.
                const Scripted run = run_scripted(execution, testing::scripted_workers({{}, {}, {}, always_rouse}),
                                                  BusyTurnBound::of(kBound), Opening::kExchange);

                std::size_t steps = 0;
                for (const testing::ScriptedWorker& worker : run.workers)
                {
                    EXPECT_EQ(worker.steps, kBound) << execution;
                    steps += worker.steps;
                }
                EXPECT_EQ(run.end, End::kBoundPassed) << execution;
                EXPECT_EQ(steps, most_turns(4, BusyTurnBound::of(kBound), Opening::kExchange)) << execution;
            }
        }

        TEST(DeterministicTest, UnderAnOpeningExchangeARunIsTheSameOnEveryExecution)
        {
            const testing::Executions executions;
            const auto scripted = []
            {
                return testing::scripted_workers({
                    {kBusy, kRouse, kIdle, kBusy},
                    {kIdle, kBusy, kBusy},
                    {kRouse, kIdle, kRouse},
                    {kBusy, kBusy, kBusy, kBusy, kStop},
                });
            };
            const Scripted serial =
                run_scripted(Execution::serial(), scripted(), BusyTurnBound::of(100), Opening::kExchange);

            EXPECT_EQ(serial.end, End::kStopped);
            for (const Execution execution : executions.all())
            {
                const Scripted run = run_scripted(execution, scripted(), BusyTurnBound::of(100), Opening::kExchange);

                EXPECT_EQ(run.end, serial.end) << execution;
                EXPECT_EQ(run.order, serial.order) << execution;
                EXPECT_TRUE(run.workers == serial.workers) << execution;
            }
        }
    } // namespace
} // namespace exelix
