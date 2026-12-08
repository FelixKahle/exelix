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
/// What a worker does first in a run: `Opening`, a step or an exchange.
///
/// Which comes first belongs to the step and the exchange, which the author of the algorithm writes, so it is handed
/// to `Workers::run` beside them. It prints as its word, `step` or `exchange`, through `AbslStringify`,
/// `std::formatter` and `operator<<`.
///
/// The file uses `printing.h` and `attributes.h` of the library, and Abseil's printing. A run of workers and its
/// drivers use it.

#ifndef EXELIX_TURNS_OPENING_H_4B33C1CC_CAC2_498E_8799_7E1364FD5896
#define EXELIX_TURNS_OPENING_H_4B33C1CC_CAC2_498E_8799_7E1364FD5896

#include <concepts>
#include <format>
#include <ostream>
#include <string>

#include "absl/strings/str_cat.h"

#include "exelix/base/attributes.h"
#include "exelix/base/printing.h"

namespace exelix
{
    /// What every worker of a run does first: a step, or an exchange. It prints as its word: `step`, `exchange`.
    enum class Opening
    {
        /// Every worker takes a step first, and then makes its exchange: the run opens with a turn of every worker.
        kStep,

        /// Every worker makes an exchange first, with no step before it, in the order of the workers' ids. Its
        /// answer means what an answer always means: busy and rouse give a turn and count against the bound, idle
        /// rests until a rouse, and stop ends the run. A worker that takes its work from the shared state so starts
        /// with work, and its step need not guard against starting empty.
        kExchange,
    };

    /// Prints the opening as its word: `step`, `exchange`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param opening The opening to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    EXELIX_NOINLINE void AbslStringify(Sink& sink, const Opening opening)
    {
        switch (opening)
        {
        case Opening::kStep:
            sink.Append("step");
            return;
        case Opening::kExchange:
            sink.Append("exchange");
            return;
        }
        EXELIX_UNREACHABLE();
    }

    /// Writes the text `AbslStringify` writes, `step`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param opening The opening to print.
    /// @return `stream`.
    EXELIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const Opening opening)
    {
        return stream << absl::StrCat(opening);
    }
} // namespace exelix

/// `std::format` prints an opening as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<exelix::Opening>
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

    /// Writes `step` or `exchange` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param opening The opening to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    EXELIX_NOINLINE typename FormatContext::iterator format(const exelix::Opening opening, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(opening), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace exelix
{
    static_assert(std::formattable<Opening, char>);
} // namespace exelix

#endif // EXELIX_TURNS_OPENING_H_4B33C1CC_CAC2_498E_8799_7E1364FD5896
