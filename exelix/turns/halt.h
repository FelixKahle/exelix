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
/// The flag of a run that tells its steps to end early: `Halt`.
///
/// A run is halted when a worker stops it or when its workers pass its bound on busy turns. Once the flag is set it
/// stays set, and no worker is given a further turn. A step may still begin in the moment the flag is set, on a
/// thread that has not seen it yet, so after the halt each worker takes one further step at most; its exchange is
/// made, and its answer changes nothing. The flag is advisory: nothing exact rests on it, and how a run ended is read
/// from its table.
///
/// The file uses `attributes.h` and `cache_padded.h` of the library. The table of a run sets the flag, and a `Turn`
/// reads it.

#ifndef EXELIX_TURNS_HALT_H_9D8A9092_CCC9_4331_8605_EBC174D26387
#define EXELIX_TURNS_HALT_H_9D8A9092_CCC9_4331_8605_EBC174D26387

#include <atomic>

#include "exelix/base/attributes.h"
#include "exelix/base/cache_padded.h"

namespace exelix
{
    /// The flag of one run that tells its steps to end early.
    ///
    /// It starts unset, and once set it stays set. Any thread may set it and any thread may read it. It stands on
    /// lines of the cache of its own, as a `CachePadded` value: every step of the run polls it while the run's other
    /// state is written, and a flag that shared a line with that state would be fetched anew by every poll.
    ///
    /// Neither copyable nor movable: the steps of a run hold its address.
    class Halt
    {
    public:
        /// The flag, unset.
        Halt() = default;

        /// Not copyable: the steps of a run hold its address.
        Halt(const Halt&) = delete;

        /// Not copyable: the steps of a run hold its address.
        ///
        /// @return This flag.
        Halt& operator=(const Halt&) = delete;

        /// Not movable: the steps of a run hold its address.
        Halt(Halt&&) = delete;

        /// Not movable: the steps of a run hold its address.
        ///
        /// @return This flag.
        Halt& operator=(Halt&&) = delete;

        /// Leaves nothing behind.
        ~Halt() = default;

        /// Sets the flag, for good.
        void set()
        {
            // The flag orders no other memory, and a poll may only be early or late: relaxed.
            is_set_->store(true, std::memory_order_relaxed);
        }

        /// Whether the flag is set. The answer may come late: a poll that sees `false` may be followed by a set at
        /// once.
        ///
        /// @return `true` once `set` was called.
        [[nodiscard]] bool is_set() const
        {
            return is_set_->load(std::memory_order_relaxed);
        }

    private:
        /// Whether the run is halted, on lines of its own.
        CachePadded<std::atomic<bool>> is_set_{false};
    };

    static_assert(alignof(Halt) == EXELIX_DESTRUCTIVE_INTERFERENCE_SIZE &&
                  sizeof(Halt) == EXELIX_DESTRUCTIVE_INTERFERENCE_SIZE);
} // namespace exelix

#endif // EXELIX_TURNS_HALT_H_9D8A9092_CCC9_4331_8605_EBC174D26387
