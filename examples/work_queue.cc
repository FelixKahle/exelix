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

// Workers that take their work from a queue they share: four counters count the primes below 100000, block by block.
//
// The numbers below 100000 are split into 40 blocks of 2500. What the counters share is a tally: the number of the
// next block that no counter has taken, and the count of primes so far. In its step a counter counts the primes of
// the block it holds, on its own. In its exchange it adds what it counted to the tally and takes the next block, and
// goes on; when no block is left it rests. When all four rest, the run is over. The run opens with an exchange, so
// a counter takes its first block before its first step, and every step counts a block: a counter answers busy
// exactly once per block, forty times in all, which is the bound.
//
// There are 9592 primes below 100000. Under the deterministic schedule the blocks are handed out in the order of the
// counters, round by round, so each of the four counts ten blocks, on every execution. Under the opportunistic
// schedule a counter takes its next block as soon as it is done with the last, so a counter whose blocks are cheap
// counts more of them; how many each counts differs from run to run, and all forty are counted.
//
// It shows workers that open with an exchange to take their first work, workers that rest when their work is done,
// a shared state that is a queue of work, a partition and the indices of its parts, and the two schedules.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <numeric>
#include <string_view>

#include "exelix/exelix.h"

namespace
{
    constexpr std::size_t kCounters = 4;
    // The numbers below 100000, in blocks of 2500.
    constexpr exelix::Partition kBlocks(100'000, 2500);

    bool expect(const bool holds, const std::string_view what)
    {
        if (!holds)
        {
            std::cerr << "wrong answer: " << what << '\n';
        }
        return holds;
    }

    bool is_prime(const std::uint64_t number)
    {
        if (number < 2)
        {
            return false;
        }
        for (std::uint64_t divisor = 2; divisor * divisor <= number; ++divisor)
        {
            if (number % divisor == 0)
            {
                return false;
            }
        }
        return true;
    }

    // A counter: the block it holds, the primes it counted in its last step, and the blocks it has counted.
    struct Counter
    {
        std::size_t block = 0;
        std::size_t counted = 0;
        std::size_t blocks_done = 0;
    };

    // What the counters share: the next block no counter has taken, and the primes counted so far.
    struct Tally
    {
        std::size_t next_block = 0;
        std::size_t primes = 0;
    };

    void count_block(Counter& counter, const exelix::Turn& /*turn*/)
    {
        for (const std::size_t number : kBlocks.indices(counter.block))
        {
            if (is_prime(number))
            {
                ++counter.counted;
            }
        }
        ++counter.blocks_done;
    }

    exelix::Status take_next_block(Counter& counter, const exelix::WorkerId /*worker*/, Tally& tally)
    {
        tally.primes += counter.counted;
        counter.counted = 0;

        if (tally.next_block == kBlocks.part_count())
        {
            return exelix::Status::kIdle;
        }
        counter.block = tally.next_block;
        ++tally.next_block;
        return exelix::Status::kBusy;
    }

    // What a count left: how the run ended, the primes counted, and the blocks each counter counted.
    struct Count
    {
        exelix::End end;
        std::size_t primes;
        std::array<std::size_t, kCounters> blocks_done;
    };

    Count count_primes(const exelix::Workers workers)
    {
        std::array<Counter, kCounters> counters{};
        Tally tally;
        // A counter answers busy once for each block it is handed, and there are as many blocks as parts.
        const exelix::End end = workers.run(counters, tally, exelix::BusyTurnBound::of(kBlocks.part_count()),
                                            exelix::Opening::kExchange, count_block, take_next_block);

        Count count{
            .end = end,
            .primes = tally.primes,
            .blocks_done = {},
        };
        std::ranges::transform(counters, count.blocks_done.begin(), &Counter::blocks_done);
        return count;
    }

    std::size_t blocks_of(const Count& count)
    {
        return std::accumulate(count.blocks_done.begin(), count.blocks_done.end(), std::size_t{0});
    }
} // namespace

int main()
{
    exelix::ThreadPool pool(exelix::ThreadCount::of(4));
    const exelix::Execution execution = exelix::Execution::on(pool);

    const Count in_rounds = count_primes(exelix::Workers(execution, exelix::Schedule::kDeterministic));
    const Count first_come = count_primes(exelix::Workers(execution, exelix::Schedule::kOpportunistic));

    std::cout << kBlocks << '\n';
    std::cout << "in rounds: " << in_rounds.primes << " primes, the counters counted";
    for (const std::size_t blocks : in_rounds.blocks_done)
    {
        std::cout << ' ' << blocks;
    }
    std::cout << " blocks\n";
    // How many blocks each counter counts first come, first served differs from run to run, so it is not printed.
    std::cout << "first come, first served: " << first_come.primes << " primes in " << blocks_of(first_come)
              << " blocks\n";
    const bool correct = expect(in_rounds.end == exelix::End::kExhausted && first_come.end == exelix::End::kExhausted,
                                "both runs end with every counter at rest") &&
        expect(in_rounds.primes == 9592 && first_come.primes == 9592, "there are 9592 primes below 100000") &&
        expect(in_rounds.blocks_done == std::array<std::size_t, kCounters>{10, 10, 10, 10},
               "in rounds, each counter counts ten blocks") &&
        expect(blocks_of(first_come) == 40, "first come, first served, all forty blocks are counted");
    return correct ? 0 : 1;
}
