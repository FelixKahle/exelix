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

// Loops over two columns at once, on a pool of four threads and on the calling thread.
//
// The column `xs` holds the numbers 1 to 1000 and the column `ys` holds 1000 ones. The first loop walks both, item
// by item, and sets each y to 2x + y, so that the y beside x is 2x + 1. Then the sum of the products x y is worked
// out twice, part by part, 100 items at a time: by a reduction over the parts of both columns, and by a loop over
// their parts written by hand, in which each part sums its products into a place of its own and the sums of the
// parts are added in the order of the parts. The sum of x (2x + 1) for x from 1 to 1000 is twice the sum of the
// squares, 2 x 333833500, and the sum of the numbers, 500500: 668167500.
//
// It shows the loop over the items of several columns, one of which it reads and one of which it writes, and the
// reduction and the loop over their parts, each part of one column handed beside the same part of the other.

#include <cstddef>
#include <cstdint>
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

    // Sets each y to 2x + y, on `execution`.
    void scale(const exelix::Execution execution, const std::vector<std::uint64_t>& xs, std::vector<std::uint64_t>& ys)
    {
        execution.for_each(xs, ys, [](const std::size_t /*index*/, const std::uint64_t& x, std::uint64_t& y)
        {
            y = 2 * x + y;
        });
    }

    // The sum of the products x y, by a reduction over the parts of both columns, on `execution`.
    std::uint64_t dot(const exelix::Execution execution, const std::vector<std::uint64_t>& xs,
                      const std::vector<std::uint64_t>& ys)
    {
        constexpr std::size_t kPartSize = 100;
        const auto sum_of_products = [](const std::size_t /*part*/, const std::span<const std::uint64_t> part_of_xs,
                                        const std::span<const std::uint64_t> part_of_ys)
        {
            return std::inner_product(part_of_xs.begin(), part_of_xs.end(), part_of_ys.begin(), std::uint64_t{0});
        };
        return execution.reduce_parts(kPartSize, xs, ys, std::uint64_t{0}, sum_of_products, std::plus<>{});
    }

    // The sum of the products x y, by a loop over the parts of both columns written by hand, on `execution`.
    std::uint64_t dot_by_hand(const exelix::Execution execution, const std::vector<std::uint64_t>& xs,
                              std::vector<std::uint64_t>& ys)
    {
        constexpr std::size_t kPartSize = 100;
        std::vector<std::uint64_t> sums(exelix::Partition(xs.size(), kPartSize).part_count());
        execution.for_each_part(kPartSize, xs, ys,
                                [&sums](const std::size_t part, const std::span<const std::uint64_t> part_of_xs,
                                        const std::span<std::uint64_t> part_of_ys)
        {
            // The places were sized by a partition of the same columns, so there is one for every part.
            DCHECK(part < sums.size()) << "part " << part << " has no place among " << sums.size();
            sums[part] = std::inner_product(part_of_xs.begin(), part_of_xs.end(), part_of_ys.begin(), std::uint64_t{0});
        });

        return std::accumulate(sums.begin(), sums.end(), std::uint64_t{0});
    }

    // The sums of the products for 1000 numbers, on `execution`.
    struct Dots
    {
        std::uint64_t reduced;
        std::uint64_t by_hand;
    };

    Dots dots_of_numbers(const exelix::Execution execution)
    {
        std::vector<std::uint64_t> xs(1000);
        std::iota(xs.begin(), xs.end(), std::uint64_t{1});
        std::vector<std::uint64_t> ys(xs.size(), 1);
        scale(execution, xs, ys);
        return Dots{
            .reduced = dot(execution, xs, ys),
            .by_hand = dot_by_hand(execution, xs, ys),
        };
    }
} // namespace

int main()
{
    exelix::ThreadPool pool(exelix::ThreadCount::of(4));

    const Dots on_one_thread = dots_of_numbers(exelix::Execution::serial());
    const Dots on_four_threads = dots_of_numbers(exelix::Execution::on(pool));

    std::cout << "the sum of x (2x + 1) for x up to 1000 is " << on_one_thread.reduced << '\n';
    const bool correct =
        expect(on_one_thread.reduced == 668'167'500, "the sum of x (2x + 1) up to 1000 is 668167500") &&
        expect(on_one_thread.by_hand == on_one_thread.reduced, "the loop written by hand gives the same sum") &&
        expect(on_four_threads.reduced == on_one_thread.reduced && on_four_threads.by_hand == on_one_thread.reduced,
               "the sums are the same on the pool");
    return correct ? 0 : 1;
}
