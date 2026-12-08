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
#include <concepts>
#include <cstddef>
#include <format>
#include <limits>
#include <list>
#include <ranges>
#include <span>
#include <sstream>
#include <type_traits>
#include <utility>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "exelix/base/attributes.h"
#include "exelix/parallel/partition.h"

namespace exelix
{
    namespace
    {

        using ::testing::ElementsAre;
        using ::testing::IsEmpty;

        constexpr std::size_t kLargest = std::numeric_limits<std::size_t>::max();

        static_assert(std::is_trivially_copyable_v<Partition>);
        static_assert(!std::default_initializable<Partition>);

        static_assert(Partition(10, 3).index_count() == 10);
        static_assert(Partition(10, 3).part_size() == 3);
        static_assert(Partition(10, 3).part_count() == 4);
        static_assert(Partition(9, 3).part_count() == 3);
        static_assert(Partition(2, 3).part_count() == 1);
        static_assert(Partition(0, 3).part_count() == 0);
        static_assert(Partition(0, 3).is_empty());
        static_assert(!Partition(1, 3).is_empty());
        static_assert(Partition(10, 3) == Partition(10, 3));
        static_assert(Partition(10, 3) != Partition(10, 4));
        static_assert(Partition(10, 3) != Partition(9, 3));

        static_assert(Partition(10, 3).indices(0).front() == 0 && Partition(10, 3).indices(0).size() == 3);
        static_assert(Partition(10, 3).indices(3).front() == 9 && Partition(10, 3).indices(3).size() == 1);
        static_assert(Partition(10, 3).indices(4).empty());

        // The largest counts wrap nowhere.
        static_assert(Partition(kLargest, kLargest - 1).part_count() == 2);
        static_assert(Partition(kLargest, kLargest - 1).indices(1).front() == kLargest - 1);
        static_assert(Partition(kLargest, kLargest - 1).indices(1).size() == 1);
        static_assert(Partition(kLargest, kLargest - 1).indices(2).empty());
        static_assert(Partition(kLargest, 2).indices(kLargest).empty());
        static_assert(Partition(kLargest, 1).part_count() == kLargest);

        // Whether a partition cuts a part out of `Items`: a column that outlives the call.
        template<typename Items>
        concept Sliceable = requires(const Partition partition, Items items) {
            partition.slice(static_cast<Items>(items), std::size_t{0});
        };

        static_assert(Sliceable<std::vector<int>&>);
        static_assert(Sliceable<const std::vector<int>&>);
        static_assert(Sliceable<std::array<int, 4>&>);
        static_assert(Sliceable<std::span<int>>);
        static_assert(!Sliceable<std::vector<int>>);
        static_assert(!Sliceable<std::list<int>&>);

        static_assert(
            std::same_as<decltype(Partition(4, 2).slice(std::declval<std::vector<int>&>(), 0)), std::span<int>>);
        static_assert(std::same_as<decltype(Partition(4, 2).slice(std::declval<const std::vector<int>&>(), 0)),
                                   std::span<const int>>);

        // The indices of a part, copied into a column. The matchers of GoogleMock walk a range by iterators of the
        // kind C++17 knew, and the iterator of a run of 64-bit indices is none on a standard library that counts
        // its distances in a type wider than any built-in integer, as Microsoft's does: there a part is matched
        // through its copy.
        std::vector<std::size_t> copy_of(const Partition::Indices indices)
        {
            std::vector<std::size_t> copy;
            copy.reserve(indices.size());
            for (const std::size_t index : indices)
            {
                copy.push_back(index);
            }
            return copy;
        }

        TEST(PartitionTest, EveryIndexLiesInExactlyOnePart)
        {
            for (std::size_t index_count = 0; index_count <= 40; ++index_count)
            {
                for (std::size_t part_size = 1; part_size <= 45; ++part_size)
                {
                    const Partition partition(index_count, part_size);
                    std::size_t next = 0;

                    for (std::size_t part = 0; part < partition.part_count(); ++part)
                    {
                        const Partition::Indices indices = partition.indices(part);
                        ASSERT_FALSE(indices.empty()) << partition << ", part " << part;
                        EXPECT_LE(indices.size(), part_size) << partition << ", part " << part;
                        for (const std::size_t index : indices)
                        {
                            EXPECT_EQ(index, next) << partition << ", part " << part;
                            ++next;
                        }
                    }

                    EXPECT_EQ(next, index_count) << partition;
                }
            }
        }

        TEST(PartitionTest, EveryPartButTheLastIsFull)
        {
            const Partition partition(10, 3);

            EXPECT_THAT(copy_of(partition.indices(0)), ElementsAre(0, 1, 2));
            EXPECT_THAT(copy_of(partition.indices(1)), ElementsAre(3, 4, 5));
            EXPECT_THAT(copy_of(partition.indices(2)), ElementsAre(6, 7, 8));
            EXPECT_THAT(copy_of(partition.indices(3)), ElementsAre(9));
        }

        TEST(PartitionTest, APartPastTheLastHoldsNothing)
        {
            const Partition partition(10, 3);

            EXPECT_THAT(partition.indices(4), IsEmpty());
            EXPECT_THAT(partition.indices(1000), IsEmpty());
            EXPECT_EQ(partition.indices(4).begin(), partition.indices(4).end());
        }

        TEST(PartitionTest, ThePartsAreARangeOfTheirIndices)
        {
            const Partition partition(7, 3);
            const std::ranges::random_access_range auto parts = partition.parts();

            ASSERT_EQ(std::ranges::size(parts), std::size_t{3});
            EXPECT_THAT(copy_of(parts[0]), ElementsAre(0, 1, 2));
            EXPECT_THAT(copy_of(parts[1]), ElementsAre(3, 4, 5));
            EXPECT_THAT(copy_of(parts[2]), ElementsAre(6));
            EXPECT_THAT(Partition(0, 3).parts(), IsEmpty());
        }

        TEST(PartitionTest, ThePartsOutliveThePartitionTheyCameFrom)
        {
            const auto parts = Partition(5, 2).parts();

            static_assert(std::ranges::view<std::remove_const_t<decltype(parts)>>);
            static_assert(std::ranges::sized_range<decltype(parts)>);
            ASSERT_EQ(std::ranges::size(parts), std::size_t{3});
            EXPECT_THAT(copy_of(parts[0]), ElementsAre(0, 1));
            EXPECT_THAT(copy_of(parts[1]), ElementsAre(2, 3));
            EXPECT_THAT(copy_of(parts[2]), ElementsAre(4));
        }

        TEST(PartitionTest, APartSizeLargerThanTheCountMakesOnePartOfEveryIndex)
        {
            std::vector<int> items{1, 2, 3};
            const Partition partition(items.size(), 100);

            EXPECT_EQ(partition.part_count(), std::size_t{1});
            EXPECT_THAT(copy_of(partition.indices(0)), ElementsAre(0, 1, 2));
            EXPECT_THAT(partition.slice(items, 0), ElementsAre(1, 2, 3));
            EXPECT_THAT(partition.slice(items, 1), IsEmpty());
        }

        TEST(PartitionTest, AnEmptyColumnHasNoPartAndEveryPartOfItIsEmpty)
        {
            std::vector<int> items;
            const Partition partition(items.size(), 4);

            EXPECT_TRUE(partition.is_empty());
            EXPECT_EQ(partition.part_count(), std::size_t{0});
            EXPECT_THAT(partition.slice(items, 0), IsEmpty());
        }

        TEST(PartitionTest, ASliceIsTheItemsOfThePart)
        {
            std::vector<int> items{10, 11, 12, 13, 14};
            const Partition partition(items.size(), 2);

            EXPECT_THAT(partition.slice(items, 0), ElementsAre(10, 11));
            EXPECT_THAT(partition.slice(items, 1), ElementsAre(12, 13));
            EXPECT_THAT(partition.slice(items, 2), ElementsAre(14));
            EXPECT_THAT(partition.slice(items, 3), IsEmpty());

            partition.slice(items, 2).front() = 99;
            EXPECT_EQ(items[4], 99);
        }

        TEST(PartitionTest, APartitionPrintsItsTwoLengths)
        {
            std::ostringstream stream;
            stream << Partition(10, 3);

            EXPECT_EQ(absl::StrCat(Partition(10, 3)), "10 indices in parts of 3");
            EXPECT_EQ(stream.str(), "10 indices in parts of 3");
            EXPECT_EQ(std::format("{}", Partition(10, 3)), "10 indices in parts of 3");
            EXPECT_EQ(std::format("{:>26}", Partition(10, 3)), "  10 indices in parts of 3");
        }

#if EXELIX_ASSERTIONS_ON
        TEST(PartitionDeathTest, APartSizeOfZeroIsRefused)
        {
            EXPECT_DEATH(static_cast<void>(Partition(10, 0)), "called `Partition::Partition` with a part size of zero");
        }

        TEST(PartitionDeathTest, ASliceOfAColumnOfAnotherLengthIsRefused)
        {
            std::vector<int> items{1, 2, 3};
            const Partition partition(4, 2);

            EXPECT_DEATH(static_cast<void>(partition.slice(items, 0)),
                         "called `Partition::slice` with 3 items, on a partition of 4 indices");
        }
#endif

    } // namespace
} // namespace exelix
