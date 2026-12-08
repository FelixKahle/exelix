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
/// A value that stands on lines of the cache of its own: `CachePadded`.
///
/// Two values that different threads write, and that share a line of the cache, slow each other down: each write
/// takes the line from the other thread. A worker's state among the states of a run, or the place of a part's result
/// among the places of a loop, is such a value. `CachePadded<Value>` holds one `Value`, aligned and padded to the
/// distance `EXELIX_DESTRUCTIVE_INTERFERENCE_SIZE`, so that a column of them, `std::vector<CachePadded<State>>`, puts
/// every value on lines of its own. Made from one value, it deduces that value's type:
/// `CachePadded padded(std::uint64_t{42})` is a `CachePadded<std::uint64_t>`.
///
/// The file uses `attributes.h` of the library. The halt flag of a run uses it, and so may a program.

#ifndef EXELIX_BASE_CACHE_PADDED_H_798BF3B6_3CF8_4522_9F4A_A9668421B0AE
#define EXELIX_BASE_CACHE_PADDED_H_798BF3B6_3CF8_4522_9F4A_A9668421B0AE

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>

#include "exelix/base/attributes.h"

namespace exelix
{
    /// A type a `CachePadded` holds: an object type that can be destroyed. A reference, a function and `void` are
    /// none.
    ///
    /// @tparam Value The type of the value.
    template<typename Value>
    concept Paddable = std::is_object_v<Value> && std::destructible<Value>;

    /// Arguments that are one `Padded` alone, which a constructor of `Padded` takes as a copy or a move of it.
    ///
    /// @tparam Padded The type made.
    /// @tparam Arguments The types of the arguments.
    template<typename Padded, typename... Arguments>
    concept CopiesOrMoves = sizeof...(Arguments) == 1 && (std::same_as<std::remove_cvref_t<Arguments>, Padded> && ...);

    /// One `Value` that stands on lines of the cache of its own: aligned to `EXELIX_DESTRUCTIVE_INTERFERENCE_SIZE`,
    /// or to the alignment of `Value` where that is larger, and padded to a multiple of that alignment.
    ///
    /// It costs room alone: one `CachePadded<std::uint64_t>` takes the distance, which the target architecture alone
    /// chooses (128 bytes on x86-64 and arm64), and a value larger than the distance takes the next multiple of it.
    /// Reading the value through it costs nothing. It is copyable, movable and trivially copyable exactly as `Value`
    /// is.
    ///
    /// @tparam Value The type of the value.
    template<typename Value>
        requires(Paddable<Value>)
    class CachePadded
    {
    public:
        /// The alignment of the wrapper in bytes, and the multiple its size is padded to: the larger of
        /// `EXELIX_DESTRUCTIVE_INTERFERENCE_SIZE` and the alignment of `Value`.
        static constexpr std::size_t kAlignment =
            std::max(std::size_t{EXELIX_DESTRUCTIVE_INTERFERENCE_SIZE}, alignof(Value));

        /// The value-initialised value: `0` for a number, what the default constructor of a class makes.
        constexpr CachePadded()
            requires(std::default_initializable<Value>)
            : value_()
        {
        }

        /// The value made from `arguments`, as `Value(arguments...)` makes it. It is `explicit`, so a `Value` is
        /// never padded unseen.
        ///
        /// @tparam Arguments The types of the arguments, one or more.
        /// @param arguments The arguments of a constructor of `Value`, forwarded to it.
        template<typename... Arguments>
            requires(sizeof...(Arguments) >= 1 && std::constructible_from<Value, Arguments...> &&
                     !CopiesOrMoves<CachePadded, Arguments...>)
        constexpr explicit CachePadded(Arguments&&... arguments)
            : value_(std::forward<Arguments>(arguments)...)
        {
        }

        /// A copy of the value, where `Value` is copyable.
        CachePadded(const CachePadded&) = default;

        /// A copy of the value, where `Value` is copyable.
        ///
        /// @return This wrapper.
        CachePadded& operator=(const CachePadded&) = default;

        /// Moves the value, where `Value` is movable.
        CachePadded(CachePadded&&) = default;

        /// Moves the value, where `Value` is movable.
        ///
        /// @return This wrapper.
        CachePadded& operator=(CachePadded&&) = default;

        /// Destroys the value.
        ~CachePadded() = default;

        /// The value.
        ///
        /// @return The value, lent for as long as this wrapper lives.
        [[nodiscard]] constexpr Value& operator*() EXELIX_LIFETIME_BOUND
        {
            return value_;
        }

        /// The value, to read.
        ///
        /// @return The value, lent for as long as this wrapper lives.
        [[nodiscard]] constexpr const Value& operator*() const EXELIX_LIFETIME_BOUND
        {
            return value_;
        }

        /// The value, for a call of a member: `padded->size()`.
        ///
        /// @return The address of the value, lent for as long as this wrapper lives.
        [[nodiscard]] constexpr Value* operator->() EXELIX_LIFETIME_BOUND
        {
            return std::addressof(value_);
        }

        /// The value, to read, for a call of a member: `padded->size()`.
        ///
        /// @return The address of the value, lent for as long as this wrapper lives.
        [[nodiscard]] constexpr const Value* operator->() const EXELIX_LIFETIME_BOUND
        {
            return std::addressof(value_);
        }

    private:
        /// The value.
        // One `alignas`, of the larger alignment, and not one of each: of two on one declaration GCC keeps the last
        // and Clang the strictest. On the one member, it aligns the class and pads its size to a multiple.
        alignas(kAlignment) Value value_;
    };

    /// A value padded from one value deduces the type of that value, without its reference and its `const`:
    /// `CachePadded padded(std::uint64_t{42})` is a `CachePadded<std::uint64_t>`. A `CachePadded` handed alone is
    /// copied or moved, not padded again.
    ///
    /// @tparam Value The type of the value.
    template<typename Value>
        requires(Paddable<Value>)
    CachePadded(Value) -> CachePadded<Value>;

    static_assert(std::same_as<decltype(CachePadded(0)), CachePadded<int>>);
    static_assert(std::same_as<decltype(CachePadded(CachePadded<int>(0))), CachePadded<int>>);
} // namespace exelix

#endif // EXELIX_BASE_CACHE_PADDED_H_798BF3B6_3CF8_4522_9F4A_A9668421B0AE
