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

// A source that does not compile under Clang's analysis of locks, and is meant not to. Three members guarded by a
// `Mutex` are read under the lock: under a `MutexLock`, after a `MutexRelease` inside one has ended, and inside a
// wait. Each of the rest breaks the lock once: a member read without the lock, a member read inside a release, a lock
// taken twice, a lock released that is not held, and a function that takes the lock called while it is held. The
// test `exelix_base_mutex_refused_read` compiles it and reads that each of the five is refused and none of the three
// reads is.

#include <condition_variable>
#include <cstdint>

#include "exelix/base/attributes.h"
#include "exelix/base/mutex.h"

namespace exelix
{
    // Counts guarded by one lock, read and written rightly and wrongly.
    class GuardedCounts
    {
    public:
        // A count read under a `MutexLock`, which the analysis takes.
        std::int64_t read_under_hold()
        {
            const MutexLock hold(mutex_);
            return count_under_hold_;
        }

        // A count read once a release inside a hold has ended, which the analysis takes.
        std::int64_t read_after_release()
        {
            const MutexLock hold(mutex_);
            {
                const MutexRelease release(mutex_);
            }
            return count_after_release_;
        }

        // A count read by the condition of a wait, which the analysis takes.
        void wait_for_count()
        {
            MutexLock hold(mutex_);
            hold.wait(changed_, [this]() EXELIX_REQUIRES(mutex_)
            {
                return count_in_wait_ > 0;
            });
        }

        // A count read without the lock, which the analysis refuses.
        std::int64_t read_without_lock()
        {
            return count_without_lock_;
        }

        // A count read inside a release, which the analysis refuses.
        std::int64_t read_inside_release()
        {
            const MutexLock hold(mutex_);
            const MutexRelease release(mutex_);
            return count_inside_release_;
        }

        // The lock taken twice, which the analysis refuses.
        void take_twice()
        {
            const MutexLock hold(mutex_);
            const MutexLock again(mutex_);
        }

        // A lock released that is not held, which the analysis refuses.
        void release_unheld()
        {
            const MutexRelease release(mutex_);
        }

        // A function that takes the lock, called with it held, which the analysis refuses.
        void call_taker_while_held()
        {
            const MutexLock hold(mutex_);
            take_alone();
        }

    private:
        // Takes the lock, which its caller does not hold.
        void take_alone() EXELIX_EXCLUDES(mutex_)
        {
            const MutexLock hold(mutex_);
        }

        Mutex mutex_;
        std::condition_variable changed_;
        std::int64_t count_under_hold_ EXELIX_GUARDED_BY(mutex_) = 0;
        std::int64_t count_after_release_ EXELIX_GUARDED_BY(mutex_) = 0;
        std::int64_t count_in_wait_ EXELIX_GUARDED_BY(mutex_) = 0;
        std::int64_t count_without_lock_ EXELIX_GUARDED_BY(mutex_) = 0;
        std::int64_t count_inside_release_ EXELIX_GUARDED_BY(mutex_) = 0;
    };
} // namespace exelix
