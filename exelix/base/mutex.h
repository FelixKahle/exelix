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
/// The lock of the library: `Mutex`, the standard's mutex as a lock that Clang's analysis of locks knows;
/// `MutexLock`, which holds a `Mutex` for a scope and waits under it on a `std::condition_variable`; and
/// `MutexRelease`, which lets a held `Mutex` go for a scope, while the caller's code runs, and takes it again.
///
/// The standard's own mutex is a lock to the analysis on one standard library alone, and there only where a macro
/// asks for it, so a member that `EXELIX_GUARDED_BY` names a lock for is guarded by a `Mutex`. A `Mutex` is taken,
/// released and waited under only through the two scoped types, so that a wait stands inside a hold of its lock
/// and every release is matched where it is written. Within a function, Clang's analysis refuses a lock taken twice,
/// a release of a lock that is not held, a scope that ends holding a lock it did not take, and an access to a
/// guarded member without its lock.
///
/// The file uses `attributes.h` of the library. `thread_pool.h` and `opportunistic.h` use it.

#ifndef EXELIX_BASE_MUTEX_H_7A1DA0D6_3631_4DD6_ABD7_A8D783F25440
#define EXELIX_BASE_MUTEX_H_7A1DA0D6_3631_4DD6_ABD7_A8D783F25440

#include <concepts>
#include <condition_variable>
#include <memory>
#include <mutex>

#include "exelix/base/attributes.h"

namespace exelix
{
    /// A lock that one thread holds at a time: the standard's mutex, which Clang's analysis of locks knows as a
    /// lock, so that a member may be marked `EXELIX_GUARDED_BY` it.
    ///
    /// It has no operation of its own: a `MutexLock` takes it for a scope and waits under it, and a `MutexRelease`
    /// lets it go for a scope inside one. Taking and releasing it costs what the standard's mutex costs. It
    /// allocates nothing.
    ///
    /// Neither copyable nor movable: the threads that take it hold its address.
    ///
    /// @invariant No thread holds the lock when it is destroyed.
    class EXELIX_CAPABILITY("mutex") Mutex
    {
    public:
        /// A lock that no thread holds.
        Mutex() = default;

        /// Not copyable: the threads that take it hold its address.
        Mutex(const Mutex&) = delete;

        /// Not copyable: the threads that take it hold its address.
        ///
        /// @return This lock.
        Mutex& operator=(const Mutex&) = delete;

        /// Not movable: the threads that take it hold its address.
        Mutex(Mutex&&) = delete;

        /// Not movable: the threads that take it hold its address.
        ///
        /// @return This lock.
        Mutex& operator=(Mutex&&) = delete;

        /// Ends the lock, which no thread holds.
        ~Mutex() = default;

    private:
        friend class MutexLock;
        friend class MutexRelease;

        /// Takes the lock, and waits, asleep, while another thread holds it.
        // The analysis would read the standard's mutex inside as a lock of its own on a standard library that marks
        // it as one, and find it held at the return: the body is the lock itself.
        EXELIX_NO_THREAD_SAFETY_ANALYSIS void lock() EXELIX_ACQUIRE()
        {
            mutex_.lock();
        }

        /// Releases the lock, which the calling thread holds.
        // The analysis would read the standard's mutex inside as a lock of its own on a standard library that marks
        // it as one, and find it released without being held: the body is the lock itself.
        EXELIX_NO_THREAD_SAFETY_ANALYSIS void unlock() EXELIX_RELEASE()
        {
            mutex_.unlock();
        }

        /// The lock itself.
        std::mutex mutex_;
    };

    /// Holds a `Mutex` from its making to its end: the constructor takes the lock, and the destructor releases it.
    /// A thread that holds it waits under the lock for a condition with `wait`.
    ///
    /// Made as a statement of its own and dropped, `MutexLock{mutex};`, it would release the lock at once, so its
    /// constructor's result must not be dropped. Clang's analysis refuses a hold of a lock that the function holds
    /// already.
    ///
    /// Neither copyable nor movable: the lock it holds is released once, where it was taken.
    ///
    /// @invariant It points to the lock it holds, which is never null, which its maker owns and keeps alive while
    ///     it lives, and which the calling thread holds from its making to its end, but inside the scope of a
    ///     `MutexRelease` of it.
    class EXELIX_SCOPED_CAPABILITY MutexLock
    {
    public:
        /// Takes `mutex`, and waits, asleep, while another thread holds it.
        ///
        /// @param mutex The lock, which the calling thread does not hold.
        [[nodiscard]] explicit MutexLock(Mutex& mutex EXELIX_LIFETIME_BOUND) EXELIX_ACQUIRE(mutex)
            : mutex_(std::addressof(mutex))
        {
            mutex.lock();
        }

        /// Not copyable: the lock it holds is released once.
        MutexLock(const MutexLock&) = delete;

        /// Not copyable: the lock it holds is released once.
        ///
        /// @return This hold.
        MutexLock& operator=(const MutexLock&) = delete;

        /// Not movable: the lock it holds is released where it was taken.
        MutexLock(MutexLock&&) = delete;

        /// Not movable: the lock it holds is released where it was taken.
        ///
        /// @return This hold.
        MutexLock& operator=(MutexLock&&) = delete;

        /// Releases the lock.
        ~MutexLock() EXELIX_RELEASE()
        {
            mutex_->unlock();
        }

        /// Waits until `holds()` answers `true`, asleep on `variable` with the lock released while it does not, and
        /// returns holding the lock.
        ///
        /// `holds` is asked under the lock before every sleep and after every wakeup, a spurious wakeup included,
        /// so the wait returns only where it answered `true`, and returns at once, without releasing the lock,
        /// where it answers `true` at the first asking. A thread that makes the condition true under this lock
        /// and then notifies `variable` under it ends the wait: the waiting thread asks either after that write,
        /// or before it and is asleep on `variable` when the notify comes, since the lock is released only by the
        /// sleep itself.
        ///
        /// @tparam Condition The type of the condition.
        /// @param variable The condition variable that the threads that make the condition true notify, which
        ///     is waited on under this lock alone.
        /// @param holds The condition, which reads only what this lock guards.
        /// @pre No `MutexRelease` of the lock is in scope: the lock is held.
        // The analysis would read the standard's mutex inside as a lock of its own, and the condition as a call
        // that needs the lock this hold holds, which it cannot name here: the body is the lock itself.
        template<typename Condition>
            requires(std::predicate<const Condition&>)
        EXELIX_NO_THREAD_SAFETY_ANALYSIS void wait(std::condition_variable& variable, const Condition holds)
        {
            // The condition variable takes the lock as a `std::unique_lock`: this one adopts the lock the hold
            // holds, and is let go of, not released, at the end, so the hold holds the lock again.
            std::unique_lock<std::mutex> lock(mutex_->mutex_, std::adopt_lock);
            // Each pass asks the condition and sleeps once. Its end rests on the threads that make the condition
            // true, as each caller argues where it waits; a pass that a spurious wakeup ends only asks again.
            while (!holds())
            {
                variable.wait(lock);
            }
            static_cast<void>(lock.release());
        }

    private:
        /// The lock it holds.
        Mutex* mutex_;
    };

    /// Lets a `Mutex` that the calling thread holds go from its making to its end: the constructor releases the
    /// lock, and the destructor takes it again. It stands around the code of a caller that runs with no lock held,
    /// inside a `MutexLock` of the lock or a function that needs the lock held.
    ///
    /// Made as a statement of its own and dropped, it would take the lock again at once, so its constructor's result
    /// must not be dropped. Clang's analysis refuses a release of a lock the function does not hold, and an access
    /// to a member the lock guards inside the scope.
    ///
    /// Neither copyable nor movable: the lock is taken again once, where it was released.
    ///
    /// @invariant It points to the lock it released, which is never null, which its maker owns and keeps alive
    ///     while it lives, and which the calling thread does not hold from its making to its end.
    class EXELIX_SCOPED_CAPABILITY MutexRelease
    {
    public:
        /// Releases `mutex`.
        ///
        /// @param mutex The lock, which the calling thread holds.
        [[nodiscard]] explicit MutexRelease(Mutex& mutex EXELIX_LIFETIME_BOUND) EXELIX_RELEASE(mutex)
            : mutex_(std::addressof(mutex))
        {
            mutex.unlock();
        }

        /// Not copyable: the lock is taken again once.
        MutexRelease(const MutexRelease&) = delete;

        /// Not copyable: the lock is taken again once.
        ///
        /// @return This release.
        MutexRelease& operator=(const MutexRelease&) = delete;

        /// Not movable: the lock is taken again where it was released.
        MutexRelease(MutexRelease&&) = delete;

        /// Not movable: the lock is taken again where it was released.
        ///
        /// @return This release.
        MutexRelease& operator=(MutexRelease&&) = delete;

        /// Takes the lock again, and waits, asleep, while another thread holds it.
        // The analysis reads the end of a scoped release as the end of the scope, which gives back what its maker
        // let go of: so it is marked as releasing the scope, as Clang's own unlocker is.
        ~MutexRelease() EXELIX_RELEASE()
        {
            mutex_->lock();
        }

    private:
        /// The lock it released.
        Mutex* mutex_;
    };
} // namespace exelix

#endif // EXELIX_BASE_MUTEX_H_7A1DA0D6_3631_4DD6_ABD7_A8D783F25440
