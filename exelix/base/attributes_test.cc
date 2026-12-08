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
#include <bit>
#include <cstddef>
#include <cstdint>
#include <mutex>

#include "absl/log/check.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "exelix/base/attributes.h"

namespace exelix
{
    namespace
    {

        using ::testing::ElementsAre;

        // Adds each number of `addends` to the number of `sums` at the same place.
        // The two pointers are marked as reaching different arrays.
        void add_into(std::int64_t* const EXELIX_RESTRICT sums, const std::int64_t* const EXELIX_RESTRICT addends,
                      const std::size_t count)
        {
            for (std::size_t place = 0; place < count; ++place)
            {
                sums[place] += addends[place];
            }
        }

        // Out of line, so that the test calls a function that carries the attribute.
        EXELIX_NOINLINE std::int64_t doubled(const std::int64_t number)
        {
            return 2 * number;
        }

        // Inlined, so that the test calls a function that carries the attribute.
        EXELIX_ALWAYS_INLINE inline std::int64_t tripled(const std::int64_t number)
        {
            return 3 * number;
        }

        // Rarely called, so that the test calls a function that carries the
        // attribute.
        EXELIX_COLD std::int64_t negated(const std::int64_t number)
        {
            return -number;
        }

        // A projection with no state.
        struct Twice
        {
            std::int64_t operator()(const std::int64_t number) const
            {
                return 2 * number;
            }
        };

        // A number and a projection of it that takes no room of its own.
        struct Projected
        {
            std::int64_t number;
            EXELIX_NO_UNIQUE_ADDRESS Twice projection;
        };

        // The larger of two numbers, lent from one of the two arguments.
        const std::int64_t& larger(const std::int64_t& first EXELIX_LIFETIME_BOUND,
                                   const std::int64_t& second EXELIX_LIFETIME_BOUND)
        {
            return first < second ? second : first;
        }

        // A lock that counts how often it was taken, which the macros alone make a lock to the analysis.
        class EXELIX_CAPABILITY("mutex") CountingLock
        {
        public:
            // Takes the lock.
            void lock() EXELIX_ACQUIRE()
            {
                mutex_.lock();
                ++taken_;
            }

            // Releases the lock.
            void unlock() EXELIX_RELEASE()
            {
                mutex_.unlock();
            }

            // How often the lock was taken, read where no other thread takes it.
            [[nodiscard]] std::int64_t taken() const
            {
                return taken_;
            }

        private:
            std::mutex mutex_;
            std::int64_t taken_ = 0;
        };

        // Holds a `CountingLock` for a scope.
        class EXELIX_SCOPED_CAPABILITY CountingHold
        {
        public:
            explicit CountingHold(CountingLock& lock) EXELIX_ACQUIRE(lock)
                : lock_(&lock)
            {
                lock.lock();
            }

            CountingHold(const CountingHold&) = delete;
            CountingHold& operator=(const CountingHold&) = delete;
            CountingHold(CountingHold&&) = delete;
            CountingHold& operator=(CountingHold&&) = delete;

            ~CountingHold() EXELIX_RELEASE()
            {
                lock_->unlock();
            }

        private:
            CountingLock* lock_;
        };

        // A count that is read and written under its lock.
        class LockedCount
        {
        public:
            // One more than the count before, under a hold of the lock, for a caller that does not hold it.
            std::int64_t next() EXELIX_EXCLUDES(lock_)
            {
                const CountingHold hold(lock_);
                return add_one();
            }

            // One more than the count before, with the lock taken and released by hand.
            std::int64_t next_by_hand()
            {
                lock_.lock();
                const std::int64_t count = add_one();
                lock_.unlock();
                return count;
            }

            // The count, read with no lock where no other thread uses the count: the analysis, which would refuse
            // the read, is told not to read this body.
            EXELIX_NO_THREAD_SAFETY_ANALYSIS std::int64_t read_alone() const
            {
                return count_;
            }

            // How often the lock was taken.
            [[nodiscard]] std::int64_t times_locked() const
            {
                return lock_.taken();
            }

        private:
            // One more than the count before, for a caller that holds the lock.
            std::int64_t add_one() EXELIX_REQUIRES(lock_)
            {
                return ++count_;
            }

            CountingLock lock_;
            std::int64_t count_ EXELIX_GUARDED_BY(lock_) = 0;
        };

        // `dividend` halved, for an even `dividend`.
        std::int64_t half_of_even(const std::int64_t dividend)
        {
            EXELIX_ASSUME(dividend % 2 == 0);
            return dividend / 2;
        }

        // 1 for a positive number and -1 for a negative one, for a number that is
        // not zero.
        std::int64_t sign_of_non_zero(const std::int64_t number)
        {
            if (number > 0)
            {
                return 1;
            }
            if (number < 0)
            {
                return -1;
            }
            EXELIX_UNREACHABLE();
        }

        // Whether a `DCHECK` evaluates its condition in this build.
        bool is_condition_evaluated_by_dcheck()
        {
            bool evaluated = false;
            DCHECK([&evaluated]
            {
                evaluated = true;
                return true;
            }());
            return evaluated;
        }

        // The distance that keeps two things off each other's lines of the cache: a power of two, no smaller than
        // the alignment of any scalar, and no larger than a page of the smallest size a system uses.
        constexpr std::size_t kInterferenceSize = EXELIX_DESTRUCTIVE_INTERFERENCE_SIZE;
        static_assert(std::has_single_bit(kInterferenceSize));
        static_assert(kInterferenceSize >= alignof(std::max_align_t));
        static_assert(kInterferenceSize <= 4096);

        // The value on the machines the library is built and tested on, each asked by the macros its compilers
        // define: 128 on x86-64, where lines of 64 bytes are fetched in pairs, and on arm64, whose large cores have
        // lines of 128 bytes.
#if defined(__x86_64__) || defined(_M_X64) || defined(__aarch64__) || defined(_M_ARM64)
        static_assert(kInterferenceSize == 128);
#endif

        TEST(AttributesTest, TheInterferenceSizeIsAConstantOfTheBuild)
        {
            // Usable where the language asks for a constant: as the alignment of a type.
            struct alignas(EXELIX_DESTRUCTIVE_INTERFERENCE_SIZE) Apart
            {
                char item;
            };

            EXPECT_EQ(alignof(Apart), kInterferenceSize);
            EXPECT_EQ(sizeof(Apart), kInterferenceSize);
        }

        TEST(AttributesTest, RestrictedPointersReadAndWriteTheirArrays)
        {
            std::array<std::int64_t, 3> sums = {1, 2, 3};
            const std::array<std::int64_t, 3> addends = {10, 20, 30};

            add_into(sums.data(), addends.data(), sums.size());

            EXPECT_THAT(sums, ElementsAre(11, 22, 33));
        }

        TEST(AttributesTest, FunctionsWithAnInliningAttributeAnswerAsWithout)
        {
            EXPECT_EQ(doubled(21), 42);
            EXPECT_EQ(tripled(14), 42);
            EXPECT_EQ(negated(42), -42);
        }

        TEST(AttributesTest, AnEmptyMemberMarkedSoTakesNoRoomAndStillWorks)
        {
            const Projected projected{
                .number = 21,
                .projection = {},
            };

            EXPECT_EQ(sizeof(Projected), sizeof(std::int64_t));
            EXPECT_EQ(projected.projection(projected.number), 42);
        }

        TEST(AttributesTest, LifetimeBoundArgumentsAreLentBack)
        {
            const std::int64_t smaller_number = 3;
            const std::int64_t larger_number = 7;

            EXPECT_EQ(&larger(smaller_number, larger_number), &larger_number);
        }

        TEST(AttributesTest, AMemberGuardedByALockIsReadAndWrittenUnderIt)
        {
            LockedCount count;

            EXPECT_EQ(count.next(), 1);
            EXPECT_EQ(count.next(), 2);
        }

        TEST(AttributesTest, ALockMarkedSoIsTakenAndReleasedByHandAndByAHold)
        {
            LockedCount count;

            EXPECT_EQ(count.next(), 1);
            EXPECT_EQ(count.next_by_hand(), 2);
            EXPECT_EQ(count.times_locked(), 2);
        }

        TEST(AttributesTest, AFunctionTheAnalysisDoesNotReadReadsAGuardedMemberWithoutItsLock)
        {
            LockedCount count;
            static_cast<void>(count.next());

            EXPECT_EQ(count.read_alone(), 1);
        }

        TEST(AttributesTest, AssumeOfATrueConditionChangesNoAnswer)
        {
            EXPECT_EQ(half_of_even(84), 42);
            EXPECT_EQ(half_of_even(-6), -3);
        }

        TEST(AttributesTest, PredictionsAnswerTheConditionItself)
        {
            const std::int64_t number = 5;

            EXPECT_TRUE(EXELIX_PREDICT_TRUE(number > 0));
            EXPECT_FALSE(EXELIX_PREDICT_TRUE(number < 0));
            EXPECT_TRUE(EXELIX_PREDICT_FALSE(number > 0));
            EXPECT_FALSE(EXELIX_PREDICT_FALSE(number < 0));
        }

        TEST(AttributesTest, UnreachableIsNotReachedWhereItsConditionHolds)
        {
            EXPECT_EQ(sign_of_non_zero(9), 1);
            EXPECT_EQ(sign_of_non_zero(-9), -1);
        }

        TEST(AttributesTest, AssertionsAreOnExactlyWhereDcheckChecks)
        {
            EXPECT_EQ(EXELIX_ASSERTIONS_ON == 1, is_condition_evaluated_by_dcheck());
        }

// A broken condition is checked only in a build with assertions. In a build
// without them it is undefined behaviour, so these tests exist in the first
// alone.
#if EXELIX_ASSERTIONS_ON

        TEST(AttributesDeathTest, AssumeOfAFalseConditionEndsTheProgram)
        {
            EXPECT_DEATH(half_of_even(7), "dividend % 2 == 0");
        }

        TEST(AttributesDeathTest, UnreachableEndsTheProgramWhereItIsReached)
        {
            EXPECT_DEATH(sign_of_non_zero(0), "EXELIX_UNREACHABLE");
        }

#endif // EXELIX_ASSERTIONS_ON

    } // namespace
} // namespace exelix
