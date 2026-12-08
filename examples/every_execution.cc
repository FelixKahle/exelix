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

// A sum of floating-point numbers that is the same on every execution, and the way to test that it is: the sum of
// 1 / k^2 for k from 1 to 100000, worked out by one function on the calling thread and on pools of one, two and
// eight threads, each result held against the serial one.
//
// The function fills a column with the terms, by a loop over its items, and adds them up by a reduction over parts of
// 1000 terms. The sum of a part is added up in the order of its terms, and the sums of the parts are added in the
// order of the parts, from 0, wherever the parts ran. So every execution makes the same additions in the same order,
// and gives the same number, to the last bit. A plain loop over the same terms adds them in another order, and gives
// a number that differs in its last digits: floating-point addition depends on its order.
//
// The sum of 1 / k^2 over every k is pi^2 / 6, and what the terms past n add is close to 1 / n, closer than 1 / n^2:
// the sum up to 100000 is pi^2 / 6 - 1 / 100000 = 1.64492406685 to within 1e-9.
//
// Last, the sums up to 10, 100, 1000, 10000 and 100000 terms are worked out at once, each the task of one item of a
// loop over the column of the counts, and each task runs its own loop and reduction on the same execution. Each sum up
// to n lies within 1 / n^2 of pi^2 / 6 - 1 / n, and the five are the same on every execution.
//
// It shows a floating-point reduction that is the same on every execution, a loop over a list of tasks whose tasks
// run loops of their own, and how code written against an execution is tested: on the serial execution and on pools
// of several sizes, every result compared with the serial one, to the bit.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <numeric>
#include <span>
#include <string_view>
#include <vector>

#include "exelix/exelix.h"

namespace
{
    constexpr std::size_t kTerms = 100'000;
    // The counts of terms of the sums worked out at once.
    constexpr std::array<std::size_t, 5> kCounts{10, 100, 1000, 10'000, 100'000};

    bool expect(const bool holds, const std::string_view what)
    {
        if (!holds)
        {
            std::cerr << "wrong answer: " << what << '\n';
        }
        return holds;
    }

    // The terms 1 / k^2 for k from 1 to `count`, filled on `execution`.
    std::vector<double> inverse_squares(const exelix::Execution execution, const std::size_t count)
    {
        std::vector<double> terms(count);
        execution.for_each(terms, [](const std::size_t index, double& term)
        {
            // Exact: a whole number below 2^53 converts to a double without rounding.
            const auto k = static_cast<double>(index + 1);
            term = 1.0 / (k * k);
        });
        return terms;
    }

    // The sum of 1 / k^2 for k from 1 to `count`, worked out on `execution`.
    double sum_of_inverse_squares(const exelix::Execution execution, const std::size_t count)
    {
        const std::vector<double> terms = inverse_squares(execution, count);
        constexpr std::size_t kPartSize = 1000;
        return execution.reduce_parts(kPartSize, terms, 0.0,
                                      [](const std::size_t /*part*/, const std::span<const double> part_of_terms)
        {
            return std::accumulate(part_of_terms.begin(), part_of_terms.end(), 0.0);
        }, std::plus<>{});
    }

    // The sum of 1 / k^2 for k from 1 to a count of terms.
    struct SumUpTo
    {
        std::size_t count = 0;
        double sum = 0.0;

        friend bool operator==(const SumUpTo&, const SumUpTo&) = default;
    };

    // The sums of 1 / k^2 up to each of `kCounts` terms, each the task of one item of a loop on `execution`, which
    // runs a loop and a reduction of its own on the same execution.
    std::array<SumUpTo, kCounts.size()> sums_up_to_each_count(const exelix::Execution execution)
    {
        std::array<SumUpTo, kCounts.size()> sums{};
        execution.for_each(kCounts, sums,
                           [execution](const std::size_t /*task*/, const std::size_t& count, SumUpTo& sum_up_to)
        {
            sum_up_to = SumUpTo{
                .count = count,
                .sum = sum_of_inverse_squares(execution, count),
            };
        });
        return sums;
    }

    // Whether the sum up to n lies within 1 / n^2 of pi^2 / 6 - 1 / n.
    bool is_close(const SumUpTo& sum_up_to)
    {
        // Exact: each count is below 2^53.
        const auto count = static_cast<double>(sum_up_to.count);
        return std::abs(sum_up_to.sum - (std::numbers::pi * std::numbers::pi / 6.0 - 1.0 / count)) <
            1.0 / (count * count);
    }
} // namespace

int main()
{
    exelix::ThreadPool pool_of_one(exelix::ThreadCount::of(1));
    exelix::ThreadPool pool_of_two(exelix::ThreadCount::of(2));
    exelix::ThreadPool pool_of_eight(exelix::ThreadCount::of(8));
    const std::array<exelix::Execution, 4> executions{
        exelix::Execution::serial(),
        exelix::Execution::on(pool_of_one),
        exelix::Execution::on(pool_of_two),
        exelix::Execution::on(pool_of_eight),
    };

    const double serial_sum = sum_of_inverse_squares(exelix::Execution::serial(), kTerms);
    bool is_same_everywhere = true;
    for (const exelix::Execution execution : executions)
    {
        const double sum = sum_of_inverse_squares(execution, kTerms);
        std::cout << execution << ": " << std::setprecision(17) << sum << '\n';
        is_same_everywhere = is_same_everywhere && sum == serial_sum;
    }

    const std::vector<double> terms = inverse_squares(exelix::Execution::serial(), kTerms);
    const double plain_sum = std::accumulate(terms.begin(), terms.end(), 0.0);
    std::cout << "a plain loop: " << std::setprecision(17) << plain_sum << '\n';

    const std::array<SumUpTo, kCounts.size()> serial_sums = sums_up_to_each_count(exelix::Execution::serial());
    bool are_sums_same_everywhere = true;
    for (const exelix::Execution execution : executions)
    {
        are_sums_same_everywhere = are_sums_same_everywhere && sums_up_to_each_count(execution) == serial_sums;
    }

    // Exact, as above: 100000 is below 2^53.
    const double close_to = std::numbers::pi * std::numbers::pi / 6.0 - 1.0 / static_cast<double>(kTerms);
    const bool correct =
        expect(std::abs(serial_sum - close_to) < 1e-9, "the sum up to 100000 is pi^2 / 6 - 1 / 100000 within 1e-9") &&
        expect(is_same_everywhere, "the sum is the same, to the bit, on every execution") &&
        expect(std::ranges::all_of(serial_sums, is_close),
               "each sum up to n lies within 1 / n^2 of pi^2 / 6 - 1 / n") &&
        expect(are_sums_same_everywhere, "the sums worked out at once are the same on every execution");
    return correct ? 0 : 1;
}
