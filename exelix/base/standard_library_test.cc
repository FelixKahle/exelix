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

// The pieces of the standard library that exelix relies on, each used once: a test that fails to compile here names
// what a standard library lacks, before a header of the library does. Only what both libc++ and libstdc++ have is
// used anywhere; `std::views::enumerate`, `cartesian_product`, `chunk` and `stride`, which Apple's libc++ lacks,
// are not.

#include <algorithm>
#include <array>
#include <atomic>
#include <concepts>
#include <condition_variable>
#include <cstddef>
#include <format>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

namespace exelix
{
    namespace
    {

        using ::testing::ElementsAre;

        // A view that makes a value per index as it is read, as the seats of a run are made: random access and
        // sized, though what it yields is no reference.
        static_assert(std::ranges::random_access_range<decltype(std::views::iota(std::size_t{0}, std::size_t{4}) |
                                                                std::views::transform(std::identity{}))>);
        static_assert(std::ranges::sized_range<decltype(std::views::iota(std::size_t{0}, std::size_t{4}) |
                                                        std::views::transform(std::identity{}))>);
        static_assert(std::ranges::borrowed_range<std::ranges::iota_view<std::size_t, std::size_t>>);
        static_assert(std::ranges::contiguous_range<std::array<int, 3>&> && std::ranges::sized_range<std::span<int>>);
        static_assert(std::formattable<std::string, char>);
        // The id of a thread, kept beside a lock with no lock of its own.
        static_assert(std::atomic<std::thread::id>::is_always_lock_free);

        // A value that is moved and never copied, as a seat is.
        struct OnlyMoved
        {
            explicit OnlyMoved(const int number)
                : value(number)
            {
            }

            OnlyMoved(const OnlyMoved&) = delete;
            OnlyMoved& operator=(const OnlyMoved&) = delete;
            OnlyMoved(OnlyMoved&&) noexcept = default;
            OnlyMoved& operator=(OnlyMoved&&) noexcept = default;
            ~OnlyMoved() = default;

            [[nodiscard]] int number() const
            {
                return value;
            }

            int value;
        };

        TEST(StandardLibraryTest, AThreadThatJoinsItselfHasRunWhenItIsDestroyed)
        {
            int written = 0;
            {
                const std::jthread thread([&written]
                {
                    written = 7;
                });
            }

            EXPECT_EQ(written, 7);
        }

        TEST(StandardLibraryTest, AThreadWaitsOnAConditionVariableUnderAMutexItHoldsUntilTheConditionIsMadeTrue)
        {
            std::mutex mutex;
            std::condition_variable variable;
            bool is_ready = false;
            std::size_t sleeps = 0;

            mutex.lock();
            {
                // The thread takes the mutex once the waiting thread's sleep releases it.
                const std::jthread thread([&mutex, &variable, &is_ready]
                {
                    const std::scoped_lock lock(mutex);
                    is_ready = true;
                    variable.notify_one();
                });

                // A lock that adopts the mutex the thread holds, waited on, and let go of without releasing it.
                std::unique_lock<std::mutex> lock(mutex, std::adopt_lock);
                while (!is_ready)
                {
                    variable.wait(lock);
                    ++sleeps;
                }
                EXPECT_EQ(lock.release(), &mutex);
                mutex.unlock();
            }

            EXPECT_TRUE(is_ready);
            EXPECT_GE(sleeps, std::size_t{1});
        }

        TEST(StandardLibraryTest, AVectorOfThreadsJoinsThemAllWhenItIsCleared)
        {
            std::array<int, 4> written{};
            std::vector<std::jthread> threads;
            threads.reserve(written.size());
            for (std::size_t place = 0; place < written.size(); ++place)
            {
                threads.emplace_back([&slot = written[place]]
                {
                    slot = 1;
                });
            }

            threads.clear();

            EXPECT_THAT(written, ElementsAre(1, 1, 1, 1));
        }

        TEST(StandardLibraryTest, AnAtomicCounterIsExchangedOnlyWhereItHoldsWhatWasRead)
        {
            std::atomic<std::size_t> next = 3;
            std::size_t read = 2;

            EXPECT_FALSE(next.compare_exchange_strong(read, 9, std::memory_order_relaxed));
            EXPECT_EQ(read, std::size_t{3});
            EXPECT_TRUE(next.compare_exchange_strong(read, 4, std::memory_order_relaxed));
            EXPECT_EQ(next.load(std::memory_order_relaxed), std::size_t{4});
        }

        TEST(StandardLibraryTest, ValuesThatAreOnlyMovedAreMovedBehindAVectorAndSortedByAProjection)
        {
            std::vector<OnlyMoved> from;
            from.emplace_back(3);
            from.emplace_back(1);
            from.emplace_back(2);
            std::vector<OnlyMoved> into;

            std::ranges::move(std::span<OnlyMoved>(from), std::back_inserter(into));
            // A projection by a lambda, not by a pointer to a member function, through which GCC's release build warns
            // of a read past an array that its own code for a virtual member makes.
            std::ranges::sort(into, std::ranges::less{}, [](const OnlyMoved& value)
            {
                return value.number();
            });

            ASSERT_EQ(into.size(), std::size_t{3});
            EXPECT_EQ(into[0].number(), 1);
            EXPECT_EQ(into[1].number(), 2);
            EXPECT_EQ(into[2].number(), 3);
        }

        TEST(StandardLibraryTest, AViewOfValuesMadeAsTheyAreReadIsMovedBehindAVector)
        {
            std::vector<OnlyMoved> into;

            std::ranges::move(std::views::iota(0, 3) |
                                  std::views::transform(
                                      [](const int number)
            {
                return OnlyMoved(number * 10);
            }),
                              std::back_inserter(into));

            ASSERT_EQ(into.size(), std::size_t{3});
            EXPECT_EQ(into[2].number(), 20);
        }

        TEST(StandardLibraryTest, AVariantIsVisitedByAConstrainedLambda)
        {
            const std::variant<int, std::string> held = std::string("text");

            const std::size_t size = std::visit(
                []<typename Held>
                    requires(std::copyable<Held>)
                (const Held& value)
            {
                return sizeof(value);
            },
                held);

            EXPECT_EQ(size, sizeof(std::string));
        }

        // The squares of the numbers of `kPlaces`, as a tuple: a pack of numbers expanded into a pack of values.
        template<std::size_t... kPlaces>
            requires(sizeof...(kPlaces) > 0)
        [[nodiscard]] constexpr std::tuple<decltype(kPlaces)...>
        squares_of(const std::index_sequence<kPlaces...> /*places*/)
        {
            return std::tuple<decltype(kPlaces)...>(kPlaces * kPlaces...);
        }

        TEST(StandardLibraryTest, APackOfIndicesFillsATupleThatIsTakenApart)
        {
            const auto [first, second, third] = squares_of(std::make_index_sequence<3>{});

            EXPECT_EQ(first, std::size_t{0});
            EXPECT_EQ(second, std::size_t{1});
            EXPECT_EQ(third, std::size_t{4});
        }

        TEST(StandardLibraryTest, AnOptionalOfAValueThatIsOnlyMovedIsFilledInPlaceAndEmptied)
        {
            std::optional<std::unique_ptr<int>> slot;

            slot.emplace(std::make_unique<int>(5));
            const std::unique_ptr<int> taken = std::move(*slot);
            slot.reset();

            EXPECT_EQ(*taken, 5);
            EXPECT_FALSE(slot.has_value());
        }

        TEST(StandardLibraryTest, ATextIsFormattedIntoAField)
        {
            EXPECT_EQ(std::format("[{:>6}]", std::string("ab")), "[    ab]");
        }

    } // namespace
} // namespace exelix
