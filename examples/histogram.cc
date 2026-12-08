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

// A histogram of the last digits of the squares of the numbers 0 to 9999, counted by a reduction over parts of 1000
// numbers, on the calling thread and on a pool of four threads.
//
// The work of each part counts the last digits of its own squares into a histogram of ten bins, which it returns.
// The fold adds the histograms of the parts bin by bin, from an empty one, in the order of the parts.
//
// A square ends in the digit that the square of its root's last digit ends in: roots that end in 0 to 9 give squares
// that end in 0, 1, 4, 9, 6, 5, 6, 9, 4 and 1. Of the numbers 0 to 9999, a thousand end in each digit. So a thousand
// squares end in 0 and a thousand in 5, two thousand each end in 1, 4, 6 and 9, and none ends in 2, 3, 7 or 8.
//
// It shows a reduction whose value is no number: each part returns a histogram, and the fold adds one histogram into
// the one reduced so far.

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <iostream>
#include <numeric>
#include <span>
#include <string_view>
#include <vector>

#include "absl/log/check.h"

#include "exelix/exelix.h"

namespace
{
    bool expect(const bool holds, const std::string_view what)
    {
        if (!holds)
        {
            std::cerr << "wrong answer: " << what << '\n';
        }
        return holds;
    }

    // How many squares end in each digit, 0 to 9.
    using Histogram = std::array<std::size_t, 10>;

    // The histogram of the last digits of the squares of `numbers`, worked out on `execution`.
    Histogram last_digits_of_squares(const exelix::Execution execution, const std::vector<std::size_t>& numbers)
    {
        constexpr std::size_t kPartSize = 1000;
        return execution.reduce_parts(kPartSize, numbers, Histogram{},
                                      [](const std::size_t /*part*/, const std::span<const std::size_t> part_of_numbers)
        {
            Histogram bins{};
            for (const std::size_t number : part_of_numbers)
            {
                const std::size_t digit = number * number % 10;
                DCHECK(digit < bins.size()) << "a last digit is below 10, not " << digit;
                ++bins[digit];
            }
            return bins;
        }, [](Histogram reduced, const Histogram& bins_of_part)
        {
            std::ranges::transform(reduced, bins_of_part, reduced.begin(), std::plus<>{});
            return reduced;
        });
    }

    void print(const exelix::Execution execution, const Histogram& histogram)
    {
        std::cout << execution << ':';
        for (const std::size_t count : histogram)
        {
            std::cout << ' ' << count;
        }
        std::cout << '\n';
    }
} // namespace

int main()
{
    exelix::ThreadPool pool(exelix::ThreadCount::of(4));
    const exelix::Execution serial = exelix::Execution::serial();
    const exelix::Execution on_pool = exelix::Execution::on(pool);

    std::vector<std::size_t> numbers(10'000);
    std::iota(numbers.begin(), numbers.end(), std::size_t{0});
    const Histogram on_one_thread = last_digits_of_squares(serial, numbers);
    const Histogram on_four_threads = last_digits_of_squares(on_pool, numbers);

    print(serial, on_one_thread);
    print(on_pool, on_four_threads);
    const bool correct = expect(on_one_thread == Histogram{1000, 2000, 0, 0, 2000, 1000, 2000, 0, 0, 2000},
                                "the squares of 0 to 9999 end in 0 to 9 as often as worked out by hand") &&
        expect(on_four_threads == on_one_thread, "the histogram is the same on the pool");
    return correct ? 0 : 1;
}
