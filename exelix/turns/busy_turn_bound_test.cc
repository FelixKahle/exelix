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

#include <compare>
#include <concepts>
#include <cstddef>
#include <format>
#include <functional>
#include <limits>
#include <sstream>
#include <string>
#include <type_traits>
#include <unordered_set>

#include "absl/container/flat_hash_map.h"
#include "absl/hash/hash.h"
#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "exelix/turns/busy_turn_bound.h"

namespace exelix
{
    namespace
    {

        static_assert(std::is_trivially_copyable_v<BusyTurnBound>);
        static_assert(sizeof(BusyTurnBound) == sizeof(std::size_t));
        static_assert(!std::default_initializable<BusyTurnBound>);
        static_assert(!std::convertible_to<std::size_t, BusyTurnBound>);
        static_assert(!std::constructible_from<BusyTurnBound, std::size_t>);
        static_assert(!std::convertible_to<BusyTurnBound, std::size_t>);
        static_assert(std::totally_ordered<BusyTurnBound>);

        static_assert(BusyTurnBound::of(20).count() == 20);
        static_assert(BusyTurnBound::of(0).count() == 0);
        static_assert(BusyTurnBound::of(std::numeric_limits<std::size_t>::max()).count() ==
                      std::numeric_limits<std::size_t>::max());
        static_assert(BusyTurnBound::of(3) == BusyTurnBound::of(3));
        static_assert(BusyTurnBound::of(3) != BusyTurnBound::of(4));
        static_assert(BusyTurnBound::of(3) < BusyTurnBound::of(4));
        static_assert((BusyTurnBound::of(5) <=> BusyTurnBound::of(4)) == std::strong_ordering::greater);

        TEST(BusyTurnBoundTest, ABoundIsTheNumberItWasMadeWith)
        {
            EXPECT_EQ(BusyTurnBound::of(20).count(), std::size_t{20});
            EXPECT_EQ(BusyTurnBound::of(0).count(), std::size_t{0});
        }

        TEST(BusyTurnBoundTest, ABoundPrintsWithItsNoun)
        {
            EXPECT_EQ(absl::StrCat(BusyTurnBound::of(20)), "20 busy turns");
            EXPECT_EQ(absl::StrCat(BusyTurnBound::of(1)), "1 busy turn");
            EXPECT_EQ(absl::StrCat(BusyTurnBound::of(0)), "0 busy turns");
        }

        TEST(BusyTurnBoundTest, TheFormatterAndTheStreamPrintWhatTheHookPrints)
        {
            std::ostringstream stream;
            stream << BusyTurnBound::of(3);

            EXPECT_EQ(stream.str(), "3 busy turns");
            EXPECT_EQ(std::format("{}", BusyTurnBound::of(3)), "3 busy turns");
            EXPECT_EQ(std::format("[{:>13}]", BusyTurnBound::of(1)), "[  1 busy turn]");
        }

        TEST(BusyTurnBoundTest, EqualBoundsHashAlikeAndABoundIsAKeyOfATable)
        {
            EXPECT_EQ(absl::Hash<BusyTurnBound>{}(BusyTurnBound::of(9)),
                      absl::Hash<BusyTurnBound>{}(BusyTurnBound::of(9)));
            EXPECT_EQ(std::hash<BusyTurnBound>{}(BusyTurnBound::of(9)),
                      absl::Hash<BusyTurnBound>{}(BusyTurnBound::of(9)));

            absl::flat_hash_map<BusyTurnBound, std::string> names;
            names.emplace(BusyTurnBound::of(1), "short");
            names.emplace(BusyTurnBound::of(1000), "long");
            const std::unordered_set<BusyTurnBound> seen{
                BusyTurnBound::of(1),
                BusyTurnBound::of(2),
                BusyTurnBound::of(1),
            };

            EXPECT_EQ(names.at(BusyTurnBound::of(1000)), "long");
            EXPECT_EQ(seen.size(), std::size_t{2});
        }

        TEST(BusyTurnBoundTest, TheHashOfABoundIsTheSameThroughEveryHookAndDiffersBetweenBounds)
        {
            std::unordered_set<std::size_t> hashes;
            for (std::size_t count = 0; count < 200; ++count)
            {
                const BusyTurnBound bound = BusyTurnBound::of(count);
                const std::size_t hash = absl::Hash<BusyTurnBound>{}(bound);

                EXPECT_EQ(std::hash<BusyTurnBound>{}(bound), hash) << bound;
                EXPECT_EQ(absl::Hash<BusyTurnBound>{}(BusyTurnBound::of(count)), hash) << bound;
                hashes.insert(hash);
            }

            EXPECT_EQ(hashes.size(), std::size_t{200});
        }

    } // namespace
} // namespace exelix
