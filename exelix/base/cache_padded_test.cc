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
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <numeric>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

#include "exelix/base/attributes.h"
#include "exelix/base/cache_padded.h"
#include "exelix/parallel/execution.h"
#include "exelix/parallel/partition.h"
#include "exelix/testing/executions.h"
#include "exelix/testing/scramble.h"

namespace exelix
{
    namespace
    {

        constexpr std::size_t kLine = EXELIX_DESTRUCTIVE_INTERFERENCE_SIZE;

        // A value larger than one line.
        struct Wide
        {
            std::array<char, kLine + 1> bytes;
        };

        // A value aligned more strictly than one line.
        struct alignas(2 * kLine) Strict
        {
            char byte;
        };

        static_assert(CachePadded<char>::kAlignment == kLine);
        static_assert(CachePadded<std::uint64_t>::kAlignment == kLine);
        static_assert(CachePadded<Strict>::kAlignment == 2 * kLine);
        static_assert(alignof(CachePadded<int>) == kLine);
        static_assert(sizeof(CachePadded<int>) == kLine);
        static_assert(alignof(CachePadded<char>) == kLine);
        static_assert(sizeof(CachePadded<char>) == kLine);
        static_assert(sizeof(CachePadded<std::uint64_t>) == kLine);
        static_assert(sizeof(CachePadded<Wide>) == 2 * kLine);
        static_assert(alignof(CachePadded<Strict>) == 2 * kLine);
        static_assert(sizeof(CachePadded<Strict>) == 2 * kLine);

        static_assert(std::is_trivially_copyable_v<CachePadded<int>>);
        static_assert(std::is_trivially_copyable_v<CachePadded<Wide>>);
        static_assert(!std::is_trivially_copyable_v<CachePadded<std::string>>);
        static_assert(std::copyable<CachePadded<std::string>>);
        static_assert(!std::copy_constructible<CachePadded<std::atomic<bool>>>);
        static_assert(!std::move_constructible<CachePadded<std::atomic<bool>>>);
        static_assert(!std::copy_constructible<CachePadded<std::unique_ptr<int>>>);
        static_assert(std::movable<CachePadded<std::unique_ptr<int>>>);

        static_assert(std::default_initializable<CachePadded<int>>);
        static_assert(std::constructible_from<CachePadded<int>, int>);
        static_assert(!std::convertible_to<int, CachePadded<int>>);
        static_assert(std::constructible_from<CachePadded<std::pair<int, double>>, int, double>);
        static_assert(std::constructible_from<CachePadded<std::string>, std::size_t, char>);
        static_assert(!std::constructible_from<CachePadded<int>, std::string>);
        static_assert(!std::constructible_from<CachePadded<std::pair<int, int>>, int>);
        static_assert(!std::default_initializable<CachePadded<std::reference_wrapper<int>>>);

        static_assert(std::same_as<decltype(CachePadded(std::uint64_t{42})), CachePadded<std::uint64_t>>);
        static_assert(std::same_as<decltype(CachePadded(std::string("text"))), CachePadded<std::string>>);
        static_assert(std::same_as<decltype(CachePadded(std::declval<const int&>())), CachePadded<int>>);
        static_assert(std::same_as<decltype(CachePadded(std::declval<const CachePadded<int>&>())), CachePadded<int>>);
        static_assert(std::same_as<decltype(CachePadded(std::declval<CachePadded<int>>())), CachePadded<int>>);
        static_assert(*CachePadded(5) == 5);

        static_assert(*CachePadded<int>(3) == 3);
        static_assert(*CachePadded<int>() == 0);

        // Whether a padded `Value` can be named.
        template<typename Value>
        concept Padded = requires { typename CachePadded<Value>; };

        static_assert(Padded<int>);
        static_assert(Padded<const int>);
        static_assert(Padded<std::atomic<bool>>);
        static_assert(!Padded<int&>);
        static_assert(!Padded<int&&>);
        static_assert(!Padded<void>);
        static_assert(!Padded<int()>);

        TEST(CachePaddedTest, AValueIsMadeFromTheArgumentsItsOwnConstructorTakes)
        {
            const CachePadded<std::pair<int, double>> pair(4, 2.5);
            const CachePadded<std::string> text(std::size_t{3}, 'x');
            const CachePadded<int> zero;

            EXPECT_EQ(pair->first, 4);
            EXPECT_EQ(pair->second, 2.5);
            EXPECT_EQ(*text, "xxx");
            EXPECT_EQ(*zero, 0);
        }

        TEST(CachePaddedTest, TheTypeOfTheValueIsDeducedAndACopyDeducesACopy)
        {
            const CachePadded padded(std::uint64_t{42});
            const CachePadded other(padded);

            static_assert(std::same_as<decltype(padded), const CachePadded<std::uint64_t>>);
            static_assert(std::same_as<decltype(other), const CachePadded<std::uint64_t>>);
            EXPECT_EQ(*padded, std::uint64_t{42});
            EXPECT_EQ(*other, std::uint64_t{42});
        }

        TEST(CachePaddedTest, ACopyIsACopyOfTheValueAndAMoveMovesIt)
        {
            CachePadded<std::string> original(std::string("padded"));

            CachePadded<std::string> copy(original);
            const CachePadded<std::string> moved(std::move(copy));
            CachePadded<std::string> assigned;
            assigned = original;

            EXPECT_EQ(*original, "padded");
            EXPECT_EQ(*moved, "padded");
            EXPECT_EQ(*assigned, "padded");
        }

        TEST(CachePaddedTest, AValueThatIsOnlyMovedIsMovedInAndOut)
        {
            CachePadded<std::unique_ptr<int>> padded(std::make_unique<int>(9));

            CachePadded<std::unique_ptr<int>> moved(std::move(padded));
            const std::unique_ptr<int> taken = std::move(*moved);

            EXPECT_EQ(*taken, 9);
            EXPECT_EQ(*moved, nullptr);
        }

        TEST(CachePaddedTest, TheValueIsReadAndWrittenThroughTheWrapper)
        {
            CachePadded<std::vector<int>> padded;

            padded->push_back(1);
            (*padded).push_back(2);
            const CachePadded<std::vector<int>>& read = padded;

            EXPECT_EQ(read->size(), std::size_t{2});
            EXPECT_EQ((*read)[1], 2);
        }

        TEST(CachePaddedTest, NeighboursInAColumnAreAtLeastOneLineApart)
        {
            std::vector<CachePadded<std::uint64_t>> places(5);

            for (std::size_t place = 0; place + 1 < places.size(); ++place)
            {
                const auto first = std::bit_cast<std::uintptr_t>(std::addressof(*places[place]));
                const auto second = std::bit_cast<std::uintptr_t>(std::addressof(*places[place + 1]));

                EXPECT_GE(second - first, kLine);
                EXPECT_EQ(first % kLine, 0U);
            }
        }

        TEST(CachePaddedTest, PlacesOfThePartsOfALoopAreOneLineApartAndReduceToTheSameSumOnEveryExecution)
        {
            const testing::Executions executions;
            std::vector<std::uint64_t> column(3000);
            for (std::size_t index = 0; index < column.size(); ++index)
            {
                column[index] = testing::scramble(index) % 1000;
            }
            constexpr std::size_t kPartSize = 64;
            const std::uint64_t expected = std::accumulate(column.begin(), column.end(), std::uint64_t{0});

            for (const Execution execution : executions.all())
            {
                std::vector<CachePadded<std::uint64_t>> sums(Partition(column.size(), kPartSize).part_count());
                // The address of each part's place, as the piece of that part wrote through it.
                std::vector<std::uintptr_t> written(sums.size());

                execution.for_each_part(
                    kPartSize, column,
                    [&sums, &written](const std::size_t part, const std::span<const std::uint64_t> items)
                {
                    std::uint64_t& place = *sums[part];
                    place = std::accumulate(items.begin(), items.end(), std::uint64_t{0});
                    written[part] = std::bit_cast<std::uintptr_t>(std::addressof(place));
                });

                for (std::size_t part = 0; part + 1 < written.size(); ++part)
                {
                    EXPECT_EQ(written[part] % kLine, 0U) << execution << ", part " << part;
                    EXPECT_GE(written[part + 1] - written[part], kLine) << execution << ", part " << part;
                }
                std::uint64_t total = 0;
                for (const CachePadded<std::uint64_t>& sum : sums)
                {
                    total += *sum;
                }
                EXPECT_EQ(total, expected) << execution;
            }
        }

    } // namespace
} // namespace exelix
