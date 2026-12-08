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

// What the loops, the join and a run of workers cost, on the calling thread and on a pool. The work is fixed: a column
// of 4000000 numbers, and 16 workers that take 200 turns each.
//
// Six ways of work are measured:
//
// - the loop over the items: every item of the column is scrambled, one piece of the loop per item. On a pool each
//   piece costs a read and an addition of an atomic counter and a call through a pointer, which is most of what this
//   way costs there: it is the way not to write a loop whose work per item is small;
// - the loop over the parts: the same work, by parts of 4096 items, one piece per part;
// - the reduction over the parts: the same scrambles, by parts of 4096 items, each part summing its own and the sums
//   of the parts folded in their order, instead of written into the column;
// - the join: the sum of the column by halving, each half one side of a join, down to runs of 4096 items;
// - workers in rounds: 16 workers whose step scrambles a number of their own 20000 times and whose exchange adds it to
//   a sum they share, 200 turns each, under the deterministic schedule;
// - workers first come, first served: the same workers under the opportunistic schedule.
//
// Each way runs on three executions: the serial one, a pool of one thread, which is the cost of the pool's own code
// with no second thread to share the work, and a pool of as many threads as the machine has. Each is run five times.
// The program prints, per way and execution, the least and the middle time of the five, and the blocks and bytes one
// run asks of the heap on the calling thread.
//
// Every way gives a number that does not depend on where it ran, and the program exits with 1 where two executions
// gave different numbers.
//
// An argument, where one is given, divides the work: the column has 4000000 / argument items and the workers take
// 200 / argument turns, at least one. The test of the build runs the program small, to hold that it runs and that
// the executions agree. The numbers that are recorded are those of the program run without an argument, in a release
// build.

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <optional>
#include <ratio>
#include <span>
#include <string_view>
#include <system_error>
#include <vector>

#include "exelix/exelix.h"
#include "exelix/testing/counting_new.h"
#include "exelix/testing/scramble.h"

namespace
{
    // The items of the column where no argument divides them.
    constexpr std::size_t kItems = 4'000'000;
    // The items of a part, and of a run that the join sums without halving.
    constexpr std::size_t kPartSize = 4096;
    // The workers of a run.
    constexpr std::size_t kWorkers = 16;
    // The turns of each worker where no argument divides them.
    constexpr std::size_t kTurns = 200;
    // How often a worker scrambles its number in a step.
    constexpr std::size_t kScramblesPerStep = 20'000;
    // How often each way is run on each execution.
    constexpr std::size_t kRuns = 5;

    // The amount of work of one run of the program.
    struct Work
    {
        std::size_t items;
        std::size_t turns;
    };

    // What one run of a way cost and gave.
    struct Measurement
    {
        std::chrono::duration<double, std::milli> time;
        exelix::testing::Allocations allocations;
        std::uint64_t result;
    };

    // What the runs of one way on one execution cost and gave.
    struct Summary
    {
        std::chrono::duration<double, std::milli> least;
        std::chrono::duration<double, std::milli> middle;
        exelix::testing::Allocations allocations;
        std::uint64_t result;
    };

    // The sum of `items`, which wraps as unsigned sums do.
    std::uint64_t sum_of(const std::span<const std::uint64_t> items)
    {
        return std::accumulate(items.begin(), items.end(), std::uint64_t{0});
    }

    std::uint64_t scramble_items(const exelix::Execution execution, const Work work)
    {
        std::vector<std::uint64_t> column(work.items);
        execution.for_each(column, [](const std::size_t index, std::uint64_t& item)
        {
            item = exelix::testing::scramble(index);
        });
        return sum_of(column);
    }

    std::uint64_t scramble_parts(const exelix::Execution execution, const Work work)
    {
        std::vector<std::uint64_t> column(work.items);
        execution.for_each_part(kPartSize, column, [](const std::size_t part, const std::span<std::uint64_t> items)
        {
            std::size_t index = part * kPartSize;
            for (std::uint64_t& item : items)
            {
                item = exelix::testing::scramble(index);
                ++index;
            }
        });
        return sum_of(column);
    }

    // The sum of the numbers `scramble_parts` writes, by a reduction over the parts of the column instead.
    std::uint64_t reduce_scrambled_parts(const exelix::Execution execution, const Work work)
    {
        const std::vector<std::uint64_t> column(work.items);
        return execution.reduce_parts(kPartSize, column, std::uint64_t{0},
                                      [](const std::size_t part, const std::span<const std::uint64_t> items)
        {
            std::uint64_t sum = 0;
            for (std::size_t offset = 0; offset < items.size(); ++offset)
            {
                sum += exelix::testing::scramble(part * kPartSize + offset);
            }
            return sum;
        }, std::plus<>{});
    }

    // The sum of `items` by halving: each half is one side of a join, down to runs of `kPartSize` items.
    std::uint64_t sum_by_halving(const exelix::Execution execution, const std::span<const std::uint64_t> items)
    {
        if (items.size() <= kPartSize)
        {
            return sum_of(items);
        }

        const std::span<const std::uint64_t> low = items.first(items.size() / 2);
        const std::span<const std::uint64_t> high = items.subspan(items.size() / 2);
        const auto [low_sum, high_sum] = execution.join(
            [execution, low]
        {
            return sum_by_halving(execution, low);
        }, [execution, high]
        {
            return sum_by_halving(execution, high);
        });
        return low_sum + high_sum;
    }

    std::uint64_t sum_by_joins(const exelix::Execution execution, const Work work)
    {
        std::vector<std::uint64_t> column(work.items);
        std::iota(column.begin(), column.end(), std::uint64_t{0});
        return sum_by_halving(execution, column);
    }

    // A worker of the measured runs: a number it scrambles, and the turns it has taken.
    struct Walker
    {
        std::uint64_t at = 0;
        std::size_t turns = 0;
    };

    // The sum of what every walker held at each of its exchanges, which does not depend on their order.
    std::uint64_t run_walkers(const exelix::Execution execution, const exelix::Schedule schedule, const Work work)
    {
        std::vector<Walker> walkers(kWorkers);
        for (std::size_t walker = 0; walker < walkers.size(); ++walker)
        {
            walkers[walker].at = walker;
        }
        std::uint64_t sum = 0;

        const exelix::End end =
            exelix::Workers(execution, schedule)
                .run(walkers, sum, exelix::BusyTurnBound::of(kWorkers * work.turns), exelix::Opening::kStep,
                     [](Walker& walker, const exelix::Turn& /*turn*/)
        {
            for (std::size_t pass = 0; pass < kScramblesPerStep; ++pass)
            {
                walker.at = exelix::testing::scramble(walker.at);
            }
            ++walker.turns;
        }, [turns = work.turns](Walker& walker, const exelix::WorkerId /*worker*/, std::uint64_t& all)
        {
            all += walker.at;
            return walker.turns < turns ? exelix::Status::kBusy : exelix::Status::kIdle;
        });

        // A run that did not end with every walker at rest gives a number no other run gives.
        return end == exelix::End::kExhausted ? sum : 0;
    }

    std::uint64_t run_in_rounds(const exelix::Execution execution, const Work work)
    {
        return run_walkers(execution, exelix::Schedule::kDeterministic, work);
    }

    std::uint64_t run_first_come(const exelix::Execution execution, const Work work)
    {
        return run_walkers(execution, exelix::Schedule::kOpportunistic, work);
    }

    // One way of work: its name, and the function that does it.
    struct Way
    {
        std::string_view name;
        std::uint64_t (*run)(exelix::Execution, Work);
    };

    constexpr std::array<Way, 6> kWays{
        Way{.name = "loop over items", .run = scramble_items},
        Way{.name = "loop over parts", .run = scramble_parts},
        Way{.name = "reduction by parts", .run = reduce_scrambled_parts},
        Way{.name = "join", .run = sum_by_joins},
        Way{.name = "workers in rounds", .run = run_in_rounds},
        Way{.name = "workers first come", .run = run_first_come},
    };

    Measurement measure(const Way& way, const exelix::Execution execution, const Work work)
    {
        const exelix::testing::Allocations before = exelix::testing::allocations_on_this_thread();
        const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        const std::uint64_t result = way.run(execution, work);
        const std::chrono::steady_clock::time_point stop = std::chrono::steady_clock::now();
        const exelix::testing::Allocations after = exelix::testing::allocations_on_this_thread();

        return Measurement{
            .time = stop - start,
            .allocations = after - before,
            .result = result,
        };
    }

    // The runs of `way` on `execution`; absent where two runs gave different numbers.
    std::optional<Summary> summarize(const Way& way, const exelix::Execution execution, const Work work)
    {
        std::array<Measurement, kRuns> runs{};
        for (Measurement& run : runs)
        {
            run = measure(way, execution, work);
        }
        const bool agree = std::ranges::all_of(runs, [&runs](const Measurement& run)
        {
            return run.result == runs.front().result;
        });
        if (!agree)
        {
            return std::nullopt;
        }

        std::ranges::sort(runs, {}, &Measurement::time);
        return Summary{
            .least = runs.front().time,
            .middle = runs[kRuns / 2].time,
            .allocations = runs.back().allocations,
            .result = runs.front().result,
        };
    }

    // The divisor an argument gives; absent where the argument is no whole number of at least 1.
    std::optional<std::size_t> divisor_of(const std::string_view argument)
    {
        std::size_t divisor = 0;
        const std::from_chars_result read =
            std::from_chars(argument.data(), argument.data() + argument.size(), divisor);
        if (read.ec != std::errc{} || read.ptr != argument.data() + argument.size() || divisor == 0)
        {
            return std::nullopt;
        }
        return divisor;
    }
} // namespace

int main(const int argument_count, const char* const* const arguments)
{
    std::size_t divisor = 1;
    if (argument_count > 1)
    {
        // The second of the arguments is the first the program was given.
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        const std::optional<std::size_t> given = divisor_of(arguments[1]);
        if (!given.has_value())
        {
            std::cerr << "the argument divides the work and is a whole number of at least 1\n";
            return 1;
        }
        divisor = *given;
    }
    const Work work{
        .items = std::max<std::size_t>(kItems / divisor, 1),
        .turns = std::max<std::size_t>(kTurns / divisor, 1),
    };

    exelix::ThreadPool pool_of_one(exelix::ThreadCount::one());
    exelix::ThreadPool pool_of_all(exelix::ThreadCount::hardware());
    const std::array<exelix::Execution, 3> executions{
        exelix::Execution::serial(),
        exelix::Execution::on(pool_of_one),
        exelix::Execution::on(pool_of_all),
    };

    std::cout << work.items << " items, " << kWorkers << " workers of " << work.turns << " turns\n";
    std::cout << std::left << std::setw(20) << "way" << std::setw(22) << "execution" << std::right << std::setw(12)
              << "least ms" << std::setw(12) << "middle ms" << std::setw(10) << "blocks" << std::setw(14) << "bytes"
              << '\n';
    bool correct = true;
    for (const Way& way : kWays)
    {
        std::optional<std::uint64_t> expected;
        for (const exelix::Execution execution : executions)
        {
            const std::optional<Summary> summary = summarize(way, execution, work);
            if (!summary.has_value() || summary->result != expected.value_or(summary->result))
            {
                std::cerr << "wrong answer: " << way.name << " gave another number on " << execution << '\n';
                correct = false;
                continue;
            }
            expected = summary->result;

            std::cout << std::left << std::setw(20) << way.name << std::setw(22) << execution << std::right
                      << std::fixed << std::setprecision(3) << std::setw(12) << summary->least.count() << std::setw(12)
                      << summary->middle.count() << std::setw(10) << summary->allocations.blocks << std::setw(14)
                      << summary->allocations.bytes << '\n';
        }
    }
    return correct ? 0 : 1;
}
