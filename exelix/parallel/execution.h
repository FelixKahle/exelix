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
/// Where work runs: `Execution`, on the calling thread or on a pool the caller owns.
///
/// An execution is a value a program hands to whatever has work to split: it says where the pieces of that work run,
/// and runs them. The serial execution runs them on the calling thread, one after another, and is a choice of its
/// own with no lock and no call through a pointer in it. An execution on a pool runs them on the pool's threads and
/// on the calling thread. Every operation does the same work on either, so what is written against an execution runs
/// serially or in parallel as the caller chooses, and need not know which.
///
/// The file uses `attributes.h`, `printing.h`, `thread_count.h`, `thread_pool.h`, `column.h` and `partition.h` of
/// the library, and Abseil's checks, printing, joining of text and function reference. The turns of a run of workers
/// use it, and so does a program that splits work of its own.

#ifndef EXELIX_PARALLEL_EXECUTION_H_201413D6_97EF_4610_8BDD_F69FAA2DA1E7
#define EXELIX_PARALLEL_EXECUTION_H_201413D6_97EF_4610_8BDD_F69FAA2DA1E7

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <format>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <ostream>
#include <ranges>
#include <span>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "absl/functional/function_ref.h"
#include "absl/log/check.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"
#include "absl/strings/str_join.h"

#include "exelix/base/attributes.h"
#include "exelix/base/printing.h"
#include "exelix/parallel/column.h"
#include "exelix/parallel/partition.h"
#include "exelix/pool/thread_count.h"
#include "exelix/pool/thread_pool.h"

namespace exelix
{
    /// Where work runs: on the calling thread, or on a pool of threads the caller owns.
    ///
    /// Every operation does the same work on either, and calls its work once per piece: an index, an item, a part,
    /// a side of a join. The serial execution runs the pieces on the calling thread, one after another in the order
    /// of their numbers. On a pool the pieces run in an order that is not fixed and may run at the same time, so a
    /// piece writes only what it is handed; a result that is reduced from the pieces in the order of their numbers is
    /// the same on every execution. Work may nest: a piece may itself call an operation of the same execution.
    ///
    /// The work of a loop is called through a reference to `const`, since several threads call it at a time: it
    /// keeps no state of its own. An operation returns when every piece has returned, and the caller then sees what
    /// the pieces wrote. Nothing an operation is handed may throw.
    ///
    /// Trivially copyable, and handed on by value. It prints as `serial` or as `pool of 8 threads`.
    ///
    /// @invariant An execution on a pool points to the pool `on` was handed, never null, which its maker owns. The
    ///     pool outlives every copy of the execution and every operation called on one.
    class Execution
    {
    public:
        /// The execution on the calling thread: one piece after another, in the order of their numbers.
        ///
        /// @return The serial execution.
        [[nodiscard]] static constexpr Execution serial()
        {
            return Execution(CallingThread{});
        }

        /// The execution on the threads of `pool` and on the calling thread.
        ///
        /// @param pool The pool, which outlives the execution and every copy of it.
        /// @return The execution on `pool`.
        [[nodiscard]] static Execution on(ThreadPool& pool EXELIX_LIFETIME_BOUND)
        {
            return Execution(PoolThreads{
                .pool = std::addressof(pool),
            });
        }

        /// Whether the work runs on the calling thread alone, by the serial execution. An execution on a pool of one
        /// thread runs on the calling thread too, and is not serial: it is asked through its pool.
        ///
        /// @return `true` for `serial()`, `false` for an execution on a pool.
        [[nodiscard]] constexpr bool is_serial() const
        {
            return std::holds_alternative<CallingThread>(place_);
        }

        /// The number of threads work runs on: one for the serial execution, the count of the pool otherwise.
        ///
        /// @return The count, the calling thread included.
        [[nodiscard]] ThreadCount thread_count() const
        {
            return std::visit(
                []<typename Place>
                    requires(std::copyable<Place>)
                (const Place& place)
            {
                return place.thread_count();
            },
                place_);
        }

        /// Calls `work(index)` once for every `index` below `count`.
        ///
        /// This is the loop every other operation is written with. It allocates nothing. The serial execution is a
        /// plain loop, which the compiler sees through; on a pool each piece costs one read and one addition of an
        /// atomic counter and a call through a pointer, as `ThreadPool::run_pieces` says, so work that is small per
        /// index goes by parts.
        ///
        /// @tparam Work The type of the work.
        /// @param count The number of pieces.
        /// @param work The work of one piece, called with its number. On a pool it may be called by several threads
        ///     at a time.
        /// @pre On a pool, `count` is at most the largest `std::size_t` less the pool's thread count.
        template<typename Work>
            requires(std::invocable<const Work&, std::size_t>)
        void for_each_index(const std::size_t count, const Work& work) const
        {
            DCHECK(is_serial() || count <= std::numeric_limits<std::size_t>::max() - thread_count().count())
                << "called `Execution::for_each_index` with " << count << " pieces, on a " << *this;

            std::visit(
                [count, &work]<typename Place>
                    requires(std::copyable<Place>)
                (const Place& place)
            {
                place.run_pieces(count, work);
            },
                place_);
        }

        /// Calls `work(index, item...)` once for every index of the columns, with the item at that index of each
        /// column, in the order the columns are written: `execution.for_each(xs, ys, work)` calls
        /// `work(index, xs[index], ys[index])`.
        ///
        /// The columns come first and the work last. Each column is handed to read or to write, as its elements are
        /// `const` or not, and none is copied. With one column this is the loop over its items.
        ///
        /// @tparam Arguments The types of the columns, one or more, and last that of the work.
        /// @param arguments The columns, each with as many items as the first, and last the work on one index,
        ///     called with the index and an item of each column.
        /// @pre Every column holds as many items as the first.
        template<typename... Arguments>
            requires(ColumnsThenItemWork<Arguments...>)
        void for_each(Arguments&&... arguments) const
        {
            for_each_item_of(std::make_index_sequence<sizeof...(Arguments) - 1>{}, std::tie(arguments...));
        }

        /// Calls `work(part, items...)` once for every part of the columns, with the number of the part and the
        /// items of that part of each column, in the order the columns are written.
        ///
        /// The parts are the consecutive runs of `part_size` items, the last of which may be shorter, as a
        /// `Partition` of the size of the columns by `part_size` splits them. They depend on `part_size` alone,
        /// never on the number of threads. The columns come first and the work last, and each part of one column
        /// lies beside the part of the same number of every other.
        ///
        /// @tparam Arguments The types of the columns, one or more, and last that of the work.
        /// @param part_size The number of items in every part but the last.
        /// @param arguments The columns, each with as many items as the first, and last the work on one part,
        ///     called with the part's number and the items of that part of each column.
        /// @pre `part_size != 0`.
        /// @pre Every column holds as many items as the first.
        template<typename... Arguments>
            requires(ColumnsThenPartWork<Arguments...>)
        void for_each_part(const std::size_t part_size, Arguments&&... arguments) const
        {
            DCHECK(part_size != 0) << "called `Execution::for_each_part` with a part size of zero";

            for_each_part_of(part_size, std::make_index_sequence<sizeof...(Arguments) - 1>{}, std::tie(arguments...));
        }

        /// Reduces the parts of the columns to one value: calls `part_work(part, items...)` once for every part, as
        /// `for_each_part` does, and folds the values the parts gave, from `initial`, in the order of their numbers.
        ///
        /// The result is the left fold `fold(...fold(fold(initial, v0), v1)..., vn)`, where `vk` is the value of part
        /// `k`: what `std::accumulate` over the parts' values from `initial` gives. No part gives `initial`, and
        /// `initial` need not be an identity of the fold. The parts depend on `part_size` alone, and the fold runs on
        /// the calling thread after every part has returned, so the result is the same on every execution, a sum of
        /// floating-point numbers included.
        ///
        /// The columns come first, then the initial value, the work of one part and the fold, `execution.reduce_parts(
        /// part_size, xs, ys, 0.0, part_work, std::plus<>{})`. The value is of the type of `initial`, without its
        /// reference and its `const`. It is made from `initial` once, a copy where `initial` is an lvalue and a move
        /// where it is an rvalue, and is only moved after that: it needs no default. The work of a part may be
        /// called by several threads at a time, through a reference to `const`. The fold is called by the calling
        /// thread alone, one call after another, with the value reduced so far and the value of the next part, both
        /// moved in; it may keep state of its own.
        ///
        /// Where the columns have a part, it takes one block of one slot per part before its loop, on every
        /// execution; where they have none, it takes nothing, calls neither the work nor the fold, and returns the
        /// value made from `initial`. It takes nothing in the loop.
        ///
        /// @tparam Arguments The types of the columns, one or more, then those of the initial value, the work and
        ///     the fold.
        /// @param part_size The number of items in every part but the last.
        /// @param arguments The columns, each with as many items as the first; the initial value; the work on one
        ///     part, called with the part's number and the items of that part of each column, which returns the
        ///     part's value; and the fold, called with two values.
        /// @return The values of the parts folded from the initial value in the order of the parts.
        /// @pre `part_size != 0`.
        /// @pre Every column holds as many items as the first.
        template<typename... Arguments>
            requires(ColumnsThenPartReduction<Arguments...>)
        [[nodiscard]] ReducedValue<Arguments...> reduce_parts(const std::size_t part_size,
                                                              Arguments&&... arguments) const
        {
            DCHECK(part_size != 0) << "called `Execution::reduce_parts` with a part size of zero";

            return reduce_parts_of(part_size, std::make_index_sequence<sizeof...(Arguments) - 3>{},
                                   std::forward_as_tuple(std::forward<Arguments>(arguments)...));
        }

        /// Calls every side once, possibly at the same time, and returns when all have returned.
        ///
        /// The serial execution calls the sides in the order they are written. This is the join of sides that
        /// return nothing; sides that return a value each are joined by the overload that returns the values. A side
        /// is called once, by one thread, and may keep state of its own; the same object handed as two sides is
        /// called by two threads at a time.
        ///
        /// @tparam Sides The types of the sides, two or more.
        /// @param sides The sides, each called with nothing.
        template<typename... Sides>
            requires(sizeof...(Sides) >= 2 && (std::invocable<Sides&> && ...) &&
                     (std::is_void_v<std::invoke_result_t<Sides&>> && ...))
        void join(Sides&&... sides) const
        {
            // The sides are of one type each; a reference of one type to each lets the loop pick a side by its
            // number.
            const std::array<absl::FunctionRef<void()>, sizeof...(Sides)> calls{absl::FunctionRef<void()>(sides)...};
            for_each_index(calls.size(), [&calls](const std::size_t side)
            {
                DCHECK(side < calls.size())
                    << "a loop of " << calls.size() << " pieces should hand out no piece " << side;
                calls[side]();
            });
        }

        /// Calls every side once, possibly at the same time, and returns what each returned.
        ///
        /// The serial execution calls the sides in the order they are written. The values come back in that order
        /// too, wherever the sides ran, and are taken apart as they are written:
        /// `const auto [low, high] = execution.join(sum_low, sum_high);`.
        ///
        /// @tparam Sides The types of the sides, two or more.
        /// @param sides The sides, each called with nothing and returning a value.
        /// @return The values the sides returned, in the order of the sides, each moved out of where its side put it.
        template<typename... Sides>
            requires(sizeof...(Sides) >= 2 && (std::invocable<Sides&> && ...) &&
                     (std::movable<std::invoke_result_t<Sides&>> && ...))
        [[nodiscard]] std::tuple<std::invoke_result_t<Sides&>...> join(Sides&&... sides) const
        {
            return join_values(std::index_sequence_for<Sides...>{}, sides...);
        }

        /// No join: sides that return nothing are not joined with sides that return a value. Make every side return
        /// a value, or join the sides that return nothing in a side of their own.
        ///
        /// @tparam Sides The types of the sides, of which some return nothing and some a value.
        /// @param sides The sides.
        template<typename... Sides>
            requires(sizeof...(Sides) >= 2 && (std::invocable<Sides&> && ...) &&
                     (std::is_void_v<std::invoke_result_t<Sides&>> || ...) &&
                     !(std::is_void_v<std::invoke_result_t<Sides&>> && ...))
        void join(Sides&&... sides) const = delete;

        /// Whether two executions run work in the same place: both serial, or both on the same pool.
        [[nodiscard]] friend constexpr bool operator==(const Execution&, const Execution&) = default;

        /// Prints the execution as `serial`, or as `pool of 8 threads`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param execution The execution to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        EXELIX_NOINLINE friend void AbslStringify(Sink& sink, const Execution& execution)
        {
            std::visit(
                [&sink]<typename Place>
                    requires(std::copyable<Place>)
                (const Place& place)
            {
                place.print(sink);
            },
                execution.place_);
        }

        /// Writes the text `AbslStringify` writes, `serial` or `pool of 8 threads`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param execution The execution to print.
        /// @return `stream`.
        EXELIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const Execution& execution)
        {
            return stream << absl::StrCat(execution);
        }

    private:
        /// The calling thread alone: where the serial execution runs its pieces.
        struct CallingThread
        {
            /// The one thread work runs on.
            ///
            /// @return The count of one.
            [[nodiscard]] static constexpr ThreadCount thread_count()
            {
                return ThreadCount::one();
            }

            /// Calls `work(index)` for every `index` below `count`, in their order.
            ///
            /// @tparam Work The type of the work.
            /// @param count The number of pieces.
            /// @param work The work of one piece.
            template<typename Work>
                requires(std::invocable<const Work&, std::size_t>)
            static void run_pieces(const std::size_t count, const Work& work)
            {
                for (std::size_t index = 0; index < count; ++index)
                {
                    work(index);
                }
            }

            /// Writes `serial` into `sink`.
            ///
            /// @tparam Sink The sink the text is written into.
            /// @param sink The sink the text is written into.
            template<typename Sink>
                requires(StringifySink<Sink>)
            static void print(Sink& sink)
            {
                sink.Append("serial");
            }

            /// Every calling thread is the same place.
            [[nodiscard]] friend constexpr bool operator==(CallingThread, CallingThread) = default;
        };

        /// The threads of a pool and the calling thread: where an execution on a pool runs its pieces.
        struct PoolThreads
        {
            /// The threads of the pool, the calling thread included.
            ///
            /// @return The count of the pool.
            [[nodiscard]] ThreadCount thread_count() const
            {
                return pool->thread_count();
            }

            /// Calls `work(index)` once for every `index` below `count`, as a loop of the pool.
            ///
            /// @tparam Work The type of the work.
            /// @param count The number of pieces.
            /// @param work The work of one piece.
            template<typename Work>
                requires(std::invocable<const Work&, std::size_t>)
            void run_pieces(const std::size_t count, const Work& work) const
            {
                pool->run_pieces(count, work);
            }

            /// Writes `pool of 8 threads` into `sink`.
            ///
            /// @tparam Sink The sink the text is written into.
            /// @param sink The sink the text is written into.
            template<typename Sink>
                requires(StringifySink<Sink>)
            void print(Sink& sink) const
            {
                absl::Format(&sink, "pool of %v", pool->thread_count());
            }

            /// Two places are the same where they are one pool.
            [[nodiscard]] friend constexpr bool operator==(const PoolThreads&, const PoolThreads&) = default;

            /// The pool, as the invariant of `Execution` says.
            ThreadPool* pool;
        };

        /// The loop of `for_each`, its arguments taken apart: the columns at `kPlaces`, the work after them.
        ///
        /// @tparam kPlaces The places of the columns among the arguments, from 0 on.
        /// @tparam Arguments The types of the arguments, as `for_each` was handed them, each without its reference.
        /// @param arguments The columns, then the work.
        /// @pre Every column holds as many items as the first.
        template<std::size_t... kPlaces, typename... Arguments>
            requires(sizeof...(kPlaces) + 1 == sizeof...(Arguments) && ColumnsThenItemWork<Arguments&...>)
        void for_each_item_of(const std::index_sequence<kPlaces...> /*places*/,
                              const std::tuple<Arguments&...> arguments) const
        {
            const auto& work = std::get<sizeof...(kPlaces)>(arguments);
            const std::tuple<ColumnSpan<std::tuple_element_t<kPlaces, std::tuple<Arguments&...>>>...> columns(
                std::get<kPlaces>(arguments)...);
            const std::array<std::size_t, sizeof...(kPlaces)> sizes{std::get<kPlaces>(columns).size()...};
            DCHECK(are_all_equal(sizes)) << "called `Execution::for_each` with columns of "
                                         << absl::StrJoin(sizes, ", ")
                                         << " items; every column holds as many as the first";

            const std::size_t count = sizes.front();
            for_each_index(count, [count, columns, &work](const std::size_t index)
            {
                // Every column holds `count` items, as the check of the sizes says.
                DCHECK(index < count) << "a loop of " << count << " pieces should hand out no piece " << index;
                work(index, std::get<kPlaces>(columns)[index]...);
            });
        }

        /// The loop of `for_each_part`, its arguments taken apart: the columns at `kPlaces`, the work after them.
        ///
        /// @tparam kPlaces The places of the columns among the arguments, from 0 on.
        /// @tparam Arguments The types of the arguments, as `for_each_part` was handed them, each without its
        /// reference.
        /// @param part_size The number of items in every part but the last.
        /// @param arguments The columns, then the work.
        /// @pre `part_size != 0`.
        /// @pre Every column holds as many items as the first.
        template<std::size_t... kPlaces, typename... Arguments>
            requires(sizeof...(kPlaces) + 1 == sizeof...(Arguments) && ColumnsThenPartWork<Arguments&...>)
        void for_each_part_of(const std::size_t part_size, const std::index_sequence<kPlaces...> /*places*/,
                              const std::tuple<Arguments&...> arguments) const
        {
            DCHECK(part_size != 0) << "called `Execution::for_each_part_of` with a part size of zero";
            const auto& work = std::get<sizeof...(kPlaces)>(arguments);
            const std::tuple<ColumnSpan<std::tuple_element_t<kPlaces, std::tuple<Arguments&...>>>...> columns(
                std::get<kPlaces>(arguments)...);
            const std::array<std::size_t, sizeof...(kPlaces)> sizes{std::get<kPlaces>(columns).size()...};
            DCHECK(are_all_equal(sizes)) << "called `Execution::for_each_part` with columns of "
                                         << absl::StrJoin(sizes, ", ") << " items; every column holds as many as the "
                                         << "first";

            const Partition partition(sizes.front(), part_size);
            for_each_index(partition.part_count(), [partition, columns, &work](const std::size_t part)
            {
                work(part, partition.slice(std::get<kPlaces>(columns), part)...);
            });
        }

        /// The reduction of `reduce_parts`, its arguments taken apart: the columns at `kPlaces`, then the initial
        /// value, the work of one part and the fold.
        ///
        /// @tparam kPlaces The places of the columns among the arguments, from 0 on.
        /// @tparam References The types of the arguments, each a reference of the kind `reduce_parts` was handed.
        /// @param part_size The number of items in every part but the last.
        /// @param arguments The columns, the initial value, the work and the fold.
        /// @return The values of the parts folded from the initial value in the order of the parts.
        /// @pre `part_size != 0`.
        /// @pre Every column holds as many items as the first.
        template<std::size_t... kPlaces, typename... References>
            requires(sizeof...(kPlaces) + 3 == sizeof...(References) && ColumnsThenPartReduction<References...>)
        [[nodiscard]] ReducedValue<References...> reduce_parts_of(const std::size_t part_size,
                                                                  const std::index_sequence<kPlaces...> /*places*/,
                                                                  const std::tuple<References...> arguments) const
        {
            using Value = ReducedValue<References...>;
            using Initial = std::tuple_element_t<sizeof...(kPlaces), std::tuple<References...>>;
            DCHECK(part_size != 0) << "called `Execution::reduce_parts_of` with a part size of zero";
            const std::array<std::size_t, sizeof...(kPlaces)> sizes{
                ColumnSpanAt<kPlaces, References...>(std::get<kPlaces>(arguments)).size()...,
            };
            DCHECK(are_all_equal(sizes)) << "called `Execution::reduce_parts` with columns of "
                                         << absl::StrJoin(sizes, ", ") << " items; every column holds as many as the "
                                         << "first";

            // One slot per part, which the piece of that part alone writes; a slot holds no value until then, so the
            // value needs no default.
            std::vector<std::optional<Value>> slots(Partition(sizes.front(), part_size).part_count());
            const std::span<std::optional<Value>> part_slots(slots);
            const auto& part_work = std::get<sizeof...(kPlaces) + 1>(arguments);
            for_each_part(
                part_size, std::get<kPlaces>(arguments)...,
                [&part_work, part_slots](const std::size_t part, const ColumnSpanAt<kPlaces, References...>... items)
            {
                DCHECK(part < part_slots.size())
                    << "a reduction of " << part_slots.size() << " parts should hand out no part " << part;
                part_slots[part].emplace(std::invoke(part_work, part, items...));
            });

            return folded_in_order(Value(std::forward<Initial>(std::get<sizeof...(kPlaces)>(arguments))), part_slots,
                                   std::get<sizeof...(kPlaces) + 2>(arguments));
        }

        /// The values of `slots` folded by `fold` from `initial`, in the order of the slots: the left fold
        /// `fold(...fold(fold(initial, v0), v1)..., vn)`, each value moved in.
        ///
        /// @tparam Value The type of the values.
        /// @tparam Fold The type of the fold.
        /// @param initial The value the fold starts from.
        /// @param slots The values of the parts, each in the slot of its part.
        /// @param fold The fold, called on the calling thread, one call after another.
        /// @return The folded value.
        /// @pre Every slot holds a value.
        template<typename Value, typename Fold>
            requires(std::movable<Value> && std::invocable<Fold&, Value, Value> &&
                     ConvertsWithoutNarrowing<std::invoke_result_t<Fold&, Value, Value>, Value>)
        [[nodiscard]] static Value folded_in_order(Value initial, const std::span<std::optional<Value>> slots,
                                                   Fold& fold)
        {
            Value reduced = std::move(initial);
            // A pass folds one slot, of which there are `slots.size()`.
            for (std::optional<Value>& slot : slots)
            {
                DCHECK(slot.has_value()) << "called `Execution::folded_in_order` with a slot that holds no value";
                // Made apart from `reduced` first, so that a fold that hands back its first operand moves no value
                // into itself.
                Value folded = std::invoke(fold, std::move(reduced), std::move(*slot));
                reduced = std::move(folded);
            }
            return reduced;
        }

        /// The span a loop takes of the column at `kPlace` of the arguments `Arguments`.
        ///
        /// @tparam kPlace The place of the column among the arguments.
        /// @tparam Arguments The types of the arguments.
        template<std::size_t kPlace, typename... Arguments>
            requires(kPlace < sizeof...(Arguments) && Column<std::tuple_element_t<kPlace, std::tuple<Arguments...>>>)
        using ColumnSpanAt = ColumnSpan<std::tuple_element_t<kPlace, std::tuple<Arguments...>>>;

        /// Whether every one of `sizes` is the first.
        ///
        /// @tparam kCount The number of sizes.
        /// @param sizes The sizes of the columns of a loop.
        /// @return `true` where all are equal.
        template<std::size_t kCount>
            requires(kCount >= 1)
        [[nodiscard]] static constexpr bool are_all_equal(const std::array<std::size_t, kCount>& sizes)
        {
            return std::ranges::all_of(sizes, [&sizes](const std::size_t size)
            {
                return size == sizes.front();
            });
        }

        /// Joins `sides`, each of which puts its value into a slot of its own, and returns the values.
        ///
        /// @tparam kPlaces The numbers of the sides, from 0 on.
        /// @tparam Sides The types of the sides.
        /// @param sides The sides, each returning a value.
        /// @return The values, in the order of the sides.
        template<std::size_t... kPlaces, typename... Sides>
            requires(sizeof...(kPlaces) == sizeof...(Sides) && (std::invocable<Sides&> && ...) &&
                     (std::movable<std::invoke_result_t<Sides&>> && ...))
        [[nodiscard]] std::tuple<std::invoke_result_t<Sides&>...>
        join_values(const std::index_sequence<kPlaces...> /*places*/, Sides&... sides) const
        {
            // A side fills the slot of its own number and no other, so two sides never write one slot.
            std::tuple<std::optional<std::invoke_result_t<Sides&>>...> slots;
            join([&slots, &sides]
            {
                std::get<kPlaces>(slots).emplace(std::invoke(sides));
            }...);

            return std::tuple<std::invoke_result_t<Sides&>...>(taken_from(std::get<kPlaces>(slots))...);
        }

        /// The value a side of a join put into `slot`, moved out.
        ///
        /// @tparam Value The type of the value.
        /// @param slot The slot of the side.
        /// @return The value.
        /// @pre `slot` holds a value.
        template<typename Value>
            requires(std::movable<Value>)
        [[nodiscard]] static Value taken_from(std::optional<Value>& slot)
        {
            DCHECK(slot.has_value()) << "called `Execution::taken_from` with the slot of a side that was not called";

            return std::move(*slot);
        }

        /// The execution that runs its pieces at `place`.
        ///
        /// @param place The calling thread, or the threads of a pool.
        constexpr explicit Execution(const std::variant<CallingThread, PoolThreads> place)
            : place_(place)
        {
        }

        /// Where the pieces run.
        std::variant<CallingThread, PoolThreads> place_;
    };

    static_assert(std::is_trivially_copyable_v<Execution>);
} // namespace exelix

/// `std::format` prints an execution as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<exelix::Execution>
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

    /// Writes `serial` or `pool of 8 threads` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param execution The execution to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    EXELIX_NOINLINE typename FormatContext::iterator format(const exelix::Execution& execution,
                                                            FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(execution), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace exelix
{
    static_assert(std::formattable<Execution, char>);
} // namespace exelix

#endif // EXELIX_PARALLEL_EXECUTION_H_201413D6_97EF_4610_8BDD_F69FAA2DA1E7
