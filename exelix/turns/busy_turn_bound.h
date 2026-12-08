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
/// The bound on the busy turns of a run of workers: `BusyTurnBound`.
///
/// Every run of workers carries a bound on the busy and rouse answers its workers may give, so that a run whose
/// workers never rest ends. The bound is a type of its own, so that it is no number that could be a count of workers
/// or an index of a part. It is `explicit` both ways: made as `BusyTurnBound::of(20)`, read as `bound.count()`. It
/// prints as `20 busy turns` through `AbslStringify`, `std::formatter` and `operator<<`, and hashes by its count
/// through `AbslHashValue` and `std::hash`.
///
/// The file uses `attributes.h` and `printing.h` of the library, and Abseil's printing and hashing. A run of workers
/// and its drivers use it.

#ifndef EXELIX_TURNS_BUSY_TURN_BOUND_H_7A390663_E557_404B_9DC6_549796A2B70B
#define EXELIX_TURNS_BUSY_TURN_BOUND_H_7A390663_E557_404B_9DC6_549796A2B70B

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
    /// The number of busy and rouse answers a run of workers allows: the answer past it ends the run as
    /// `End::kBoundPassed`.
    ///
    /// Any count is a bound, zero included: under a bound of zero the first busy or rouse answer ends the run.
    /// Bounds are ordered as their counts are. Trivially copyable, of the size of a `std::size_t`. It prints as
    /// `20 busy turns`, and one as `1 busy turn`.
    class BusyTurnBound
    {
    public:
        /// The bound of `count` busy turns.
        ///
        /// @param count The number of busy and rouse answers a run allows.
        /// @return The bound.
        [[nodiscard]] static constexpr BusyTurnBound of(const std::size_t count)
        {
            return BusyTurnBound(count);
        }

        /// The number of busy and rouse answers the bound allows.
        ///
        /// @return The count the bound was made with.
        [[nodiscard]] constexpr std::size_t count() const
        {
            return count_;
        }

        /// Whether two bounds allow the same number of busy turns.
        [[nodiscard]] friend constexpr bool operator==(BusyTurnBound, BusyTurnBound) = default;

        /// The order of two bounds: the order of their counts.
        [[nodiscard]] friend constexpr std::strong_ordering operator<=>(BusyTurnBound, BusyTurnBound) = default;

        /// Prints the bound as `20 busy turns`, and one as `1 busy turn`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param bound The bound to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        EXELIX_NOINLINE friend void AbslStringify(Sink& sink, const BusyTurnBound bound)
        {
            absl::Format(&sink, "%d %s", bound.count_, bound.count_ == 1 ? "busy turn" : "busy turns");
        }

        /// Writes the text `AbslStringify` writes, `20 busy turns`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param bound The bound to print.
        /// @return `stream`.
        EXELIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const BusyTurnBound bound)
        {
            return stream << absl::StrCat(bound);
        }

        /// Hashes the bound by its count.
        ///
        /// @tparam State The state the count is combined into.
        /// @param state The state the count is combined into.
        /// @param bound The bound to hash.
        /// @return The state that has taken the count in.
        template<typename State>
            requires(HashState<State>)
        friend State AbslHashValue(State state, const BusyTurnBound bound)
        {
            return State::combine(std::move(state), bound.count_);
        }

    private:
        /// The bound of `count` busy turns.
        ///
        /// @param count The number of busy and rouse answers a run allows.
        constexpr explicit BusyTurnBound(const std::size_t count)
            : count_(count)
        {
        }

        /// The number of busy and rouse answers a run allows.
        std::size_t count_;
    };

    static_assert(std::is_trivially_copyable_v<BusyTurnBound> && sizeof(BusyTurnBound) == sizeof(std::size_t));
    static_assert(!std::convertible_to<std::size_t, BusyTurnBound> && !std::convertible_to<BusyTurnBound, std::size_t>);
} // namespace exelix

/// `std::format` prints a bound on busy turns as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<exelix::BusyTurnBound>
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

    /// Writes `20 busy turns` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param bound The bound to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    EXELIX_NOINLINE typename FormatContext::iterator format(const exelix::BusyTurnBound bound,
                                                            FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(bound), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::hash` hashes a bound on busy turns as `AbslHashValue` does.
template<>
struct std::hash<exelix::BusyTurnBound>
{
    /// The hash of `bound`.
    ///
    /// @param bound The bound to hash.
    /// @return The hash `absl::Hash` gives the bound.
    [[nodiscard]] std::size_t operator()(const exelix::BusyTurnBound bound) const
    {
        return absl::Hash<exelix::BusyTurnBound>{}(bound);
    }
};

namespace exelix
{
    static_assert(std::formattable<BusyTurnBound, char>);
} // namespace exelix

#endif // EXELIX_TURNS_BUSY_TURN_BOUND_H_7A390663_E557_404B_9DC6_549796A2B70B
