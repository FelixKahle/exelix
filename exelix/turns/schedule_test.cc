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

#include <format>
#include <sstream>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "exelix/turns/schedule.h"

namespace exelix
{
    namespace
    {

        TEST(ScheduleTest, AScheduleIsOneOfTwo)
        {
            EXPECT_NE(Schedule::kDeterministic, Schedule::kOpportunistic);
        }

        TEST(ScheduleTest, ASchedulePrintsAsItsWord)
        {
            std::ostringstream stream;
            stream << Schedule::kDeterministic << " or " << Schedule::kOpportunistic;

            EXPECT_EQ(absl::StrCat(Schedule::kDeterministic), "deterministic");
            EXPECT_EQ(absl::StrCat(Schedule::kOpportunistic), "opportunistic");
            EXPECT_EQ(stream.str(), "deterministic or opportunistic");
            EXPECT_EQ(std::format("{}", Schedule::kOpportunistic), "opportunistic");
            EXPECT_EQ(std::format("[{:>15}]", Schedule::kDeterministic), "[  deterministic]");
        }

    } // namespace
} // namespace exelix
