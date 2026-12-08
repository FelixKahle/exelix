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
/// What the hooks of printing and hashing ask of the sink and the state Abseil hands them.
///
/// A type of the library that prints has a `friend` function template `AbslStringify(Sink&, value)`, and one that
/// hashes has `AbslHashValue(State, value)`; `std::formatter` and `operator<<` delegate to the first, and `std::hash`
/// to the second. The template parameters of the two hooks are bounded by the concepts of this file, which state the
/// calls each hook makes.
///
/// The file uses nothing of the library. Every type that prints or hashes uses it.

#ifndef EXELIX_BASE_PRINTING_H_26F15A1B_FDB8_458F_9142_854B539053EF
#define EXELIX_BASE_PRINTING_H_26F15A1B_FDB8_458F_9142_854B539053EF

#include <concepts>
#include <cstddef>
#include <string_view>
#include <utility>

namespace exelix
{
    /// A sink that `AbslStringify` writes a value's text into: it takes a piece of text by `sink.Append(piece)`, and
    /// by `AbslFormatFlush(&sink, piece)`.
    ///
    /// The two calls are the contract of Abseil's own sinks, those of `absl::StrCat`, `absl::StrFormat` and of the
    /// stream of a check, and a hook may write either way: by `sink.Append(piece)`, or by `absl::Format(&sink, ...)`,
    /// which flushes through the second.
    ///
    /// @tparam Sink The type of the sink.
    template<typename Sink>
    concept StringifySink = requires(Sink& sink, std::string_view piece) {
        sink.Append(piece);
        AbslFormatFlush(&sink, piece);
    };

    /// A state that `AbslHashValue` combines a value's members into: `State::combine(std::move(state), member)`, for
    /// a `std::size_t` member, answers a `State`, the state that has taken the member in.
    ///
    /// That call is how a hook feeds the members its type's `operator==` compares into the hash; the concept asks it
    /// of a `std::size_t`, the value every id and every count holds. It checks the shape of the call and no more:
    /// Abseil's `combine` is a template that takes a member of any type, so whether a member of another type hashes
    /// is for Abseil to say where the hook is instantiated. `absl::HashState` and the states `absl::Hash` hands a
    /// hook model it.
    ///
    /// @tparam State The type of the state.
    template<typename State>
    concept HashState = requires(State state, std::size_t member) {
        { State::combine(std::move(state), member) } -> std::same_as<State>;
    };
} // namespace exelix

#endif // EXELIX_BASE_PRINTING_H_26F15A1B_FDB8_458F_9142_854B539053EF
