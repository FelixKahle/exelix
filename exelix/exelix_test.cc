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
#include <bit>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <optional>
#include <span>
#include <vector>

#include "gtest/gtest.h"

#include "exelix/exelix.h"
#include "exelix/testing/executions.h"
#include "exelix/testing/scramble.h"

// What a program does with the library as a whole, written against the one header it includes: a race to the first
// result, a search for the best of many walks, a tree search whose workers hand each other nodes, and runs and loops
// inside one another.
namespace exelix
{
    namespace
    {

        constexpr std::array<Schedule, 2> kSchedules{Schedule::kDeterministic, Schedule::kOpportunistic};

        // A racer walks through scrambled numbers and looks for one that ends in twelve zero bits.
        struct Racer
        {
            [[nodiscard]] friend bool operator==(const Racer&, const Racer&) = default;

            std::uint64_t at = 0;
            std::optional<std::uint64_t> found;
            std::size_t tries = 0;
        };

        // The first racer whose exchange found a number, and the number.
        struct Finish
        {
            [[nodiscard]] friend bool operator==(const Finish&, const Finish&) = default;

            std::optional<std::size_t> winner;
            std::uint64_t number = 0;
        };

        constexpr std::uint64_t kHitMask = 0xFFF;

        void race_step(Racer& racer, const Turn& turn)
        {
            for (int attempt = 0; attempt < 64 && !turn.is_halted(); ++attempt)
            {
                racer.at = testing::scramble(racer.at);
                ++racer.tries;
                if ((racer.at & kHitMask) == 0)
                {
                    racer.found = racer.at;
                    return;
                }
            }
        }

        [[nodiscard]] Status race_exchange(Racer& racer, const WorkerId worker, Finish& finish)
        {
            if (!racer.found.has_value())
            {
                return Status::kBusy;
            }
            if (!finish.winner.has_value())
            {
                finish.winner = worker.value();
                finish.number = *racer.found;
            }
            return Status::kStop;
        }

        // What a race left.
        struct Race
        {
            [[nodiscard]] friend bool operator==(const Race&, const Race&) = default;

            End end = End::kExhausted;
            std::vector<Racer> racers;
            Finish finish;
        };

        // Runs eight racers under `schedule` on `execution`.
        [[nodiscard]] Race race_on(const Execution execution, const Schedule schedule)
        {
            Race race{
                .racers = std::vector<Racer>(8),
                .finish = Finish{},
            };
            for (std::size_t racer = 0; racer < race.racers.size(); ++racer)
            {
                race.racers[racer].at = 1000 * racer;
            }

            // A number in 4096 is a hit, so a hundred thousand tries find one.
            race.end = Workers(execution, schedule)
                           .run(race.racers, race.finish, BusyTurnBound::of(100'000), Opening::kStep, race_step,
                                race_exchange);
            return race;
        }

        TEST(ExelixTest, ARaceEndsWhenTheFirstRacerFindsAResult)
        {
            const testing::Executions executions;

            for (const Schedule schedule : kSchedules)
            {
                for (const Execution execution : executions.all())
                {
                    const Race race = race_on(execution, schedule);
                    const std::optional<std::size_t> winner = race.finish.winner;

                    EXPECT_EQ(race.end, End::kStopped) << execution << ", " << schedule;
                    if (!winner.has_value() || *winner >= race.racers.size())
                    {
                        ADD_FAILURE() << "no racer won on " << execution << ", " << schedule;
                        continue;
                    }
                    EXPECT_EQ(race.finish.number & kHitMask, std::uint64_t{0}) << execution << ", " << schedule;
                    EXPECT_EQ(race.racers[*winner].found, race.finish.number) << execution << ", " << schedule;
                }
            }
        }

        TEST(ExelixTest, ADeterministicRaceHasTheSameWinnerOnEveryExecution)
        {
            const testing::Executions executions;
            const Race serial = race_on(Execution::serial(), Schedule::kDeterministic);

            for (const Execution execution : executions.all())
            {
                for (int repetition = 0; repetition < 10; ++repetition)
                {
                    EXPECT_TRUE(race_on(execution, Schedule::kDeterministic) == serial) << execution;
                }
            }
        }

        constexpr std::size_t kSearchers = 8;
        constexpr std::uint64_t kDepth = 12;
        // A binary tree of depth 12 in heap order: node 1 is the root, node `n` has the children `2n` and `2n + 1`.
        constexpr std::size_t kNodes = (std::size_t{1} << (kDepth + 1)) - 1;
        constexpr std::size_t kNodesPerStep = 16;
        constexpr std::uint64_t kMaxWeight = 99;

        // A node and the sum of the weights on its path from the root. The search looks for the heaviest leaf.
        struct Node
        {
            std::uint64_t id = 1;
            std::uint64_t path = 0;
        };

        [[nodiscard]] constexpr std::uint64_t depth_of(const std::uint64_t id)
        {
            // An id is at least 1, so its width is at least 1.
            return static_cast<std::uint64_t>(std::bit_width(id)) - 1;
        }

        [[nodiscard]] constexpr std::uint64_t weight_of(const std::uint64_t id)
        {
            return testing::scramble(id) % (kMaxWeight + 1);
        }

        // The heaviest leaf, by looking at every leaf.
        [[nodiscard]] std::uint64_t heaviest_leaf()
        {
            std::uint64_t heaviest = 0;
            for (std::uint64_t leaf = std::uint64_t{1} << kDepth; leaf < std::uint64_t{1} << (kDepth + 1); ++leaf)
            {
                std::uint64_t path = 0;
                for (std::uint64_t up = 0; up < kDepth; ++up)
                {
                    path += weight_of(leaf >> up);
                }
                heaviest = std::max(heaviest, path);
            }
            return heaviest;
        }

        struct Searcher
        {
            // The open nodes of this searcher, the deepest last.
            std::vector<Node> stack;
            std::uint64_t incumbent = 0;
            // The nodes visited in the last step, in their order.
            std::vector<std::uint64_t> visited;
        };

        struct Board
        {
            // Open nodes that searchers gave up for searchers without work.
            std::vector<Node> open;
            std::uint64_t incumbent = 0;
            // Every visited node, in the order of the exchanges.
            std::vector<std::uint64_t> order;
        };

        void search_step(Searcher& searcher, const Turn& /*turn*/)
        {
            for (std::size_t visit = 0; visit < kNodesPerStep && !searcher.stack.empty(); ++visit)
            {
                const Node node = searcher.stack.back();
                searcher.stack.pop_back();
                searcher.visited.push_back(node.id);

                const std::uint64_t depth = depth_of(node.id);
                if (depth == kDepth)
                {
                    searcher.incumbent = std::max(searcher.incumbent, node.path);
                }
                else if (node.path + (kDepth - depth) * kMaxWeight > searcher.incumbent)
                {
                    for (const std::uint64_t child : {2 * node.id + 1, 2 * node.id})
                    {
                        searcher.stack.push_back(Node{
                            .id = child,
                            .path = node.path + weight_of(child),
                        });
                    }
                }
            }
        }

        [[nodiscard]] Status search_exchange(Searcher& searcher, const WorkerId /*worker*/, Board& board)
        {
            board.order.insert(board.order.end(), searcher.visited.begin(), searcher.visited.end());
            searcher.visited.clear();
            board.incumbent = std::max(board.incumbent, searcher.incumbent);
            searcher.incumbent = board.incumbent;

            if (searcher.stack.empty())
            {
                if (!board.open.empty())
                {
                    searcher.stack.push_back(board.open.back());
                    board.open.pop_back();
                }
            }
            else if (searcher.stack.size() > 1 && board.open.size() < kSearchers)
            {
                board.open.push_back(searcher.stack.front());
                searcher.stack.erase(searcher.stack.begin());
            }

            // A searcher without a node found no open one and rests. One with a node goes on, and rouses the
            // resting when it leaves open nodes for them.
            if (searcher.stack.empty())
            {
                return Status::kIdle;
            }
            return board.open.empty() ? Status::kBusy : Status::kRouse;
        }

        // What a search left: how it ended, the board, and whether a searcher was left with an open node.
        struct Search
        {
            End end = End::kExhausted;
            Board board;
            bool has_open_node = false;
        };

        // Runs eight searchers under `schedule` on `execution`, the first of which starts with the root.
        [[nodiscard]] Search search_on(const Execution execution, const Schedule schedule)
        {
            std::vector<Searcher> searchers(kSearchers);
            searchers.front().stack.push_back(Node{});
            Search search;

            // An exchange answers busy or rouse only with a node on its stack, which its next step visits, and no
            // node is visited twice: there are no more such answers than nodes.
            search.end = Workers(execution, schedule)
                             .run(searchers, search.board, BusyTurnBound::of(kNodes), Opening::kStep, search_step,
                                  search_exchange);
            search.has_open_node = std::ranges::any_of(searchers, [](const Searcher& searcher)
            {
                return !searcher.stack.empty();
            });
            return search;
        }

        TEST(ExelixTest, ATreeSearchWhoseSearchersHandEachOtherNodesFindsTheOptimum)
        {
            const testing::Executions executions;
            const std::uint64_t optimum = heaviest_leaf();

            for (const Schedule schedule : kSchedules)
            {
                for (const Execution execution : executions.all())
                {
                    const Search search = search_on(execution, schedule);

                    EXPECT_EQ(search.end, End::kExhausted) << execution << ", " << schedule;
                    EXPECT_EQ(search.board.incumbent, optimum) << execution << ", " << schedule;
                    EXPECT_TRUE(search.board.open.empty()) << execution << ", " << schedule;
                    EXPECT_FALSE(search.has_open_node) << execution << ", " << schedule;

                    std::vector<std::uint64_t> visited = search.board.order;
                    std::ranges::sort(visited);
                    EXPECT_EQ(std::ranges::adjacent_find(visited), visited.end())
                        << execution << ", " << schedule << ": no node should be visited twice";
                    EXPECT_LT(visited.size(), kNodes) << execution << ", " << schedule << ": the bound should prune";
                }
            }
        }

        TEST(ExelixTest, ADeterministicTreeSearchVisitsTheSameNodesInTheSameOrderOnEveryExecution)
        {
            const testing::Executions executions;
            const Search serial = search_on(Execution::serial(), Schedule::kDeterministic);

            for (const Execution execution : executions.all())
            {
                EXPECT_EQ(search_on(execution, Schedule::kDeterministic).board.order, serial.board.order) << execution;
            }
        }

        // A worker whose step and whose exchange both run work of their own on the execution of the run.
        struct Nester
        {
            [[nodiscard]] friend bool operator==(const Nester&, const Nester&) = default;

            std::size_t turns = 0;
            std::vector<std::uint64_t> column;
            std::uint64_t sum = 0;
        };

        void nester_step(Nester& nester, const Turn& turn)
        {
            const Execution execution = turn.execution();
            const std::uint64_t turns = nester.turns;
            execution.for_each_part(8, nester.column,
                                    [turns](const std::size_t part, const std::span<std::uint64_t> items)
            {
                for (std::uint64_t& item : items)
                {
                    item += turns + part;
                }
            });

            const std::span<const std::uint64_t> column(nester.column);
            const std::span<const std::uint64_t> low = column.first(column.size() / 2);
            const std::span<const std::uint64_t> high = column.subspan(column.size() / 2);
            const auto [low_sum, high_sum] = execution.join(
                [low]
            {
                return std::accumulate(low.begin(), low.end(), std::uint64_t{0});
            }, [high]
            {
                return std::accumulate(high.begin(), high.end(), std::uint64_t{0});
            });
            nester.sum = low_sum + high_sum;
            ++nester.turns;
        }

        // What a run of nesters left.
        struct Nesting
        {
            [[nodiscard]] friend bool operator==(const Nesting&, const Nesting&) = default;

            End end = End::kExhausted;
            std::vector<Nester> nesters;
            std::vector<std::uint64_t> totals;
        };

        constexpr std::size_t kNesterTurns = 30;

        // Runs eight nesters under `schedule` on `execution`, thirty turns each.
        [[nodiscard]] Nesting nest_on(const Execution execution, const Schedule schedule)
        {
            Nesting nesting{
                .nesters = std::vector<Nester>(8,
                                               Nester{
                                                   .column = std::vector<std::uint64_t>(64, 0),
                                               }),
                .totals = std::vector<std::uint64_t>(16, 0),
            };
            const auto exchange =
                [execution](const Nester& nester, const WorkerId /*worker*/, std::vector<std::uint64_t>& all)
            {
                const std::uint64_t sum = nester.sum;
                execution.for_each(all, [sum](const std::size_t index, std::uint64_t& total)
                {
                    total += sum + index;
                });
                execution.join(
                    []
                {
                }, []
                {
                });
                return nester.turns < kNesterTurns ? Status::kBusy : Status::kIdle;
            };

            nesting.end = Workers(execution, schedule)
                              .run(nesting.nesters, nesting.totals, BusyTurnBound::of(8 * kNesterTurns), Opening::kStep,
                                   nester_step, exchange);
            return nesting;
        }

        TEST(ExelixTest, StepsAndExchangesRunWorkOnTheExecutionOfTheirRun)
        {
            const testing::Executions executions;

            // Every worker does the same and the totals are sums, so the result does not depend on the order of the
            // exchanges, nor on the schedule.
            const Nesting serial = nest_on(Execution::serial(), Schedule::kDeterministic);

            EXPECT_EQ(serial.end, End::kExhausted);
            for (const Schedule schedule : kSchedules)
            {
                for (const Execution execution : executions.all())
                {
                    EXPECT_TRUE(nest_on(execution, schedule) == serial) << execution << ", " << schedule;
                }
            }
        }

        // Runs four workers five turns each under `schedule` on `execution`, and says whether they took them.
        [[nodiscard]] bool takes_its_turns(const Execution execution, const Schedule schedule)
        {
            std::array<std::size_t, 4> counts{};
            int shared = 0;
            const End end = Workers(execution, schedule)
                                .run(counts, shared, BusyTurnBound::of(20), Opening::kStep,
                                     [](std::size_t& count, const Turn&)
            {
                ++count;
            }, [](const std::size_t& count, const WorkerId /*worker*/, int& /*all*/)
            {
                return count < 5 ? Status::kBusy : Status::kIdle;
            });

            return end == End::kExhausted && counts == std::array<std::size_t, 4>{5, 5, 5, 5};
        }

        TEST(ExelixTest, ARunStartsInsideAStepInsideAnExchangeAndInsideALoopOfTheSameExecution)
        {
            const testing::Executions executions;

            for (const Schedule outer : kSchedules)
            {
                for (const Schedule inner : kSchedules)
                {
                    for (const Execution execution : executions.all())
                    {
                        std::atomic<std::size_t> inner_runs = 0;
                        std::array<std::size_t, 4> turns{};
                        int shared = 0;
                        const auto step = [inner, &inner_runs](std::size_t& taken, const Turn& turn)
                        {
                            if (takes_its_turns(turn.execution(), inner))
                            {
                                ++inner_runs;
                            }
                            ++taken;
                        };
                        const auto exchange = [execution, inner, &inner_runs](const std::size_t& taken,
                                                                              const WorkerId /*worker*/, int& /*all*/)
                        {
                            if (takes_its_turns(execution, inner))
                            {
                                ++inner_runs;
                            }
                            return taken < 6 ? Status::kBusy : Status::kIdle;
                        };

                        const End end = Workers(execution, outer)
                                            .run(turns, shared, BusyTurnBound::of(24), Opening::kStep, step, exchange);

                        EXPECT_EQ(end, End::kExhausted) << execution << ", " << outer << " around " << inner;
                        EXPECT_EQ(inner_runs.load(), std::size_t{48})
                            << execution << ", " << outer << " around " << inner;

                        std::array<std::uint8_t, 6> ran{};
                        execution.for_each(ran, [execution, inner](const std::size_t /*piece*/, std::uint8_t& flag)
                        {
                            flag = takes_its_turns(execution, inner) ? 1 : 0;
                        });
                        EXPECT_EQ(std::ranges::count(ran, 1), 6) << execution << ", " << inner;
                    }
                }
            }
        }

    } // namespace
} // namespace exelix
