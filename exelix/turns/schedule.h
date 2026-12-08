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
/// The order in which the workers of a run take their turns: `Schedule`.
///
/// It prints as its word, `deterministic` or `opportunistic`, through `AbslStringify`, `std::formatter` and
/// `operator<<`.
///
/// The file uses `printing.h` and `attributes.h` of the library, and Abseil's printing. `workers.h` uses it.

#ifndef EXELIX_TURNS_SCHEDULE_H_2278BAD1_CCE3_449C_BCA8_51E1938E39CF
#define EXELIX_TURNS_SCHEDULE_H_2278BAD1_CCE3_449C_BCA8_51E1938E39CF

#include <concepts>
#include <format>
#include <ostream>
#include <string>

#include "absl/strings/str_cat.h"

#include "exelix/base/attributes.h"
#include "exelix/base/printing.h"

namespace exelix
{
    /// The order in which the workers of a run take their turns and make their exchanges. It prints as its word:
    /// `deterministic`, `opportunistic`.
    enum class Schedule
    {
        /// In rounds: every worker due takes its step, then the exchanges of the round are made in worker order,
        /// and the workers whose answers go on form the next round. Where the steps and the exchanges are
        /// deterministic themselves, a run gives the same result on every execution, serial or on a pool of any
        /// number of threads.
        kDeterministic,

        /// First come, first served: a worker's exchange is made as soon as its step ends, and its next step begins
        /// at once. No worker waits for a round, so a fast worker takes more turns than a slow one. The run is not
        /// deterministic on a pool: its result may depend on the timing of the threads.
        kOpportunistic,
    };

    /// Prints the schedule as its word: `deterministic`, `opportunistic`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param schedule The schedule to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    EXELIX_NOINLINE void AbslStringify(Sink& sink, const Schedule schedule)
    {
        switch (schedule)
        {
        case Schedule::kDeterministic:
            sink.Append("deterministic");
            return;
        case Schedule::kOpportunistic:
            sink.Append("opportunistic");
            return;
        }
        EXELIX_UNREACHABLE();
    }

    /// Writes the text `AbslStringify` writes, `deterministic`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param schedule The schedule to print.
    /// @return `stream`.
    EXELIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const Schedule schedule)
    {
        return stream << absl::StrCat(schedule);
    }
} // namespace exelix

/// `std::format` prints a schedule as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<exelix::Schedule>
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

    /// Writes `deterministic` or `opportunistic` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param schedule The schedule to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    EXELIX_NOINLINE typename FormatContext::iterator format(const exelix::Schedule schedule,
                                                            FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(schedule), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace exelix
{
    static_assert(std::formattable<Schedule, char>);
} // namespace exelix

#endif // EXELIX_TURNS_SCHEDULE_H_2278BAD1_CCE3_449C_BCA8_51E1938E39CF
