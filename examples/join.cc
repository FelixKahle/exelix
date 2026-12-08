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

// Three joins, each on a pool of four threads.
//
// The first counts the primes below 10000 by halving: the count of a range is the count of its lower half and the
// count of its upper half, the two worked out as the two sides of a join, down to ranges of 500 numbers that are
// counted one by one. There are 1229 primes below 10000.
//
// The second joins sides that return nothing: one fills a column with the squares of 1 to 10, the other fills another
// column with their cubes. The squares sum to 385 and the cubes to 3025.
//
// The third joins three sides, each of which returns a value of a type of its own: the least, the greatest and the
// sum of the 25 primes below 100, which are 2, 97 and 1060.
//
// It shows the join of sides that return nothing and of sides that return values, of two sides and of three, and a
// join inside a join.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <numeric>
#include <string_view>
#include <vector>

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

    // The primes from `first` up to `end`, which is not among them, in their order.
    std::vector<std::uint64_t> primes_between(const std::uint64_t first, const std::uint64_t end)
    {
        std::vector<std::uint64_t> primes;
        for (std::uint64_t number = first; number < end; ++number)
        {
            if (is_prime(number))
            {
                primes.push_back(number);
            }
        }
        return primes;
    }

    // The count of the primes from `first` up to `end`, which is not among them, worked out on `execution`.
    std::size_t count_primes(const exelix::Execution execution, const std::uint64_t first, const std::uint64_t end)
    {
        if (end - first <= 500)
        {
            return primes_between(first, end).size();
        }

        const std::uint64_t middle = first + (end - first) / 2;
        const auto [low, high] = execution.join(
            [execution, first, middle]
        {
            return count_primes(execution, first, middle);
        }, [execution, middle, end]
        {
            return count_primes(execution, middle, end);
        });
        return low + high;
    }
} // namespace

int main()
{
    exelix::ThreadPool pool(exelix::ThreadCount::of(4));
    const exelix::Execution execution = exelix::Execution::on(pool);

    const std::size_t primes_below_10000 = count_primes(execution, 0, 10'000);

    std::array<std::uint64_t, 10> squares{};
    std::array<std::uint64_t, 10> cubes{};
    execution.join(
        [&squares]
    {
        std::uint64_t number = 1;
        for (std::uint64_t& square : squares)
        {
            square = number * number;
            ++number;
        }
    }, [&cubes]
    {
        std::uint64_t number = 1;
        for (std::uint64_t& cube : cubes)
        {
            cube = number * number * number;
            ++number;
        }
    });
    const std::uint64_t sum_of_squares = std::accumulate(squares.begin(), squares.end(), std::uint64_t{0});
    const std::uint64_t sum_of_cubes = std::accumulate(cubes.begin(), cubes.end(), std::uint64_t{0});

    const std::vector<std::uint64_t> primes = primes_between(0, 100);
    const auto [least, greatest, sum] = execution.join(
        [&primes]
    {
        return std::ranges::min(primes);
    },
        [&primes]
    {
        return std::ranges::max(primes);
    }, [&primes]
    {
        return std::accumulate(primes.begin(), primes.end(), std::uint64_t{0});
    });

    std::cout << "primes below 10000: " << primes_below_10000 << '\n';
    std::cout << "squares of 1 to 10 sum to " << sum_of_squares << ", cubes to " << sum_of_cubes << '\n';
    std::cout << "the " << primes.size() << " primes below 100 run from " << least << " to " << greatest
              << " and sum to " << sum << '\n';
    const bool correct = expect(primes_below_10000 == 1229, "there are 1229 primes below 10000") &&
        expect(sum_of_squares == 385 && sum_of_cubes == 3025, "the squares sum to 385 and the cubes to 3025") &&
        expect(primes.size() == 25 && least == 2 && greatest == 97 && sum == 1060,
               "the 25 primes below 100 run from 2 to 97 and sum to 1060");
    return correct ? 0 : 1;
}
