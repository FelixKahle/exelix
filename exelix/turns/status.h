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
/// What a worker answers at its exchange, `Status`; what an exchange is, `WorkerExchange`; and how a run ends, `End`.
///
/// Both enums print as their words, `busy` and `stopped`, through `AbslStringify`, `std::formatter` and
/// `operator<<`.
///
/// The file uses `printing.h`, `attributes.h` and `worker_id.h` of the library, and Abseil's printing. The table of
/// a run and `workers.h` use it.

#ifndef EXELIX_TURNS_STATUS_H_6F1F29CD_F6CF_448B_9A5D_9DD92BBE1F83
#define EXELIX_TURNS_STATUS_H_6F1F29CD_F6CF_448B_9A5D_9DD92BBE1F83

#include <concepts>
#include <format>
#include <ostream>
#include <string>
#include <type_traits>

#include "absl/strings/str_cat.h"

#include "exelix/base/attributes.h"
#include "exelix/base/printing.h"
#include "exelix/turns/worker_id.h"

namespace exelix
{
    /// What a worker answers at the end of its exchange: whether it takes another turn, rests, or stops the run. It
    /// prints as its word: `busy`, `rouse`, `idle`, `stop`.
    ///
    /// `kBusy` and `kRouse` each count one busy turn against the bound of the run. Once the run is stopped, the
    /// exchanges of steps already taken are still made, and their answers do nothing.
    enum class Status
    {
        /// The worker takes another turn.
        kBusy,

        /// The worker takes another turn, and every worker that rests is given a turn after it, in the order they
        /// came to rest.
        kRouse,

        /// The worker rests: it takes no turn until another worker answers `kRouse`.
        kIdle,

        /// The run ends: no turn begins any more.
        kStop,
    };

    /// How a run of workers ended. It prints as its words: `stopped`, `exhausted`, `bound passed`.
    enum class End
    {
        /// A worker answered `Status::kStop`.
        kStopped,

        /// Every worker rests, and none is left to rouse them.
        kExhausted,

        /// The workers answered `Status::kBusy` or `Status::kRouse` more often than the bound of the run allows. The
        /// run was ended there, as by a stop: its workers did not come to rest of their own.
        kBoundPassed,
    };

    /// The exchange of a worker with the state its run shares: called as `exchange(state, worker, shared)` with the
    /// worker's own state, its id and the shared state, it answers a `Status`.
    ///
    /// A run makes its exchanges one at a time, so an exchange holds the shared state alone. It is called through a
    /// reference to `const`, by whichever thread makes the exchange.
    ///
    /// @tparam Exchange The type of the exchange.
    /// @tparam State The type of a worker's own state.
    /// @tparam Shared The type of the state the workers share.
    template<typename Exchange, typename State, typename Shared>
    concept WorkerExchange = std::invocable<const Exchange&, State&, WorkerId, Shared&> &&
        std::same_as<std::invoke_result_t<const Exchange&, State&, WorkerId, Shared&>, Status>;

    /// Prints the status as its word: `busy`, `rouse`, `idle`, `stop`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param status The status to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    EXELIX_NOINLINE void AbslStringify(Sink& sink, const Status status)
    {
        switch (status)
        {
        case Status::kBusy:
            sink.Append("busy");
            return;
        case Status::kRouse:
            sink.Append("rouse");
            return;
        case Status::kIdle:
            sink.Append("idle");
            return;
        case Status::kStop:
            sink.Append("stop");
            return;
        }
        EXELIX_UNREACHABLE();
    }

    /// Writes the text `AbslStringify` writes, `busy`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param status The status to print.
    /// @return `stream`.
    EXELIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const Status status)
    {
        return stream << absl::StrCat(status);
    }

    /// Prints the end as its words: `stopped`, `exhausted`, `bound passed`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param end The end to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    EXELIX_NOINLINE void AbslStringify(Sink& sink, const End end)
    {
        switch (end)
        {
        case End::kStopped:
            sink.Append("stopped");
            return;
        case End::kExhausted:
            sink.Append("exhausted");
            return;
        case End::kBoundPassed:
            sink.Append("bound passed");
            return;
        }
        EXELIX_UNREACHABLE();
    }

    /// Writes the text `AbslStringify` writes, `stopped`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param end The end to print.
    /// @return `stream`.
    EXELIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const End end)
    {
        return stream << absl::StrCat(end);
    }
} // namespace exelix

/// `std::format` prints a status as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<exelix::Status>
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

    /// Writes `busy`, `rouse`, `idle` or `stop` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param status The status to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    EXELIX_NOINLINE typename FormatContext::iterator format(const exelix::Status status, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(status), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints an end as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<exelix::End>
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

    /// Writes `stopped`, `exhausted` or `bound passed` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param end The end to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    EXELIX_NOINLINE typename FormatContext::iterator format(const exelix::End end, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(end), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace exelix
{
    static_assert(std::formattable<Status, char> && std::formattable<End, char>);
} // namespace exelix

#endif // EXELIX_TURNS_STATUS_H_6F1F29CD_F6CF_448B_9A5D_9DD92BBE1F83
