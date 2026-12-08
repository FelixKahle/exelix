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

/// @file
/// How many threads work runs on: `ThreadCount`.
///
/// A thread count is a type of its own, so that it is no number that could be a part length or a bound on turns, and
/// so that it is never zero. It is made by a maker that says what it is: `ThreadCount::of(8)`, `ThreadCount::one()`,
/// `ThreadCount::hardware()`. It prints as `8 threads` through `AbslStringify`, `std::formatter` and `operator<<`.
///
/// The file uses `printing.h` and `attributes.h` of the library, and Abseil's checks and printing. The pool and the
/// execution use it.

#ifndef EXELIX_POOL_THREAD_COUNT_H_2F5C6052_6493_4A20_A13D_A73D0C804416
#define EXELIX_POOL_THREAD_COUNT_H_2F5C6052_6493_4A20_A13D_A73D0C804416

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <format>
#include <ostream>
#include <string>
#include <thread>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"

#include "exelix/base/attributes.h"
#include "exelix/base/printing.h"

namespace exelix
{
    /// How many threads work runs on, the calling thread included: one is the calling thread alone, and `n` is the
    /// calling thread and `n - 1` threads of a pool.
    ///
    /// At least 1. Trivially copyable. It prints as `8 threads`, and one as `1 thread`.
    class ThreadCount
    {
    public:
        /// Exactly `count` threads.
        ///
        /// @param count The number of threads, the calling thread included.
        /// @return The count.
        /// @pre `count >= 1`.
        [[nodiscard]] static constexpr ThreadCount of(const std::size_t count)
        {
            DCHECK(count >= 1) << "called `ThreadCount::of` with " << count << " threads; work runs on at least 1";

            return ThreadCount(count);
        }

        /// One thread: the calling thread alone, so that a pool of it starts no thread.
        ///
        /// @return The count of one.
        [[nodiscard]] static constexpr ThreadCount one()
        {
            return ThreadCount(1);
        }

        /// The threads the hardware runs at a time, as the standard library tells them, and one where it cannot
        /// tell. One call of `std::thread::hardware_concurrency`, which asks the system each time.
        ///
        /// @return The count of the hardware's threads, at least 1.
        [[nodiscard]] static ThreadCount hardware()
        {
            // The standard library answers 0 where it cannot tell; work runs on at least the calling thread.
            return ThreadCount(std::max(std::size_t{1}, std::size_t{std::thread::hardware_concurrency()}));
        }

        /// The number of threads.
        ///
        /// @return The count, the calling thread included: at least 1.
        [[nodiscard]] constexpr std::size_t count() const
        {
            return count_;
        }

        /// Whether two counts are the same number.
        [[nodiscard]] friend constexpr bool operator==(ThreadCount, ThreadCount) = default;

        /// Prints the count as `8 threads`, and one as `1 thread`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param count The count to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        EXELIX_NOINLINE friend void AbslStringify(Sink& sink, const ThreadCount count)
        {
            absl::Format(&sink, "%d %s", count.count_, count.count_ == 1 ? "thread" : "threads");
        }

        /// Writes the text `AbslStringify` writes, `8 threads`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param count The count to print.
        /// @return `stream`.
        EXELIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const ThreadCount count)
        {
            return stream << absl::StrCat(count);
        }

    private:
        /// The count `count`, which the makers have made at least 1.
        ///
        /// @param count The number of threads.
        constexpr explicit ThreadCount(const std::size_t count)
            : count_(count)
        {
        }

        /// The number of threads, the calling thread included: at least 1.
        std::size_t count_;
    };
} // namespace exelix

/// `std::format` prints a thread count as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<exelix::ThreadCount>
{
public:
    /// Reads the specification of the text, as for a string.
    ///
    /// @param context The specification.
    /// @return The end of the specification read.
    constexpr std::format_parse_context::iterator parse(std::format_parse_context& context)
    {
        return text_formatter_.parse(context);
    }

    /// Writes `8 threads` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param count The count to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    EXELIX_NOINLINE typename FormatContext::iterator format(const exelix::ThreadCount count,
                                                            FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(count), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace exelix
{
    static_assert(std::formattable<ThreadCount, char>);
} // namespace exelix

#endif // EXELIX_POOL_THREAD_COUNT_H_2F5C6052_6493_4A20_A13D_A73D0C804416
