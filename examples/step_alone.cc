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

// A step that runs work of its own on the execution of its run, and the same step tested on its own, outside any
// run.
//
// Four summers each hold a column of 1000 numbers: summer w holds 1000 w + 1 to 1000 w + 1000. In its one step a
// summer sums the squares of its numbers by a reduction over parts of 100, on the execution its turn lends it, which
// is the execution of the run: the steps of the run are pieces of a loop on a pool of four threads, and each opens a
// reduction of its own on the same pool. In its exchange a summer adds its sum to the total the summers share, and
// rests. When all four rest, the run is over. No busy turn is needed, so the bound is zero.
//
// The sum of the squares up to n is n (n + 1) (2n + 1) / 6: up to 4000 it is 21341334000, and from 2001 to 3000, the
// numbers of summer 2, it is the sum up to 3000 less the sum up to 2000, 9004500500 - 2668667000 = 6335833500.
//
// Last, the step is called on its own, as a test of it would call it: with a state of its own and a turn made by
// `Turn::outside_run`, on the serial execution, which no run halts. It gives summer 2's sum, as in the run.
//
// It shows a step that runs a loop of its own on `turn.execution()`, a run whose workers each take one step and
// rest, and a step called and tested outside a run with `Turn::outside_run`.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iostream>
#include <numeric>
#include <span>
#include <string_view>
#include <vector>

#include "exelix/exelix.h"

namespace
{
    constexpr std::size_t kSummers = 4;
    constexpr std::size_t kNumbersPerSummer = 1000;

    bool expect(const bool holds, const std::string_view what)
    {
        if (!holds)
        {
            std::cerr << "wrong answer: " << what << '\n';
        }
        return holds;
    }

    // A summer: its numbers, and the sum of their squares once its step has run.
    struct Summer
    {
        std::vector<std::uint64_t> numbers;
        std::uint64_t sum_of_squares = 0;
    };

    // The summer whose numbers are those of `summer`: 1000 summer + 1 to 1000 summer + 1000.
    Summer summer_of(const std::size_t summer)
    {
        Summer made{
            .numbers = std::vector<std::uint64_t>(kNumbersPerSummer),
            .sum_of_squares = 0,
        };
        std::iota(made.numbers.begin(), made.numbers.end(), std::uint64_t{(kNumbersPerSummer * summer) + 1});
        return made;
    }

    // The step: the sum of the squares of the summer's numbers, by a reduction on the execution of its turn.
    void sum_squares(Summer& summer, const exelix::Turn& turn)
    {
        constexpr std::size_t kPartSize = 100;
        summer.sum_of_squares = turn.execution().reduce_parts(
            kPartSize, summer.numbers, std::uint64_t{0},
            [](const std::size_t /*part*/, const std::span<const std::uint64_t> part_of_numbers)
        {
            return std::transform_reduce(part_of_numbers.begin(), part_of_numbers.end(), std::uint64_t{0},
                                         std::plus<>{}, [](const std::uint64_t number)
            {
                return number * number;
            });
        }, std::plus<>{});
    }

    // The exchange: adds the summer's sum to the total, and rests.
    exelix::Status add_to_total(const Summer& summer, const exelix::WorkerId /*worker*/, std::uint64_t& total)
    {
        total += summer.sum_of_squares;
        return exelix::Status::kIdle;
    }
} // namespace

int main()
{
    exelix::ThreadPool pool(exelix::ThreadCount::of(4));
    const exelix::Execution execution = exelix::Execution::on(pool);

    std::vector<Summer> summers;
    summers.reserve(kSummers);
    for (std::size_t summer = 0; summer < kSummers; ++summer)
    {
        summers.push_back(summer_of(summer));
    }
    std::uint64_t total = 0;
    // Every summer answers idle after its one step: a busy answer would be a mistake, and ends the run as bound
    // passed.
    const exelix::End end =
        exelix::Workers(execution, exelix::Schedule::kDeterministic)
            .run(summers, total, exelix::BusyTurnBound::of(0), exelix::Opening::kStep, sum_squares, add_to_total);

    Summer alone = summer_of(2);
    const exelix::Turn turn = exelix::Turn::outside_run(exelix::WorkerId{2}, exelix::Execution::serial());
    sum_squares(alone, turn);

    std::cout << "the squares of 1 to 4000 sum to " << total << ", " << end << '\n';
    std::cout << "the step alone sums the squares of 2001 to 3000 to " << alone.sum_of_squares << '\n';
    const bool correct = expect(end == exelix::End::kExhausted && total == 21'341'334'000,
                                "the run ends with every summer at rest, and the squares up to 4000 sum to "
                                "21341334000") &&
        expect(alone.sum_of_squares == 6'335'833'500 && !turn.is_halted(),
               "the step alone sums the squares of 2001 to 3000 to 6335833500, on a turn that is never halted");
    return correct ? 0 : 1;
}
