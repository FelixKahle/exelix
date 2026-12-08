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
#include <sstream>
#include <string>
#include <unordered_set>

#include "absl/container/flat_hash_map.h"
#include "absl/hash/hash.h"
#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "exelix/turns/worker_id.h"

namespace exelix
{
    namespace
    {

        static_assert(!std::default_initializable<WorkerId>);
        static_assert(std::totally_ordered<WorkerId>);
        static_assert(WorkerId{3}.value() == 3);
        static_assert(WorkerId{3} == WorkerId{3});
        static_assert(WorkerId{3} != WorkerId{4});
        static_assert(WorkerId{3} < WorkerId{4});
        static_assert((WorkerId{5} <=> WorkerId{4}) == std::strong_ordering::greater);

        TEST(WorkerIdTest, AnIdHoldsTheNumberItWasMadeWith)
        {
            EXPECT_EQ(WorkerId{0}.value(), std::size_t{0});
            EXPECT_EQ(WorkerId{17}.value(), std::size_t{17});
        }

        TEST(WorkerIdTest, AnIdPrintsAsTheWorkerOfItsNumber)
        {
            std::ostringstream stream;
            stream << WorkerId{3};

            EXPECT_EQ(absl::StrCat(WorkerId{3}), "worker 3");
            EXPECT_EQ(stream.str(), "worker 3");
            EXPECT_EQ(std::format("{}", WorkerId{3}), "worker 3");
            EXPECT_EQ(std::format("[{:>10}]", WorkerId{3}), "[  worker 3]");
        }

        TEST(WorkerIdTest, EqualIdsHashAlikeAndAnIdIsAKeyOfATable)
        {
            EXPECT_EQ(absl::Hash<WorkerId>{}(WorkerId{9}), absl::Hash<WorkerId>{}(WorkerId{9}));
            EXPECT_EQ(std::hash<WorkerId>{}(WorkerId{9}), absl::Hash<WorkerId>{}(WorkerId{9}));

            absl::flat_hash_map<WorkerId, std::string> names;
            names.emplace(WorkerId{1}, "first");
            names.emplace(WorkerId{2}, "second");
            const std::unordered_set<WorkerId> seen{WorkerId{1}, WorkerId{2}, WorkerId{1}};

            EXPECT_EQ(names.at(WorkerId{2}), "second");
            EXPECT_EQ(seen.size(), std::size_t{2});
        }

        TEST(WorkerIdTest, TheHashOfAnIdIsTheSameThroughEveryHookAndDiffersBetweenIds)
        {
            std::unordered_set<std::size_t> hashes;
            for (std::size_t value = 0; value < 200; ++value)
            {
                const WorkerId worker{value};
                const std::size_t hash = absl::Hash<WorkerId>{}(worker);

                EXPECT_EQ(std::hash<WorkerId>{}(worker), hash) << worker;
                EXPECT_EQ(absl::Hash<WorkerId>{}(WorkerId{value}), hash) << worker;
                hashes.insert(hash);
            }

            EXPECT_EQ(hashes.size(), std::size_t{200});
        }

    } // namespace
} // namespace exelix
