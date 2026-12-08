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

#include <array>
#include <atomic>
#include <chrono>
#include <concepts>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <thread>
#include <utility>

#include "gtest/gtest.h"

#include "exelix/base/attributes.h"
#include "exelix/base/mutex.h"
#include "exelix/testing/bounded_wait.h"
#include "exelix/testing/counting_new.h"

namespace exelix
{
    namespace
    {

        static_assert(!std::copy_constructible<Mutex>);
        static_assert(!std::move_constructible<Mutex>);
        static_assert(!std::assignable_from<Mutex&, const Mutex&>);
        static_assert(!std::assignable_from<Mutex&, Mutex>);
        static_assert(!std::copy_constructible<MutexLock>);
        static_assert(!std::move_constructible<MutexLock>);
        static_assert(!std::assignable_from<MutexLock&, const MutexLock&>);
        static_assert(!std::assignable_from<MutexLock&, MutexLock>);
        static_assert(!std::convertible_to<Mutex&, MutexLock>);
        static_assert(std::constructible_from<MutexLock, Mutex&>);
        static_assert(!std::constructible_from<MutexLock, const Mutex&>);
        static_assert(!std::copy_constructible<MutexRelease>);
        static_assert(!std::move_constructible<MutexRelease>);
        static_assert(!std::assignable_from<MutexRelease&, const MutexRelease&>);
        static_assert(!std::assignable_from<MutexRelease&, MutexRelease>);
        static_assert(!std::convertible_to<Mutex&, MutexRelease>);
        static_assert(std::constructible_from<MutexRelease, Mutex&>);
        static_assert(!std::constructible_from<MutexRelease, MutexLock&>);

        // Whether a lock is taken by hand, outside a hold.
        template<typename Lock>
        concept IsTakenByHand = requires(Lock& lock) { lock.lock(); };

        // Whether a lock is released by hand, outside a hold.
        template<typename Lock>
        concept IsReleasedByHand = requires(Lock& lock) { lock.unlock(); };

        // Whether a lock is waited under by hand, outside a hold.
        template<typename Lock>
        concept IsWaitedUnderByHand =
            requires(Lock& lock, std::condition_variable& variable, bool (*holds)()) { lock.wait(variable, holds); };

        // A lock is taken and released through a hold and a release alone, and waited under through a hold.
        static_assert(!IsTakenByHand<Mutex>);
        static_assert(!IsReleasedByHand<Mutex>);
        static_assert(!IsWaitedUnderByHand<Mutex>);
        static_assert(IsWaitedUnderByHand<MutexLock>);

        // Whether a hold of a lock waits with a condition of the type `Condition`.
        template<typename Condition>
        concept WaitsWith = requires(MutexLock& hold, std::condition_variable& variable, const Condition& holds) {
            hold.wait(variable, holds);
        };

        static_assert(WaitsWith<bool (*)()>);
        static_assert(WaitsWith<decltype([]
        {
            return true;
        })>);
        // A condition answers whether it holds: one that answers nothing is refused.
        static_assert(!WaitsWith<void (*)()>);
        // A condition is asked through a reference to `const`: one that changes itself as it is asked is refused.
        static_assert(!WaitsWith<decltype([count = 0]() mutable
        {
            return ++count > 1;
        })>);

        // How long a test waits for another thread before it fails: far above what a thread needs to arrive.
        constexpr std::chrono::milliseconds kArrivalBound(30'000);

        // A count that several threads add to, each under the lock.
        class SharedCount
        {
        public:
            // Adds one, under the lock.
            void add_one()
            {
                const MutexLock hold(mutex_);
                ++count_;
            }

            // The count, read under the lock.
            [[nodiscard]] std::int64_t count()
            {
                const MutexLock hold(mutex_);
                return count_;
            }

        private:
            Mutex mutex_;
            std::int64_t count_ EXELIX_GUARDED_BY(mutex_) = 0;
        };

        // A gate that threads wait at, under a `Mutex`, until another thread opens it.
        class Gate
        {
        public:
            // Waits until the gate is open, and counts each asking of whether it is.
            void wait_until_open()
            {
                MutexLock hold(mutex_);
                hold.wait(opened_, [this]() EXELIX_REQUIRES(mutex_)
                {
                    askings_.fetch_add(1);
                    return is_open_;
                });
            }

            // Opens the gate and wakes every thread that waits at it, with one notify to all.
            void open()
            {
                const MutexLock hold(mutex_);
                is_open_ = true;
                opened_.notify_all();
            }

            // Wakes one thread that waits at the gate, if one does.
            void wake_one()
            {
                const MutexLock hold(mutex_);
                opened_.notify_one();
            }

            // How often a waiting thread asked whether the gate is open.
            [[nodiscard]] std::size_t askings() const
            {
                return askings_.load();
            }

        private:
            Mutex mutex_;
            std::condition_variable opened_;
            bool is_open_ EXELIX_GUARDED_BY(mutex_) = false;
            std::atomic<std::size_t> askings_ = 0;
        };

        // A number that one thread writes while another holds the lock's release.
        class Handover
        {
        public:
            // Holds the lock, lets it go for as long as it takes another thread to write the number under it, and
            // reads the number under the lock again.
            //
            // Answers whether the other thread wrote within the bound, and the number read after the release.
            [[nodiscard]] std::pair<bool, std::int64_t> release_until_written()
            {
                const MutexLock hold(mutex_);
                bool written = false;
                {
                    const MutexRelease release(mutex_);
                    is_released_.store(true);
                    written = testing::wait_until([this]
                    {
                        return is_written_.load();
                    }, kArrivalBound);
                }
                return {written, number_};
            }

            // Waits, with a bound, until the lock is released, and writes the number under it.
            [[nodiscard]] bool write_once_released(const std::int64_t number)
            {
                const bool released = testing::wait_until([this]
                {
                    return is_released_.load();
                }, kArrivalBound);
                const MutexLock hold(mutex_);
                number_ = number;
                is_written_.store(true);
                return released;
            }

        private:
            Mutex mutex_;
            std::int64_t number_ EXELIX_GUARDED_BY(mutex_) = 0;
            std::atomic<bool> is_released_ = false;
            std::atomic<bool> is_written_ = false;
        };

        TEST(MutexTest, ALockHeldForAScopeIsFreeAfterIt)
        {
            Mutex mutex;
            {
                const MutexLock hold(mutex);
            }

            // Where the hold had not released it, this would wait for good.
            const MutexLock again(mutex);

            SUCCEED();
        }

        TEST(MutexTest, ThreadsThatAddUnderTheLockLoseNoAddition)
        {
            SharedCount shared;
            constexpr std::size_t kThreads = 4;
            constexpr std::int64_t kAdditions = 5000;

            {
                std::array<std::jthread, kThreads> threads;
                for (std::jthread& thread : threads)
                {
                    thread = std::jthread([&shared]
                    {
                        for (std::int64_t addition = 0; addition < kAdditions; ++addition)
                        {
                            shared.add_one();
                        }
                    });
                }
            }

            EXPECT_EQ(shared.count(), static_cast<std::int64_t>(kThreads) * kAdditions);
        }

        TEST(MutexTest, AWaitWhoseConditionHoldsAsksOnceAndReturnsHoldingTheLock)
        {
            Mutex mutex;
            std::condition_variable variable;
            std::size_t askings = 0;

            {
                MutexLock hold(mutex);
                // No thread notifies `variable`: a wait that slept before it asked would not return.
                hold.wait(variable, [&askings]
                {
                    ++askings;
                    return true;
                });
            }

            EXPECT_EQ(askings, std::size_t{1});
        }

        TEST(MutexTest, AWaitSleepsWithTheLockReleasedAndEndsWhenItsConditionIsMadeTrueAndNotified)
        {
            Gate gate;
            std::atomic<bool> passed = false;

            const std::jthread waiter([&gate, &passed]
            {
                gate.wait_until_open();
                passed.store(true);
            });
            // The waiter asked once and found the gate closed, so it sleeps, or is about to. The gate is opened
            // whatever the answer, so that the waiter is joined.
            EXPECT_TRUE(testing::wait_until([&gate]
            {
                return gate.askings() >= 1;
            }, kArrivalBound));
            EXPECT_FALSE(passed.load());

            // Taking the lock to open the gate waits for the waiter to release it, which its sleep does.
            gate.open();

            EXPECT_TRUE(testing::wait_until([&passed]
            {
                return passed.load();
            }, kArrivalBound));
            // Asked before it slept and after it woke, and once more for each wakeup that came for nothing.
            EXPECT_GE(gate.askings(), std::size_t{2});
        }

        TEST(MutexTest, EveryThreadThatWaitsUnderTheLockReturnsOnceItsConditionIsMadeTrueAndAllAreNotified)
        {
            Gate gate;
            constexpr std::size_t kWaiters = 4;
            std::atomic<std::size_t> passed = 0;

            {
                std::array<std::jthread, kWaiters> waiters;
                for (std::jthread& waiter : waiters)
                {
                    waiter = std::jthread([&gate, &passed]
                    {
                        gate.wait_until_open();
                        passed.fetch_add(1);
                    });
                }
                // Each waiter asked once and found the gate closed, so it sleeps, or is about to.
                EXPECT_TRUE(testing::wait_until([&gate]
                {
                    return gate.askings() >= kWaiters;
                }, kArrivalBound));

                gate.open();

                EXPECT_TRUE(testing::wait_until([&passed]
                {
                    return passed.load() == kWaiters;
                }, kArrivalBound));
                // Where a waiter did not return, the expectation above failed; each that still sleeps is woken on
                // its own, so that every waiter is joined and the test ends as a failure rather than a hang. A pass
                // wakes one waiter, of which there are `kWaiters`.
                for (std::size_t waiter = passed.load(); waiter < kWaiters; ++waiter)
                {
                    gate.wake_one();
                }
            }

            EXPECT_EQ(passed.load(), kWaiters);
        }

        TEST(MutexTest, AReleaseLetsAnotherThreadTakeTheLockAndTakesItAgainAtItsEnd)
        {
            Handover handover;
            bool released = false;

            std::jthread writer([&handover, &released]
            {
                released = handover.write_once_released(42);
            });
            const auto [written, number] = handover.release_until_written();
            writer.join();

            EXPECT_TRUE(released);
            EXPECT_TRUE(written);
            EXPECT_EQ(number, 42);
        }

        TEST(MutexTest, TakingAndReleasingALockAndWaitingUnderItAllocateNothing)
        {
            Gate gate;
            std::atomic<bool> measured = false;
            testing::Allocations of_waiter;

            // The waiter sleeps under the lock until the gate opens, and counts what it allocates meanwhile.
            std::jthread waiter([&gate, &measured, &of_waiter]
            {
                const testing::Allocations before = testing::allocations_on_this_thread();
                gate.wait_until_open();
                of_waiter = testing::allocations_on_this_thread() - before;
                measured.store(true);
            });

            const testing::Allocations before = testing::allocations_on_this_thread();
            {
                Mutex mutex;
                std::condition_variable variable;
                {
                    MutexLock hold(mutex);
                    hold.wait(variable, []
                    {
                        return true;
                    });
                    {
                        const MutexRelease release(mutex);
                    }
                }
                variable.notify_all();
            }
            const testing::Allocations after = testing::allocations_on_this_thread();
            // The gate is opened whatever the answer, so that the waiter is joined.
            EXPECT_TRUE(testing::wait_until([&gate]
            {
                return gate.askings() >= 1;
            }, kArrivalBound));
            gate.open();
            waiter.join();

            EXPECT_EQ(after - before, testing::Allocations{});
            EXPECT_TRUE(measured.load());
            EXPECT_EQ(of_waiter, testing::Allocations{});
        }

    } // namespace
} // namespace exelix
