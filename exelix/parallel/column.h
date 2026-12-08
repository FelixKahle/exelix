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
/// What a loop over items is handed: a column, `Column`, and the work on the items of one or more columns at once,
/// `ItemWork` and `PartWork`, or the work and the fold of a reduction over their parts, `PartReduction`, whose
/// values convert without narrowing, `ConvertsWithoutNarrowing`.
///
/// A loop walks its columns by index, so a column is a contiguous range with a size that outlives the call. A loop
/// may walk several columns at once, each item of one beside the item of the same index of every other; its work
/// is then called with one item, or one part, of each column, in the order the columns were written. A loop takes
/// its columns first and its work last, `execution.for_each(xs, ys, work)`, and `ColumnsThenItemWork` and
/// `ColumnsThenPartWork` take such a list of arguments apart. A reduction takes its columns first and then its
/// initial value, its work and its fold, `execution.reduce_parts(part_size, xs, ys, initial, part_work, fold)`, and
/// `ColumnsThenPartReduction` takes such a list apart.
///
/// The file uses nothing of the library. `partition.h` and `execution.h` use it.

#ifndef EXELIX_PARALLEL_COLUMN_H_D5211017_F7BE_4141_8A47_CAE4E87FD416
#define EXELIX_PARALLEL_COLUMN_H_D5211017_F7BE_4141_8A47_CAE4E87FD416

#include <concepts>
#include <cstddef>
#include <ranges>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>

namespace exelix
{
    /// A column a loop walks by index: a contiguous range with a size, as a `std::vector`, a `std::array` and a
    /// `std::span` are, that is borrowed, so that what the loop lends of it outlives the call. A `std::vector` handed
    /// as a temporary is refused, since its items would be gone when the loop returns.
    ///
    /// @tparam Items The type of the column, as a loop is handed it: `std::vector<double>&`, `std::span<int>`.
    template<typename Items>
    concept Column =
        std::ranges::contiguous_range<Items> && std::ranges::sized_range<Items> && std::ranges::borrowed_range<Items>;

    /// The elements of a column `Items`, as a loop over the column hands them to its work: `double` for a
    /// `std::vector<double>&`, `const double` for a `const std::vector<double>&`.
    ///
    /// @tparam Items The type of the column, a range.
    template<typename Items>
        requires(std::ranges::range<Items>)
    using ColumnElement = std::remove_reference_t<std::ranges::range_reference_t<Items>>;

    /// The view a loop takes of a column `Items`: a span of its elements, which reads and writes the column itself.
    ///
    /// @tparam Items The type of the column.
    template<typename Items>
        requires(Column<Items>)
    using ColumnSpan = std::span<ColumnElement<Items>>;

    /// The work of a loop over the items of the columns `Items`, all at once: called as `work(index, item...)` with
    /// an index and the item at that index of each column, in the order of the columns. Several threads may call it
    /// at a time, so it is called through a reference to `const`.
    ///
    /// @tparam Work The type of the work.
    /// @tparam Items The types of the columns, one or more.
    template<typename Work, typename... Items>
    concept ItemWork = sizeof...(Items) >= 1 && (Column<Items> && ...) &&
        std::invocable<const Work&, std::size_t, ColumnElement<Items>&...>;

    /// The work of a loop over the parts of the columns `Items`, all at once: called as `work(part, items...)` with
    /// the number of a part and the items of that part of each column, in the order of the columns. Several threads
    /// may call it at a time, so it is called through a reference to `const`.
    ///
    /// @tparam Work The type of the work.
    /// @tparam Items The types of the columns, one or more.
    template<typename Work, typename... Items>
    concept PartWork = sizeof...(Items) >= 1 && (Column<Items> && ...) &&
        std::invocable<const Work&, std::size_t, ColumnSpan<Items>...>;

    /// A `From` that converts to a `To` implicitly and without narrowing: a `To` made from it holds the value it was
    /// made from, as a `To` initialised from it with braces would. A `double` does not convert so to an `int`, nor an
    /// `std::int64_t` to an `int`, nor an `int` to a `bool` or an `std::uint8_t`; an `int` does to an
    /// `std::int64_t`, a `float` to a `double`, and a class to itself or to a class with a constructor that takes it
    /// and is not `explicit`.
    ///
    /// It asks the copy-initialisation of an element of an array of `To` from the forwarded `From`, which is the
    /// initialisation of one element of `To[]{from}`: a narrowing conversion of a number there is ill-formed, and a
    /// constructor of `To` that takes a `std::initializer_list` is not chosen, as it would be by `To{from}`. A `To`
    /// that is a reference, a function or an array of unknown bound is no element of an array, and nothing converts
    /// to it so.
    ///
    /// @tparam From The type converted from, as an expression of it is: `int` for a value, `const int&` for one
    ///     that is read.
    /// @tparam To The type converted to.
    template<typename From, typename To>
    concept ConvertsWithoutNarrowing = std::convertible_to<From, To> &&
        requires(From&& from) { std::type_identity_t<To[]>{std::forward<From>(from)}; };

    /// The work and the fold of a reduction over the parts of the columns `Items`, all at once, to a value of
    /// `Value`. The work is the work of a loop over the parts, `PartWork`, that returns what converts to `Value`
    /// without narrowing: several threads may call it at a time, through a reference to `const`. The fold is called
    /// as `fold(reduced, value)` with two values moved in and returns what converts to `Value` without narrowing;
    /// the caller of the reduction alone calls it, one call after another, so it may keep state of its own. A
    /// conversion that narrows, as of a `double` to an `int`, or of the `int` that `std::plus<>` makes of two
    /// `std::uint8_t` back to an `std::uint8_t`, is refused, so that no value is cut short unseen.
    ///
    /// @tparam Work The type of the work of one part.
    /// @tparam Fold The type of the fold, `const` where it is handed as `const`.
    /// @tparam Value The type of the value, movable.
    /// @tparam Items The types of the columns, one or more.
    template<typename Work, typename Fold, typename Value, typename... Items>
    concept PartReduction = PartWork<Work, Items...> && std::movable<Value> &&
        ConvertsWithoutNarrowing<std::invoke_result_t<const Work&, std::size_t, ColumnSpan<Items>...>, Value> &&
        std::invocable<Fold&, Value, Value> &&
        ConvertsWithoutNarrowing<std::invoke_result_t<Fold&, Value, Value>, Value>;

    /// The last of the types `Arguments`.
    ///
    /// @tparam Arguments The types, one or more.
    template<typename... Arguments>
        requires(sizeof...(Arguments) >= 1)
    using LastOf = std::tuple_element_t<sizeof...(Arguments) - 1, std::tuple<Arguments...>>;

    /// The arguments of a loop over columns taken apart: the columns, every argument but the last, and the work,
    /// the last. Only the specialisation for the places of the columns is defined.
    ///
    /// @tparam Places The places of the columns among the arguments, as a `std::index_sequence`.
    /// @tparam Arguments The types of the arguments, as the loop is handed them.
    template<typename Places, typename... Arguments>
        requires(sizeof...(Arguments) >= 1)
    struct ColumnsThenWork;

    /// The arguments of a loop over columns taken apart, the columns standing at `kPlaces`.
    ///
    /// @tparam kPlaces The places of the columns: 0 up to one before the place of the work.
    /// @tparam Arguments The types of the arguments, as the loop is handed them.
    template<std::size_t... kPlaces, typename... Arguments>
        requires(sizeof...(Arguments) >= 1 && sizeof...(kPlaces) + 1 == sizeof...(Arguments))
    struct ColumnsThenWork<std::index_sequence<kPlaces...>, Arguments...>
    {
        /// The type of the work, without the reference and the `const` it was handed with.
        using Work = std::remove_cvref_t<LastOf<Arguments...>>;

        /// Whether the work is the work of a loop over the items of the columns.
        static constexpr bool kIsItemLoop = ItemWork<Work, std::tuple_element_t<kPlaces, std::tuple<Arguments...>>...>;

        /// Whether the work is the work of a loop over the parts of the columns.
        static constexpr bool kIsPartLoop = PartWork<Work, std::tuple_element_t<kPlaces, std::tuple<Arguments...>>...>;
    };

    /// Arguments that are one or more columns and, last, the work of a loop over their items:
    /// `xs, ys, [](std::size_t index, double& x, const double& y) { ... }`.
    ///
    /// @tparam Arguments The types of the arguments, as the loop is handed them.
    template<typename... Arguments>
    concept ColumnsThenItemWork = sizeof...(Arguments) >= 2 &&
        ColumnsThenWork<std::make_index_sequence<sizeof...(Arguments) - 1>, Arguments...>::kIsItemLoop;

    /// Arguments that are one or more columns and, last, the work of a loop over their parts:
    /// `xs, ys, [](std::size_t part, std::span<double> x, std::span<const double> y) { ... }`.
    ///
    /// @tparam Arguments The types of the arguments, as the loop is handed them.
    template<typename... Arguments>
    concept ColumnsThenPartWork = sizeof...(Arguments) >= 2 &&
        ColumnsThenWork<std::make_index_sequence<sizeof...(Arguments) - 1>, Arguments...>::kIsPartLoop;

    /// The type of the value of a reduction handed `Arguments`: the type of the initial value, the third argument
    /// from the end, without its reference and its `const`.
    ///
    /// @tparam Arguments The types of the arguments, as the reduction is handed them: the columns, the initial
    ///     value, the work of one part and the fold.
    template<typename... Arguments>
        requires(sizeof...(Arguments) >= 3)
    using ReducedValue = std::remove_cvref_t<std::tuple_element_t<sizeof...(Arguments) - 3, std::tuple<Arguments...>>>;

    /// The arguments of a reduction over columns taken apart: the columns, every argument but the last three, then
    /// the initial value, the work of one part and the fold. Only the specialisation for the places of the columns
    /// is defined.
    ///
    /// @tparam Places The places of the columns among the arguments, as a `std::index_sequence`.
    /// @tparam Arguments The types of the arguments, as the reduction is handed them.
    template<typename Places, typename... Arguments>
        requires(sizeof...(Arguments) >= 3)
    struct ColumnsThenReduction;

    /// The arguments of a reduction over columns taken apart, the columns standing at `kPlaces`.
    ///
    /// @tparam kPlaces The places of the columns: 0 up to one before the place of the initial value.
    /// @tparam Arguments The types of the arguments, as the reduction is handed them.
    template<std::size_t... kPlaces, typename... Arguments>
        requires(sizeof...(Arguments) >= 3 && sizeof...(kPlaces) + 3 == sizeof...(Arguments))
    struct ColumnsThenReduction<std::index_sequence<kPlaces...>, Arguments...>
    {
        /// The type of the initial value, as it was handed.
        using Initial = std::tuple_element_t<sizeof...(kPlaces), std::tuple<Arguments...>>;

        /// The type of the work of one part, without the reference and the `const` it was handed with.
        using Work = std::remove_cvref_t<std::tuple_element_t<sizeof...(kPlaces) + 1, std::tuple<Arguments...>>>;

        /// The type of the fold, without its reference: `const` where it was handed as `const`.
        using Fold = std::remove_reference_t<LastOf<Arguments...>>;

        /// Whether the arguments are those of a reduction over the parts of the columns: the value is made from the
        /// initial value, and the work and the fold reduce the parts to it.
        static constexpr bool kIsPartReduction = std::constructible_from<ReducedValue<Arguments...>, Initial> &&
            PartReduction<Work, Fold, ReducedValue<Arguments...>,
                          std::tuple_element_t<kPlaces, std::tuple<Arguments...>>...>;
    };

    /// Arguments that are one or more columns and, last, the initial value, the work of one part and the fold of a
    /// reduction over their parts: `xs, ys, 0.0, [](std::size_t part, std::span<const double> x,
    /// std::span<const double> y) { return ...; }, std::plus<>{}`.
    ///
    /// @tparam Arguments The types of the arguments, as the reduction is handed them.
    template<typename... Arguments>
    concept ColumnsThenPartReduction = sizeof...(Arguments) >= 4 &&
        ColumnsThenReduction<std::make_index_sequence<sizeof...(Arguments) - 3>, Arguments...>::kIsPartReduction;
} // namespace exelix

#endif // EXELIX_PARALLEL_COLUMN_H_D5211017_F7BE_4141_8A47_CAE4E87FD416
