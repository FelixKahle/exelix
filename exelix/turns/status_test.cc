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

#include <cstdint>
#include <format>
#include <sstream>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "exelix/turns/status.h"
#include "exelix/turns/worker_id.h"

namespace exelix
{
    namespace
    {

        using Answering = decltype([](int&, WorkerId, std::int64_t&)
        {
            return Status::kBusy;
        });
        using ReadingItsState = decltype([](const int&, WorkerId, std::int64_t&)
        {
            return Status::kIdle;
        });
        using AnsweringNothing = decltype([](int&, WorkerId, std::int64_t&)
        {
        });
        using AnsweringANumber = decltype([](int&, WorkerId, std::int64_t&)
        {
            return 0;
        });
        using WithoutTheShared = decltype([](int&, WorkerId)
        {
            return Status::kBusy;
        });
        using OfAnotherState = decltype([](double&, WorkerId, std::int64_t&)
        {
            return Status::kBusy;
        });

        // An exchange that changes itself when called, and so cannot be called through a reference to const.
        struct CountingExchange
        {
            Status operator()(int& /*state*/, WorkerId /*worker*/, std::int64_t& /*shared*/)
            {
                ++calls;
                return Status::kBusy;
            }

            int calls = 0;
        };

        static_assert(WorkerExchange<Answering, int, std::int64_t>);
        static_assert(WorkerExchange<ReadingItsState, int, std::int64_t>);
        static_assert(!WorkerExchange<AnsweringNothing, int, std::int64_t>);
        static_assert(!WorkerExchange<AnsweringANumber, int, std::int64_t>);
        static_assert(!WorkerExchange<WithoutTheShared, int, std::int64_t>);
        static_assert(!WorkerExchange<OfAnotherState, int, std::int64_t>);
        static_assert(!WorkerExchange<CountingExchange, int, std::int64_t>);
        static_assert(!WorkerExchange<int, int, std::int64_t>);

        TEST(StatusTest, AStatusPrintsAsItsWord)
        {
            std::ostringstream stream;
            stream << Status::kBusy << " " << Status::kStop;

            EXPECT_EQ(absl::StrCat(Status::kBusy), "busy");
            EXPECT_EQ(absl::StrCat(Status::kRouse), "rouse");
            EXPECT_EQ(absl::StrCat(Status::kIdle), "idle");
            EXPECT_EQ(absl::StrCat(Status::kStop), "stop");
            EXPECT_EQ(stream.str(), "busy stop");
            EXPECT_EQ(std::format("{}", Status::kRouse), "rouse");
            EXPECT_EQ(std::format("[{:>6}]", Status::kIdle), "[  idle]");
        }

        TEST(StatusTest, AnEndPrintsAsItsWords)
        {
            std::ostringstream stream;
            stream << End::kStopped << ", " << End::kBoundPassed;

            EXPECT_EQ(absl::StrCat(End::kStopped), "stopped");
            EXPECT_EQ(absl::StrCat(End::kExhausted), "exhausted");
            EXPECT_EQ(absl::StrCat(End::kBoundPassed), "bound passed");
            EXPECT_EQ(stream.str(), "stopped, bound passed");
            EXPECT_EQ(std::format("{}", End::kExhausted), "exhausted");
            EXPECT_EQ(std::format("[{:<14}]", End::kBoundPassed), "[bound passed  ]");
        }

    } // namespace
} // namespace exelix
