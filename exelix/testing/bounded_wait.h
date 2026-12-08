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
/// A wait that ends by its own bound: `wait_until`.
///
/// A test that waits for another thread, or for the system, to do something must end even where that never
/// happens. `wait_until` asks a condition once a millisecond, at most as many times as its bound has milliseconds,
/// and answers whether it came to hold.
///
/// The file uses nothing of the library. The tests that wait use it.

#ifndef EXELIX_TESTING_BOUNDED_WAIT_H_3BEC62B3_E306_4E12_A7F8_389F129E0257
#define EXELIX_TESTING_BOUNDED_WAIT_H_3BEC62B3_E306_4E12_A7F8_389F129E0257

#include <chrono>
#include <concepts>
#include <thread>

namespace exelix::testing
{
    /// Waits until `holds` answers `true`, for at most `bound`: it asks at once, and again after each of at most
    /// `bound` waits of a millisecond.
    ///
    /// @tparam Condition The type of the condition.
    /// @param holds The condition, asked on the calling thread.
    /// @param bound The longest wait.
    /// @return Whether the condition held at its last asking.
    template<typename Condition>
        requires(std::predicate<Condition&>)
    [[nodiscard]] bool wait_until(Condition holds, const std::chrono::milliseconds bound)
    {
        for (std::chrono::milliseconds waited{0}; waited < bound; ++waited)
        {
            if (holds())
            {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return holds();
    }
} // namespace exelix::testing

#endif // EXELIX_TESTING_BOUNDED_WAIT_H_3BEC62B3_E306_4E12_A7F8_389F129E0257
