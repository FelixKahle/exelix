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

// A search by four walkers that share the best answer so far: the number from 1 to 10000 with the most divisors, run
// under the deterministic schedule on the calling thread and on pools of two and four threads.
//
// The numbers are split into 100 blocks of 100: block b holds 100 b + 1 to 100 b + 100. Walker w walks the blocks
// w, w + 4, w + 8 and so on, one block in each step, 25 in all. What the walkers share is the best number written
// down so far, its count of divisors, and the walker that wrote it. In its exchange a walker writes its own best down
// where it has more divisors than the shared one, and learns the shared count. In its steps it keeps a number only
// where it has more divisors than both its own best and the count it learned. It answers busy while it has blocks
// left, and rests after its last.
//
// 7560 = 2^3 3^3 5 7 and 9240 = 2^3 3 5 7 11 each have 64 divisors, 4 x 4 x 2 x 2 and 4 x 2 x 2 x 2 x 2, the most of
// any number up to 10000. 7560 lies in block 75, walker 3's nineteenth, and 9240 in block 92, walker 0's
// twenty-fourth. A find with no more divisors than the shared best is not written down, so the search ends with
// 7560, written down by walker 3.
//
// What a walker keeps of its own depends on what it learned in its exchanges, and so on their order. Walker 0 ends
// with 2880 (42 divisors, block 28), walker 1 with 2520 (48, block 25), walker 2 with 5040 (60, block 50) and walker
// 3 with 7560: no later number of a walker's blocks has more divisors than both its own best and the shared best it
// had learned by then. Under the deterministic schedule the exchanges of a round are made in the order of the walkers,
// after every step of the round, so every walker's state and the shared best are the same on every execution; the
// program holds that they are.
//
// The walkers' states stand on lines of the cache of their own, as `CachePadded` values: the steps of different
// walkers write their states at the same time, and two states on one line would take it from each other.
//
// It shows a search by walkers that share a best answer, the same on every execution, and the states of a run padded
// to lines of their own.

#include <algorithm>
#include <array>
#include <cstddef>
#include <iostream>
#include <optional>
#include <string_view>

#include "exelix/exelix.h"

namespace
{
    constexpr std::size_t kWalkers = 4;
    constexpr std::size_t kBlocks = 100;
    constexpr std::size_t kBlockSize = 100;

    bool expect(const bool holds, const std::string_view what)
    {
        if (!holds)
        {
            std::cerr << "wrong answer: " << what << '\n';
        }
        return holds;
    }

    std::size_t divisors_of(const std::size_t number)
    {
        std::size_t count = 0;
        for (std::size_t divisor = 1; divisor * divisor <= number; ++divisor)
        {
            if (number % divisor == 0)
            {
                count += divisor * divisor == number ? 1 : 2;
            }
        }
        return count;
    }

    // A walker: the blocks it has walked, the best number it has kept and its divisors, and the divisors of the
    // shared best as it last learned them.
    struct Walker
    {
        std::size_t blocks_walked = 0;
        std::size_t best = 0;
        std::size_t best_divisors = 0;
        std::size_t to_beat = 0;

        friend bool operator==(const Walker&, const Walker&) = default;
    };

    // What the walkers share: the best number written down so far, its divisors, and the walker that wrote it.
    struct Best
    {
        std::size_t number = 0;
        std::size_t divisors = 0;
        std::optional<exelix::WorkerId> finder;

        friend bool operator==(const Best&, const Best&) = default;
    };

    void walk_block(exelix::CachePadded<Walker>& walker, const exelix::Turn& turn)
    {
        const std::size_t block = kWalkers * walker->blocks_walked + turn.worker().value();
        for (std::size_t number = kBlockSize * block + 1; number <= kBlockSize * (block + 1); ++number)
        {
            const std::size_t divisors = divisors_of(number);
            if (divisors > walker->best_divisors && divisors > walker->to_beat)
            {
                walker->best = number;
                walker->best_divisors = divisors;
            }
        }
        ++walker->blocks_walked;
    }

    exelix::Status share_best(exelix::CachePadded<Walker>& walker, const exelix::WorkerId worker, Best& best)
    {
        if (walker->best_divisors > best.divisors)
        {
            best = Best{
                .number = walker->best,
                .divisors = walker->best_divisors,
                .finder = worker,
            };
        }
        walker->to_beat = best.divisors;
        return walker->blocks_walked < kBlocks / kWalkers ? exelix::Status::kBusy : exelix::Status::kIdle;
    }

    // What a search left: how the run ended, the shared best, and each walker's own state.
    struct Search
    {
        exelix::End end;
        Best best;
        std::array<Walker, kWalkers> walkers;

        friend bool operator==(const Search&, const Search&) = default;
    };

    Search search(const exelix::Execution execution)
    {
        std::array<exelix::CachePadded<Walker>, kWalkers> walkers{};
        Best best;
        // A walker answers busy after each of its blocks but the last, 4 x 24 = 96 times in all: far below the bound.
        const exelix::End end =
            exelix::Workers(execution, exelix::Schedule::kDeterministic)
                .run(walkers, best, exelix::BusyTurnBound::of(1000), exelix::Opening::kStep, walk_block, share_best);

        Search done{
            .end = end,
            .best = best,
            .walkers = {},
        };
        std::ranges::transform(walkers, done.walkers.begin(), [](const exelix::CachePadded<Walker>& walker)
        {
            return *walker;
        });
        return done;
    }

    void print(const exelix::Execution execution, const Search& done)
    {
        std::cout << execution << ": " << done.best.number << " has " << done.best.divisors << " divisors";
        if (done.best.finder.has_value())
        {
            std::cout << ", written down by " << *done.best.finder;
        }
        std::cout << '\n';
    }
} // namespace

int main()
{
    exelix::ThreadPool pool_of_two(exelix::ThreadCount::of(2));
    exelix::ThreadPool pool_of_four(exelix::ThreadCount::of(4));
    const std::array<exelix::Execution, 3> executions{
        exelix::Execution::serial(),
        exelix::Execution::on(pool_of_two),
        exelix::Execution::on(pool_of_four),
    };

    const Search serial = search(exelix::Execution::serial());
    bool is_same_everywhere = true;
    for (const exelix::Execution execution : executions)
    {
        const Search done = search(execution);
        print(execution, done);
        is_same_everywhere = is_same_everywhere && done == serial;
    }
    const auto& [first, second, third, fourth] = serial.walkers;
    std::cout << "the walkers kept " << first.best << ", " << second.best << ", " << third.best << " and "
              << fourth.best << '\n';

    const Best expected{
        .number = 7560,
        .divisors = 64,
        .finder = exelix::WorkerId{3},
    };
    const bool correct =
        expect(serial.end == exelix::End::kExhausted && serial.best == expected,
               "the search ends with every walker at rest and 7560, of 64 divisors, written down by walker 3") &&
        expect(first.best == 2880 && second.best == 2520 && third.best == 5040 && fourth.best == 7560,
               "the walkers keep 2880, 2520, 5040 and 7560") &&
        expect(is_same_everywhere, "every walker's state and the shared best are the same on every execution");
    return correct ? 0 : 1;
}
