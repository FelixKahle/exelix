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

// A grid of 50 rows of 40 cells, on a pool of four threads, held as one flat column, row after row: the cell in row
// r and column c is item 40 r + c. A loop over parts of 40 items walks it row by row, each part one row, and the work
// of a part walks the cells of its row in a loop of its own.
//
// The first loop sets each cell to (r + 1)(c + 1), a times table. The second adds each row up into a place of its
// own, cell by cell. Different threads write their rows' places at the same time, many times each, so each place
// stands on lines of the cache of its own, as a `CachePadded` value: a place that shared a line with its neighbour
// would take that line from the other thread at every write.
//
// Row r sums to (r + 1)(1 + 2 + ... + 40) = 820 (r + 1): the first row to 820, the last to 41000. The grid sums to
// 820 (1 + 2 + ... + 50) = 820 x 1275 = 1045500.
//
// It shows the rows of a grid as the parts of one flat column, a loop inside the work of a part, and places that
// different threads write side by side, each padded to lines of its own.

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <span>
#include <string_view>
#include <vector>

#include "absl/log/check.h"

#include "exelix/exelix.h"

namespace
{
    constexpr std::size_t kWidth = 40;
    constexpr std::size_t kHeight = 50;

    bool expect(const bool holds, const std::string_view what)
    {
        if (!holds)
        {
            std::cerr << "wrong answer: " << what << '\n';
        }
        return holds;
    }

    // Sets the cell in row r and column c to (r + 1)(c + 1), on `execution`.
    void fill_times_table(const exelix::Execution execution, std::vector<std::uint64_t>& cells)
    {
        execution.for_each_part(kWidth, cells, [](const std::size_t row, const std::span<std::uint64_t> cells_of_row)
        {
            std::size_t column = 0;
            for (std::uint64_t& cell : cells_of_row)
            {
                cell = (row + 1) * (column + 1);
                ++column;
            }
        });
    }

    // The sum of each row of `cells`, each in a place of its own, worked out on `execution`.
    std::vector<exelix::CachePadded<std::uint64_t>> sum_rows(const exelix::Execution execution,
                                                             const std::vector<std::uint64_t>& cells)
    {
        std::vector<exelix::CachePadded<std::uint64_t>> row_sums(cells.size() / kWidth);
        execution.for_each_part(kWidth, cells,
                                [&row_sums](const std::size_t row, const std::span<const std::uint64_t> cells_of_row)
        {
            // There is one place per row, and the loop hands out the rows of the grid alone.
            DCHECK(row < row_sums.size()) << "row " << row << " has no place among " << row_sums.size();
            for (const std::uint64_t cell : cells_of_row)
            {
                *row_sums[row] += cell;
            }
        });
        return row_sums;
    }
} // namespace

int main()
{
    exelix::ThreadPool pool(exelix::ThreadCount::of(4));
    const exelix::Execution execution = exelix::Execution::on(pool);

    std::vector<std::uint64_t> cells(kWidth * kHeight);
    fill_times_table(execution, cells);
    const std::vector<exelix::CachePadded<std::uint64_t>> row_sums = sum_rows(execution, cells);

    std::uint64_t grid_sum = 0;
    bool are_rows_right = true;
    std::size_t row = 0;
    for (const exelix::CachePadded<std::uint64_t>& row_sum : row_sums)
    {
        grid_sum += *row_sum;
        are_rows_right = are_rows_right && *row_sum == 820 * (row + 1);
        ++row;
    }

    std::cout << kHeight << " rows of " << kWidth << " cells: the first row sums to " << *row_sums.front()
              << ", the last to " << *row_sums.back() << ", the grid to " << grid_sum << '\n';
    // The distance is the target's own, so what is printed is how many of it a padded sum takes, the same on every
    // target: a sum of 8 bytes fits in one distance, which is never smaller than 16 bytes.
    constexpr std::size_t kDistance = exelix::CachePadded<std::uint64_t>::kAlignment;
    constexpr std::size_t kDistances = sizeof(exelix::CachePadded<std::uint64_t>) / kDistance;
    std::cout << "a row's sum takes " << sizeof(std::uint64_t) << " bytes, and padded, " << kDistances
              << " distance of its own\n";
    const bool correct = expect(row_sums.size() == kHeight && are_rows_right, "row r sums to 820 (r + 1)") &&
        expect(grid_sum == 1'045'500, "the grid sums to 1045500") &&
        expect(sizeof(exelix::CachePadded<std::uint64_t>) == kDistance, "a padded sum takes one distance");
    return correct ? 0 : 1;
}
