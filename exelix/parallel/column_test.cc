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
#include <cstdint>
#include <functional>
#include <list>
#include <span>
#include <string>
#include <type_traits>
#include <vector>

#include "gtest/gtest.h"

#include "exelix/parallel/column.h"

namespace exelix
{
    namespace
    {

        static_assert(Column<std::vector<int>&>);
        static_assert(Column<const std::vector<int>&>);
        static_assert(Column<std::array<int, 3>&>);
        static_assert(Column<std::span<int>>);
        static_assert(Column<std::span<const int>>);
        static_assert(!Column<std::vector<int>>);
        static_assert(!Column<std::list<int>&>);
        static_assert(!Column<int>);

        static_assert(std::same_as<ColumnElement<std::vector<double>&>, double>);
        static_assert(std::same_as<ColumnElement<const std::vector<double>&>, const double>);
        static_assert(std::same_as<ColumnElement<std::span<const int>>, const int>);
        static_assert(std::same_as<ColumnSpan<std::array<int, 3>&>, std::span<int>>);
        static_assert(std::same_as<ColumnSpan<const std::vector<double>&>, std::span<const double>>);

        // A class that converts to a `Target`.
        struct Source
        {
        };

        // A class that a `Source` converts to, by a constructor that is not `explicit`.
        struct Target
        {
            // A target made from a source, implicitly, as the test of a conversion by a constructor needs.
            Target(Source /*source*/) // NOLINT(google-explicit-constructor)
            {
            }
        };

        // A number of its own kind, as an enumeration with no scope.
        enum Plain : int
        {
            kPlainOne = 1,
        };

        // A number of its own kind, as an enumeration with a scope.
        enum class Scoped : int
        {
            kOne = 1,
        };

        static_assert(!ConvertsWithoutNarrowing<double, int>);
        static_assert(!ConvertsWithoutNarrowing<std::int64_t, int>);
        static_assert(!ConvertsWithoutNarrowing<int, std::uint8_t>);
        static_assert(
            !ConvertsWithoutNarrowing<std::invoke_result_t<std::plus<>, std::uint8_t, std::uint8_t>, std::uint8_t>);
        static_assert(!ConvertsWithoutNarrowing<int, unsigned int>);
        static_assert(!ConvertsWithoutNarrowing<double, float>);
        static_assert(!ConvertsWithoutNarrowing<int, bool>);
        static_assert(!ConvertsWithoutNarrowing<int*, bool>);
        static_assert(!ConvertsWithoutNarrowing<Scoped, int>);
        static_assert(!ConvertsWithoutNarrowing<int, Plain>);
        static_assert(!ConvertsWithoutNarrowing<std::size_t, std::vector<int>>);
        static_assert(!ConvertsWithoutNarrowing<Target, Source>);
        static_assert(!ConvertsWithoutNarrowing<int, int&>);
        static_assert(!ConvertsWithoutNarrowing<std::string, int>);

        static_assert(ConvertsWithoutNarrowing<int, std::int64_t>);
        static_assert(ConvertsWithoutNarrowing<float, double>);
        static_assert(ConvertsWithoutNarrowing<std::uint8_t, int>);
        static_assert(ConvertsWithoutNarrowing<int, int>);
        static_assert(ConvertsWithoutNarrowing<const int&, int>);
        static_assert(ConvertsWithoutNarrowing<int&, const int>);
        static_assert(ConvertsWithoutNarrowing<bool, bool>);
        static_assert(ConvertsWithoutNarrowing<Plain, int>);
        static_assert(ConvertsWithoutNarrowing<std::string, std::string>);
        static_assert(ConvertsWithoutNarrowing<const char*, std::string>);
        static_assert(ConvertsWithoutNarrowing<Source, Target>);
        // A class with a constructor that takes a list is made from one of its own as a copy, not as a list of one.
        static_assert(ConvertsWithoutNarrowing<std::vector<int>, std::vector<int>>);
        static_assert(ConvertsWithoutNarrowing<const std::vector<int>&, std::vector<int>>);

        using IntWork = decltype([](std::size_t, int&)
        {
        });
        using IntAndConstDoubleWork = decltype([](std::size_t, int&, const double&)
        {
        });
        using IntPartWork = decltype([](std::size_t, std::span<int>)
        {
        });
        using IntAndConstDoublePartWork = decltype([](std::size_t, std::span<int>, std::span<const double>)
        {
        });

        // Work that keeps a count of its own, and so cannot be called by two threads at a time.
        struct CountingWork
        {
            void operator()(std::size_t /*index*/, int& /*item*/)
            {
                ++calls;
            }

            std::size_t calls = 0;
        };

        static_assert(ItemWork<IntWork, std::vector<int>&>);
        static_assert(ItemWork<IntAndConstDoubleWork, std::vector<int>&, std::vector<double>&>);
        static_assert(ItemWork<IntAndConstDoubleWork, std::span<int>, const std::array<double, 2>&>);
        static_assert(!ItemWork<IntAndConstDoubleWork, std::vector<double>&, std::vector<int>&>);
        static_assert(!ItemWork<IntAndConstDoubleWork, const std::vector<int>&, std::vector<double>&>);
        static_assert(!ItemWork<IntAndConstDoubleWork, std::vector<int>, std::vector<double>&>);
        static_assert(!ItemWork<IntAndConstDoubleWork, std::list<int>&, std::vector<double>&>);
        static_assert(!ItemWork<IntWork, std::vector<int>&, std::vector<double>&>);
        static_assert(!ItemWork<IntWork>);
        static_assert(!ItemWork<CountingWork, std::vector<int>&>);

        static_assert(PartWork<IntPartWork, std::vector<int>&>);
        static_assert(PartWork<IntAndConstDoublePartWork, std::vector<int>&, const std::vector<double>&>);
        static_assert(!PartWork<IntAndConstDoublePartWork, const std::vector<int>&, std::vector<double>&>);
        static_assert(!PartWork<IntPartWork, std::vector<int>&, std::vector<double>&>);
        static_assert(!PartWork<IntWork, std::vector<int>&>);

        static_assert(ColumnsThenItemWork<std::vector<int>&, IntWork>);
        static_assert(ColumnsThenItemWork<std::vector<int>&, std::vector<double>&, IntAndConstDoubleWork>);
        static_assert(ColumnsThenItemWork<std::vector<int>&, std::vector<double>&, const IntAndConstDoubleWork&>);
        static_assert(!ColumnsThenItemWork<IntAndConstDoubleWork, std::vector<int>&, std::vector<double>&>);
        static_assert(!ColumnsThenItemWork<std::vector<int>&>);
        static_assert(!ColumnsThenItemWork<>);
        static_assert(ColumnsThenPartWork<std::vector<int>&, const std::vector<double>&, IntAndConstDoublePartWork>);
        static_assert(!ColumnsThenPartWork<std::vector<int>&, std::vector<double>&, IntAndConstDoubleWork>);
        static_assert(!ColumnsThenPartWork<IntPartWork>);

        using ConstIntSumWork = decltype([](std::size_t, std::span<const int>)
        {
            return 1;
        });
        using IntAndConstDoubleSumWork = decltype([](std::size_t, std::span<int>, std::span<const double>)
        {
            return 1.0;
        });
        using ConstIntTextWork = decltype([](std::size_t, std::span<const int>)
        {
            return std::string("text");
        });
        using OneValueFold = decltype([](const int value)
        {
            return value;
        });

        using ConstByteSumWork = decltype([](std::size_t, std::span<const std::uint8_t>)
        {
            return std::uint8_t{1};
        });
        using ByteFold = decltype([](const std::uint8_t reduced, const std::uint8_t value)
        {
            // A sum of two bytes, cut to one byte where it passes 255, on purpose.
            return static_cast<std::uint8_t>(reduced + value);
        });

        // The work of a part that keeps a count of its own, and so cannot be called by two threads at a time.
        struct CountingSumWork
        {
            int operator()(std::size_t /*part*/, std::span<const int> /*items*/)
            {
                return static_cast<int>(++calls);
            }

            std::size_t calls = 0;
        };

        // A fold that keeps a count of its own: one thread calls it, one call after another.
        struct CountingFold
        {
            int operator()(const int reduced, const int value)
            {
                ++calls;
                return reduced + value;
            }

            std::size_t calls = 0;
        };

        static_assert(ColumnsThenPartReduction<const std::vector<int>&, int, ConstIntSumWork, std::plus<>>);
        static_assert(ColumnsThenPartReduction<std::vector<int>&, int, ConstIntSumWork, std::plus<>>);
        static_assert(ColumnsThenPartReduction<std::vector<int>&, const std::vector<double>&, double,
                                               IntAndConstDoubleSumWork, std::plus<>>);
        static_assert(ColumnsThenPartReduction<std::span<int>, std::span<const double>, const double&,
                                               const IntAndConstDoubleSumWork&, const std::plus<>&>);
        static_assert(ColumnsThenPartReduction<std::vector<int>&, std::int64_t, ConstIntSumWork, std::plus<>>);
        static_assert(ColumnsThenPartReduction<std::vector<int>&, int, ConstIntSumWork, CountingFold&>);
        static_assert(ColumnsThenPartReduction<std::vector<int>&, int, ConstIntSumWork, CountingFold>);
        static_assert(!ColumnsThenPartReduction<std::vector<int>&, int, ConstIntSumWork, const CountingFold&>);
        static_assert(!ColumnsThenPartReduction<int, ConstIntSumWork, std::plus<>>);
        static_assert(!ColumnsThenPartReduction<std::vector<int>, int, ConstIntSumWork, std::plus<>>);
        static_assert(!ColumnsThenPartReduction<std::vector<int>&, int, IntPartWork, std::plus<>>);
        static_assert(!ColumnsThenPartReduction<std::vector<int>&, int, ConstIntTextWork, std::plus<>>);
        static_assert(!ColumnsThenPartReduction<std::vector<int>&, int, CountingSumWork, std::plus<>>);
        static_assert(!ColumnsThenPartReduction<std::vector<int>&, int, ConstIntSumWork, OneValueFold>);
        static_assert(
            !ColumnsThenPartReduction<const std::vector<int>&, double, IntAndConstDoubleSumWork, std::plus<>>);
        static_assert(!ColumnsThenPartReduction<std::vector<int>&, int, ConstIntSumWork>);
        static_assert(!ColumnsThenPartReduction<>);
        // A work or a fold whose value would be cut short on its way into the value of the reduction is refused.
        static_assert(!ColumnsThenPartReduction<std::vector<int>&, const std::vector<double>&, int,
                                                IntAndConstDoubleSumWork, std::plus<>>);
        static_assert(!ColumnsThenPartReduction<const std::vector<int>&, std::uint8_t, ConstIntSumWork, std::plus<>>);
        static_assert(
            !ColumnsThenPartReduction<const std::vector<std::uint8_t>&, std::uint8_t, ConstByteSumWork, std::plus<>>);
        static_assert(
            ColumnsThenPartReduction<const std::vector<std::uint8_t>&, std::uint8_t, ConstByteSumWork, ByteFold>);

        static_assert(std::same_as<ReducedValue<std::vector<int>&, const std::int64_t&, ConstIntSumWork, std::plus<>>,
                                   std::int64_t>);
        static_assert(
            std::same_as<ReducedValue<std::vector<int>&, std::vector<int>&, double&&, ConstIntSumWork, std::plus<>>,
                         double>);

        static_assert(std::same_as<LastOf<int, double, char>, char>);
        static_assert(std::same_as<LastOf<int>, int>);

        TEST(ColumnTest, TheSpanOfAColumnLendsItsItems)
        {
            std::vector<int> items{1, 2, 3};

            const ColumnSpan<std::vector<int>&> column(items);
            column[1] = 20;

            EXPECT_EQ(column.size(), 3);
            EXPECT_EQ(items[1], 20);
        }

    } // namespace
} // namespace exelix
