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
/// The split of a run of indices into parts of a fixed length: `Partition`.
///
/// Work on a long column is done part by part: each part is one piece of a loop, and a result that is reduced from
/// the parts in their order is the same wherever the loop runs, since the parts depend on the lengths alone and never
/// on the number of threads. A partition says which indices each part holds, cuts a part out of a column, and prints
/// as `10 indices in parts of 3`.
///
/// The file uses `printing.h`, `attributes.h` and `column.h` of the library, and Abseil's checks and printing.
/// `execution.h` uses it, for the loop over the parts of a column.

#ifndef EXELIX_PARALLEL_PARTITION_H_0172BE7E_C321_4EBC_A14F_4D6A37059715
#define EXELIX_PARALLEL_PARTITION_H_0172BE7E_C321_4EBC_A14F_4D6A37059715

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <format>
#include <ostream>
#include <ranges>
#include <string>
#include <type_traits>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"

#include "exelix/base/attributes.h"
#include "exelix/base/printing.h"
#include "exelix/parallel/column.h"

namespace exelix
{
    /// The split of the indices `0` up to `index_count()` into consecutive parts of `part_size()` indices each, the
    /// last of which may be shorter.
    ///
    /// The split depends on the two lengths alone, never on the number of threads, so work that is reduced part by
    /// part, in the order of the parts, gives the same result wherever it runs. Trivially copyable. It prints as
    /// `10 indices in parts of 3`.
    ///
    /// @invariant The part size is not zero.
    class Partition
    {
    public:
        /// The indices of one part: the consecutive numbers from its first index to one before its end.
        using Indices = std::ranges::iota_view<std::size_t, std::size_t>;

        /// The split of the indices below `index_count` into parts of `part_size` indices.
        ///
        /// @param index_count The number of indices split.
        /// @param part_size The number of indices in every part but the last.
        /// @pre `part_size != 0`.
        constexpr Partition(const std::size_t index_count, const std::size_t part_size)
            : index_count_(index_count)
            , part_size_(part_size)
        {
            DCHECK(part_size != 0) << "called `Partition::Partition` with a part size of zero";
        }

        /// The number of indices split.
        ///
        /// @return The count the partition was made with.
        [[nodiscard]] constexpr std::size_t index_count() const
        {
            return index_count_;
        }

        /// Whether the split holds no index, and so no part.
        ///
        /// @return `true` where `index_count()` is 0.
        [[nodiscard]] constexpr bool is_empty() const
        {
            return index_count_ == 0;
        }

        /// The number of indices in every part but the last.
        ///
        /// @return The part size the partition was made with, which is not 0.
        [[nodiscard]] constexpr std::size_t part_size() const
        {
            return part_size_;
        }

        /// The number of parts: `index_count()` divided by `part_size()`, rounded up.
        ///
        /// @return The count of the parts, each of which holds at least one index.
        [[nodiscard]] constexpr std::size_t part_count() const
        {
            // Not `(count + size - 1) / size`, which wraps for the largest counts.
            return index_count_ / part_size_ + (index_count_ % part_size_ != 0 ? 1 : 0);
        }

        /// The indices of part `part`, in their order. A part past the last holds none: it is the empty run at
        /// `index_count()`.
        ///
        /// @param part The number of the part.
        /// @return The indices of the part: `part_size()` of them, fewer in the last part, none past it.
        [[nodiscard]] constexpr Indices indices(const std::size_t part) const
        {
            const std::size_t first = first_of(part);
            // The first index lies at or below the count, so the length left is not negative.
            return Indices(first, first + std::min(part_size_, index_count_ - first));
        }

        /// The parts in their order, each as its indices.
        ///
        /// @return A view of `part_count()` runs of indices, random access and sized, which holds a copy of the
        ///     partition and so outlives it.
        [[nodiscard]] constexpr std::ranges::random_access_range auto parts() const
        {
            return std::views::iota(std::size_t{0}, part_count()) |
                std::views::transform([partition = *this](const std::size_t part)
            {
                return partition.indices(part);
            });
        }

        /// The elements of `items` at the indices of part `part`.
        ///
        /// @tparam Items The type of the column.
        /// @param items The column the partition splits.
        /// @param part The number of the part.
        /// @return The elements of the part, lent from `items`; none for a part past the last.
        /// @pre `items` holds `index_count()` elements.
        template<typename Items>
            requires(Column<Items>)
        [[nodiscard]] constexpr ColumnSpan<Items> slice(Items&& items, const std::size_t part) const
        {
            DCHECK(std::ranges::size(items) == index_count_)
                << "called `Partition::slice` with " << std::ranges::size(items) << " items, on a partition of "
                << index_count_ << " indices";

            // The indices of a part lie within the count, which is the size of `items`.
            return ColumnSpan<Items>(std::ranges::data(items) + first_of(part), indices(part).size());
        }

        /// Whether two partitions split the same number of indices into parts of the same size.
        [[nodiscard]] friend constexpr bool operator==(Partition, Partition) = default;

        /// Prints the partition as `10 indices in parts of 3`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param partition The partition to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        EXELIX_NOINLINE friend void AbslStringify(Sink& sink, const Partition partition)
        {
            absl::Format(&sink, "%d indices in parts of %d", partition.index_count_, partition.part_size_);
        }

        /// Writes the text `AbslStringify` writes, `10 indices in parts of 3`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param partition The partition to print.
        /// @return `stream`.
        EXELIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const Partition partition)
        {
            return stream << absl::StrCat(partition);
        }

    private:
        /// The first index of part `part`.
        ///
        /// @param part The number of the part.
        /// @return The index the part starts at; `index_count()` for a part past the last.
        [[nodiscard]] constexpr std::size_t first_of(const std::size_t part) const
        {
            // A part at or below the count of whole parts starts within the count, so its product does not wrap; a
            // later one, whose product could, starts at the count.
            return part <= index_count_ / part_size_ ? part * part_size_ : index_count_;
        }

        /// The number of indices split.
        std::size_t index_count_;

        /// The number of indices in every part but the last; never 0.
        std::size_t part_size_;
    };

    static_assert(std::is_trivially_copyable_v<Partition>);
    static_assert(std::ranges::random_access_range<Partition::Indices> && std::ranges::sized_range<Partition::Indices>);
    static_assert(std::ranges::enable_borrowed_range<Partition::Indices>);
} // namespace exelix

/// `std::format` prints a partition as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<exelix::Partition>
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

    /// Writes `10 indices in parts of 3` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param partition The partition to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    EXELIX_NOINLINE typename FormatContext::iterator format(const exelix::Partition partition,
                                                            FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(partition), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace exelix
{
    static_assert(std::formattable<Partition, char>);
} // namespace exelix

#endif // EXELIX_PARALLEL_PARTITION_H_0172BE7E_C321_4EBC_A14F_4D6A37059715
