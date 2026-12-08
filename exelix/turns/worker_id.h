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
/// Which worker of a run: `WorkerId`.
///
/// A worker is one of the states a run is handed, and its id is the place of its state among them. The id is a type
/// of its own, so that it is no number that could be a count of turns or an index of a part. It is `explicit` both
/// ways: made as `WorkerId{3}`, read as `id.value()`. It prints as `worker 3` through `AbslStringify`,
/// `std::formatter` and `operator<<`, and hashes by its value through `AbslHashValue` and `std::hash`.
///
/// The file uses `printing.h` and `attributes.h` of the library, and Abseil's printing and hashing. Every header of
/// the turns uses it.

#ifndef EXELIX_TURNS_WORKER_ID_H_D57E25AB_0015_440A_8AC5_8CFDB85479B2
#define EXELIX_TURNS_WORKER_ID_H_D57E25AB_0015_440A_8AC5_8CFDB85479B2

#include <compare>
#include <concepts>
#include <cstddef>
#include <format>
#include <functional>
#include <ostream>
#include <string>
#include <type_traits>
#include <utility>

#include "absl/hash/hash.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"

#include "exelix/base/attributes.h"
#include "exelix/base/printing.h"

namespace exelix
{
    /// The id of a worker of a run: the place of its state among the states the run was handed, from 0.
    ///
    /// An id is only meaningful for the run that gave it. Ids are ordered as their values are, and that order is
    /// the worker order a deterministic run makes its exchanges in. Trivially copyable, of the size of a
    /// `std::size_t`. It prints as `worker 3`.
    class WorkerId
    {
    public:
        /// The id of the worker at place `value`.
        ///
        /// @param value The place of the worker's state among the states of its run.
        constexpr explicit WorkerId(const std::size_t value)
            : value_(value)
        {
        }

        /// The value the id was made from.
        ///
        /// @return The place of the worker's state among the states of its run.
        [[nodiscard]] constexpr std::size_t value() const
        {
            return value_;
        }

        /// Whether two ids have one value.
        [[nodiscard]] friend constexpr bool operator==(WorkerId, WorkerId) = default;

        /// The order of two ids: the order of their values.
        [[nodiscard]] friend constexpr std::strong_ordering operator<=>(WorkerId, WorkerId) = default;

        /// Prints the id as `worker 3`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param worker The id to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        EXELIX_NOINLINE friend void AbslStringify(Sink& sink, const WorkerId worker)
        {
            absl::Format(&sink, "worker %d", worker.value_);
        }

        /// Writes the text `AbslStringify` writes, `worker 3`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param worker The id to print.
        /// @return `stream`.
        EXELIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const WorkerId worker)
        {
            return stream << absl::StrCat(worker);
        }

        /// Hashes the id by its value.
        ///
        /// @tparam State The state the value is combined into.
        /// @param state The state the value is combined into.
        /// @param worker The id to hash.
        /// @return The state that has taken the value in.
        template<typename State>
            requires(HashState<State>)
        friend State AbslHashValue(State state, const WorkerId worker)
        {
            return State::combine(std::move(state), worker.value_);
        }

    private:
        /// The place of the worker's state among the states of its run.
        std::size_t value_;
    };

    static_assert(std::is_trivially_copyable_v<WorkerId> && sizeof(WorkerId) == sizeof(std::size_t));
    static_assert(!std::convertible_to<std::size_t, WorkerId> && !std::convertible_to<WorkerId, std::size_t>);
} // namespace exelix

/// `std::format` prints a worker's id as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<exelix::WorkerId>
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

    /// Writes `worker 3` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param worker The id to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    EXELIX_NOINLINE typename FormatContext::iterator format(const exelix::WorkerId worker, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(worker), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::hash` hashes a worker's id as `AbslHashValue` does.
template<>
struct std::hash<exelix::WorkerId>
{
    /// The hash of `worker`.
    ///
    /// @param worker The id to hash.
    /// @return The hash `absl::Hash` gives the id.
    [[nodiscard]] std::size_t operator()(const exelix::WorkerId worker) const
    {
        return absl::Hash<exelix::WorkerId>{}(worker);
    }
};

namespace exelix
{
    static_assert(std::formattable<WorkerId, char>);
} // namespace exelix

#endif // EXELIX_TURNS_WORKER_ID_H_D57E25AB_0015_440A_8AC5_8CFDB85479B2
