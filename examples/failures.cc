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

// Work that can fail, a search that ends early, and an empty column, on a pool of as many threads as the hardware
// runs at a time.
//
// The column `lines` holds twelve lines of text, each meant to be a whole number. A loop over the items of `lines`
// and of a second column, `numbers`, reads each line into the number beside it. A line that is no number, or a
// number too large for 64 bits, is read into an error instead, which stays in its place: the loop knows nothing of
// it, and ends as every loop ends, once every piece has returned. Ten of the lines are the numbers 1 to 10;
// "twelve", line 7, is no number, and "99999999999999999999", line 11, is larger than 2^64.
//
// Then the numbers are added up by a reduction over parts of four, each part's value the sum of its numbers and the
// count of its errors: the numbers sum to 55, and two lines cannot be read.
//
// Then a search asks whether any line cannot be read, and ends early: every piece reads a flag first, and the piece
// that finds such a line sets it, so a piece that begins after that returns at once. Which pieces ran their work
// depends on timing, so the search answers only what does not: that there is such a line.
//
// Last, the reduction is run over an empty column: there is no part, so its work is never called, and the result is
// its initial value, a sum of 0 and no error.
//
// The pool's size is the hardware's, which differs from machine to machine, so nothing the program prints depends on
// it; every result is held against the serial execution's.
//
// It shows work that can fail without exceptions, recording the failure in its place and in its part's value; a loop
// whose pieces end early once one of them has found what the loop looks for; a reduction over an empty column; and a
// pool sized by `ThreadCount::hardware()`.

#include <atomic>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iostream>
#include <memory>
#include <span>
#include <string_view>
#include <system_error>
#include <utility>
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

    // Why a line was not read into a number.
    enum class ReadError
    {
        // The line is no whole number of digits alone.
        kNotANumber,

        // The line is a number larger than 64 bits hold.
        kTooLarge,
    };

    std::string_view describe(const ReadError error)
    {
        switch (error)
        {
        case ReadError::kNotANumber:
            return "not a number";
        case ReadError::kTooLarge:
            return "too large";
        }
        std::unreachable();
    }

    // A line read into a number, or the error it was read into.
    using Read = std::expected<std::uint64_t, ReadError>;

    Read read_number(const std::string_view line)
    {
        std::uint64_t number = 0;
        const char* const first = std::to_address(line.begin());
        const char* const end = std::to_address(line.end());
        const std::from_chars_result read = std::from_chars(first, end, number);
        if (read.ec == std::errc::result_out_of_range)
        {
            return std::unexpected(ReadError::kTooLarge);
        }
        if (read.ec != std::errc{} || read.ptr != end)
        {
            return std::unexpected(ReadError::kNotANumber);
        }
        return number;
    }

    // Each line of `lines` read into the number beside it, on `execution`.
    std::vector<Read> read_numbers(const exelix::Execution execution, const std::vector<std::string_view>& lines)
    {
        std::vector<Read> numbers(lines.size());
        execution.for_each(lines, numbers, [](const std::size_t /*index*/, const std::string_view& line, Read& number)
        {
            number = read_number(line);
        });
        return numbers;
    }

    // What the numbers of a part, or of every part, add up to: their sum, and how many lines were read into an error.
    struct Total
    {
        std::uint64_t sum = 0;
        std::size_t errors = 0;

        friend bool operator==(const Total&, const Total&) = default;
    };

    // The total of `numbers`, by a reduction over parts of four, on `execution`.
    Total total_of(const exelix::Execution execution, const std::vector<Read>& numbers)
    {
        constexpr std::size_t kPartSize = 4;
        return execution.reduce_parts(kPartSize, numbers, Total{},
                                      [](const std::size_t /*part*/, const std::span<const Read> part_of_numbers)
        {
            Total total;
            for (const Read& number : part_of_numbers)
            {
                if (number.has_value())
                {
                    total.sum += *number;
                }
                else
                {
                    ++total.errors;
                }
            }
            return total;
        }, [](const Total& reduced, const Total& total_of_part)
        {
            return Total{
                .sum = reduced.sum + total_of_part.sum,
                .errors = reduced.errors + total_of_part.errors,
            };
        });
    }

    // Whether a line of `lines` cannot be read, searched for on `execution`. The search ends early: the piece that
    // finds such a line sets a flag, and a piece that begins after it returns at once.
    bool has_unreadable_line(const exelix::Execution execution, const std::vector<std::string_view>& lines)
    {
        std::atomic<bool> found{false};
        execution.for_each(lines, [&found](const std::size_t /*index*/, const std::string_view& line)
        {
            // Relaxed: the flag carries no other data, and a piece that reads it late only does work that was not
            // needed.
            if (found.load(std::memory_order_relaxed))
            {
                return;
            }
            if (!read_number(line).has_value())
            {
                // Relaxed, as the read above: whoever reads the flag reads nothing else that this piece wrote.
                found.store(true, std::memory_order_relaxed);
            }
        });
        // Relaxed: the loop has returned, and its caller sees what every piece wrote.
        return found.load(std::memory_order_relaxed);
    }

    // Prints each line of `lines` that was read into an error, with its number from 1 and the error, in their order.
    void print_errors(const std::vector<std::string_view>& lines, const std::vector<Read>& numbers)
    {
        DCHECK(numbers.size() == lines.size())
            << "every line is read into one number, but " << lines.size() << " lines have " << numbers.size();
        for (std::size_t line = 0; line < lines.size(); ++line)
        {
            const Read& number = numbers[line];
            if (!number.has_value())
            {
                std::cout << "line " << line + 1 << ", \"" << lines[line] << "\": " << describe(number.error()) << '\n';
            }
        }
    }
} // namespace

int main()
{
    // As many threads as the hardware runs at a time, the calling thread included: a number that differs from machine
    // to machine, which is why nothing printed depends on it.
    exelix::ThreadPool pool(exelix::ThreadCount::hardware());
    const exelix::Execution on_pool = exelix::Execution::on(pool);
    const exelix::Execution serial = exelix::Execution::serial();

    const std::vector<std::string_view> lines{
        "1", "2", "3", "4", "5", "6", "twelve", "7", "8", "9", "99999999999999999999", "10",
    };
    const std::vector<Read> numbers = read_numbers(on_pool, lines);
    const Total total = total_of(on_pool, numbers);
    const bool is_any_unreadable = has_unreadable_line(on_pool, lines);
    const std::vector<Read> no_numbers;
    const Total total_of_none = total_of(on_pool, no_numbers);

    print_errors(lines, numbers);
    std::cout << "the numbers sum to " << total.sum << ", and " << total.errors << " lines cannot be read\n";
    std::cout << "a line that cannot be read: " << (is_any_unreadable ? "yes" : "no") << '\n';
    std::cout << "no lines: the sum is " << total_of_none.sum << ", and " << total_of_none.errors
              << " lines cannot be read\n";
    const bool correct = expect(numbers == read_numbers(serial, lines), "every line is read alike on the pool") &&
        expect(numbers.size() == 12 && numbers[6] == std::unexpected(ReadError::kNotANumber) &&
                   numbers[10] == std::unexpected(ReadError::kTooLarge),
               "line 7 is no number and line 11 is too large") &&
        expect(total == Total{.sum = 55, .errors = 2} && total == total_of(serial, numbers),
               "the numbers 1 to 10 sum to 55, and two lines cannot be read") &&
        expect(is_any_unreadable && has_unreadable_line(serial, lines), "a line cannot be read") &&
        expect(total_of_none == Total{}, "an empty column reduces to the initial value");
    return correct ? 0 : 1;
}
