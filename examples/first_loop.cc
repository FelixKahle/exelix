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

// The sum of the squares of the numbers 1 to 1000, worked out twice by the same function: once on the calling
// thread, once on a pool of four threads.
//
// The function fills a column with the squares, by a loop over the items of the column. Then it sums the column by
// a reduction over parts of 100 items: each part is summed on its own, and the sums of the parts are added in the
// order of the parts. The sum of the squares up to n is n (n + 1) (2n + 1) / 6, which for 1000 is 333833500.
//
// It shows a pool and the two executions, the loop over the items of a column and the reduction over its parts, and
// that work written against an execution runs serially or on a pool as its caller chooses.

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
    bool expect(const bool holds, const std::string_view what)
    {
        if (!holds)
        {
            std::cerr << "wrong answer: " << what << '\n';
        }
        return holds;
    }

    // The sum of the squares of the numbers 1 to `count`, worked out on `execution`.
    std::uint64_t sum_of_squares(const exelix::Execution execution, const std::size_t count)
    {
        std::vector<std::uint64_t> squares(count);
        execution.for_each(squares, [](const std::size_t index, std::uint64_t& square)
        {
            square = (index + 1) * (index + 1);
        });

        constexpr std::size_t kPartSize = 100;
        return execution.reduce_parts(kPartSize, squares, std::uint64_t{0},
                                      [](const std::size_t /*part*/, const std::span<const std::uint64_t> items)
        {
            return std::accumulate(items.begin(), items.end(), std::uint64_t{0});
        }, std::plus<>{});
    }
} // namespace

int main()
{
    exelix::ThreadPool pool(exelix::ThreadCount::of(4));
    const exelix::Execution serial = exelix::Execution::serial();
    const exelix::Execution on_pool = exelix::Execution::on(pool);

    const std::uint64_t on_one_thread = sum_of_squares(serial, 1000);
    const std::uint64_t on_four_threads = sum_of_squares(on_pool, 1000);

    std::cout << serial << ": " << on_one_thread << '\n';
    std::cout << on_pool << ": " << on_four_threads << '\n';
    const bool correct = expect(on_one_thread == 333'833'500, "the sum of the squares up to 1000 is 333833500") &&
        expect(on_four_threads == on_one_thread, "the sum is the same on the pool");
    return correct ? 0 : 1;
}
