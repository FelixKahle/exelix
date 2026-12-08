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
#include <span>

#include "gtest/gtest.h"

#include "exelix/parallel/execution.h"
#include "exelix/testing/executions.h"

namespace exelix::testing
{
    namespace
    {

        static_assert(!std::copy_constructible<Executions>);
        static_assert(!std::move_constructible<Executions>);

        TEST(ExecutionsTest, TheSerialExecutionComesFirstThenOnePerPoolSize)
        {
            const Executions executions;
            const std::span<const Execution> all = executions.all();

            ASSERT_EQ(all.size(), kPoolSizes.size() + 1);
            EXPECT_TRUE(all[0].is_serial());
            for (std::size_t place = 0; place < kPoolSizes.size(); ++place)
            {
                EXPECT_FALSE(all[place + 1].is_serial());
                EXPECT_EQ(all[place + 1].thread_count().count(), kPoolSizes[place]);
            }
        }

        TEST(ExecutionsTest, EveryExecutionRunsALoop)
        {
            const Executions executions;

            for (const Execution execution : executions.all())
            {
                std::array<int, 16> called{};
                execution.for_each(called, [](const std::size_t /*index*/, int& count)
                {
                    ++count;
                });

                for (const int count : called)
                {
                    EXPECT_EQ(count, 1) << execution;
                }
            }
        }

    } // namespace
} // namespace exelix::testing
