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

#include "exelix/turns/opening.h"

namespace exelix
{
    namespace
    {

        TEST(OpeningTest, AnOpeningIsOneOfTwo)
        {
            EXPECT_NE(Opening::kStep, Opening::kExchange);
        }

        TEST(OpeningTest, AnOpeningPrintsAsItsWord)
        {
            std::ostringstream stream;
            stream << Opening::kStep << " or " << Opening::kExchange;

            EXPECT_EQ(absl::StrCat(Opening::kStep), "step");
            EXPECT_EQ(absl::StrCat(Opening::kExchange), "exchange");
            EXPECT_EQ(stream.str(), "step or exchange");
            EXPECT_EQ(std::format("{}", Opening::kExchange), "exchange");
            EXPECT_EQ(std::format("[{:>10}]", Opening::kStep), "[      step]");
        }

    } // namespace
} // namespace exelix
