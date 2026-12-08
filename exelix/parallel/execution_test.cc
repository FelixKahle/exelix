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
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <limits>
#include <list>
#include <memory>
#include <numeric>
#include <span>
#include <sstream>
#include <string>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "exelix/base/attributes.h"
#include "exelix/parallel/execution.h"
#include "exelix/parallel/partition.h"
#include "exelix/pool/thread_count.h"
#include "exelix/pool/thread_pool.h"
#include "exelix/testing/bounded_wait.h"
#include "exelix/testing/counting_new.h"
#include "exelix/testing/executions.h"
#include "exelix/testing/scramble.h"

namespace exelix
{
    namespace
    {

        using ::testing::ElementsAre;

        static_assert(std::is_trivially_copyable_v<Execution>);
        static_assert(!std::default_initializable<Execution>);
        static_assert(Execution::serial().is_serial());
        static_assert(Execution::serial() == Execution::serial());


        // Whether an execution loops over the indices with `Work`.
        template<typename Work>
        concept LoopsOverIndices =
            requires(const Execution execution, Work work) { execution.for_each_index(std::size_t{4}, work); };

        // Whether an execution loops over the items of the columns `Items` at once with `Work`.
        template<typename Work, typename... Items>
        concept LoopsOverItemsOf = requires(const Execution execution, Work work, Items... items) {
            execution.for_each(static_cast<Items>(items)..., work);
        };

        // Whether an execution loops over the items of `Items` with `Work`.
        template<typename Items, typename Work>
        concept LoopsOverItems = LoopsOverItemsOf<Work, Items>;

        // Whether an execution loops over the parts of the columns `Items` at once with `Work`.
        template<typename Work, typename... Items>
        concept LoopsOverPartsOf = requires(const Execution execution, Work work, Items... items) {
            execution.for_each_part(std::size_t{2}, static_cast<Items>(items)..., work);
        };

        // Whether an execution loops over the parts of `Items` with `Work`.
        template<typename Items, typename Work>
        concept LoopsOverParts = LoopsOverPartsOf<Work, Items>;

        // Whether an execution reduces the parts of the columns `Items` at once from `Initial` with `Work` and `Fold`.
        template<typename Initial, typename Work, typename Fold, typename... Items>
        concept ReducesPartsOf =
            requires(const Execution execution, Initial initial, Work work, Fold fold, Items... items) {
                execution.reduce_parts(std::size_t{2}, static_cast<Items>(items)..., initial, work, fold);
            };

        // Whether an execution joins sides of these types.
        template<typename... Sides>
        concept Joins = requires(const Execution execution, Sides... sides) { execution.join(sides...); };

        // Work that keeps a count of its own, and so cannot be called by two threads at a time.
        struct CountingWork
        {
            void operator()(std::size_t /*index*/)
            {
                ++calls;
            }

            std::size_t calls = 0;
        };

        using IndexWork = decltype([](std::size_t)
        {
        });
        using IntWork = decltype([](std::size_t, int&)
        {
        });
        using ConstIntWork = decltype([](std::size_t, const int&)
        {
        });
        using IntAndConstDoubleWork = decltype([](std::size_t, int&, const double&)
        {
        });
        using IntAndConstDoublePartWork = decltype([](std::size_t, std::span<int>, std::span<const double>)
        {
        });
        using IntPartWork = decltype([](std::size_t, std::span<int>)
        {
        });
        using ConstIntPartWork = decltype([](std::size_t, std::span<const int>)
        {
        });
        using Nothing = decltype([]
        {
        });
        using Number = decltype([]
        {
            return 1;
        });
        using Text = decltype([]
        {
            return std::string("text");
        });
        using Reference = decltype([]() -> const int&
        {
            static const int kNumber = 0;
            return kNumber;
        });

        static_assert(LoopsOverIndices<IndexWork>);
        static_assert(!LoopsOverIndices<CountingWork>);
        static_assert(!LoopsOverIndices<IntWork>);

        static_assert(LoopsOverItems<std::vector<int>&, IntWork>);
        static_assert(LoopsOverItems<std::vector<int>&, ConstIntWork>);
        static_assert(LoopsOverItems<const std::vector<int>&, ConstIntWork>);
        static_assert(LoopsOverItems<std::array<int, 4>&, IntWork>);
        static_assert(!LoopsOverItems<const std::vector<int>&, IntWork>);
        static_assert(!LoopsOverItems<std::vector<int>, IntWork>);
        static_assert(!LoopsOverItems<std::list<int>&, IntWork>);
        static_assert(!LoopsOverItems<std::vector<int>&, IndexWork>);

        static_assert(LoopsOverParts<std::vector<int>&, IntPartWork>);
        static_assert(LoopsOverParts<std::vector<int>&, ConstIntPartWork>);
        static_assert(LoopsOverParts<const std::vector<int>&, ConstIntPartWork>);
        static_assert(!LoopsOverParts<const std::vector<int>&, IntPartWork>);
        static_assert(!LoopsOverParts<std::vector<int>&, IntWork>);

        static_assert(LoopsOverItemsOf<IntAndConstDoubleWork, std::vector<int>&, std::vector<double>&>);
        static_assert(LoopsOverItemsOf<IntAndConstDoubleWork, std::span<int>, const std::array<double, 3>&>);
        static_assert(!LoopsOverItemsOf<IntAndConstDoubleWork, const std::vector<int>&, std::vector<double>&>);
        static_assert(!LoopsOverItemsOf<IntAndConstDoubleWork, std::vector<int>&, std::vector<double>>);
        static_assert(!LoopsOverItemsOf<IntAndConstDoubleWork, std::vector<double>&, std::vector<int>&>);
        static_assert(!LoopsOverItemsOf<IntWork, std::vector<int>&, std::vector<double>&>);
        static_assert(!LoopsOverItemsOf<IntWork>);

        static_assert(LoopsOverPartsOf<IntAndConstDoublePartWork, std::vector<int>&, const std::vector<double>&>);
        static_assert(!LoopsOverPartsOf<IntAndConstDoublePartWork, const std::vector<int>&, std::vector<double>&>);
        static_assert(!LoopsOverPartsOf<IntPartWork, std::vector<int>&, std::vector<double>&>);
        static_assert(!LoopsOverPartsOf<IntPartWork>);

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
        using ConstDoubleSumWork = decltype([](std::size_t, std::span<const double>)
        {
            return 0.4;
        });
        using ConstByteSumWork = decltype([](std::size_t, std::span<const std::uint8_t>)
        {
            return std::uint8_t{1};
        });
        using OneValueFold = decltype([](const int value)
        {
            return value;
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

        // A fold that keeps a count of its own, called by the caller of the reduction alone.
        struct CountingFold
        {
            int operator()(const int reduced, const int value)
            {
                ++calls;
                return reduced + value;
            }

            std::size_t calls = 0;
        };

        static_assert(ReducesPartsOf<int, ConstIntSumWork, std::plus<>, std::vector<int>&>);
        static_assert(ReducesPartsOf<int, ConstIntSumWork, std::plus<>, const std::vector<int>&>);
        static_assert(ReducesPartsOf<double, IntAndConstDoubleSumWork, std::plus<>, std::vector<int>&,
                                     const std::vector<double>&>);
        static_assert(ReducesPartsOf<int, ConstIntSumWork, CountingFold, std::vector<int>&>);
        static_assert(!ReducesPartsOf<int, ConstIntSumWork, std::plus<>>);
        static_assert(!ReducesPartsOf<int, ConstIntSumWork, std::plus<>, std::vector<int>>);
        static_assert(!ReducesPartsOf<int, ConstIntPartWork, std::plus<>, std::vector<int>&>);
        static_assert(!ReducesPartsOf<int, ConstIntTextWork, std::plus<>, std::vector<int>&>);
        static_assert(!ReducesPartsOf<int, CountingSumWork, std::plus<>, std::vector<int>&>);
        static_assert(!ReducesPartsOf<int, ConstIntSumWork, OneValueFold, std::vector<int>&>);
        static_assert(
            !ReducesPartsOf<double, IntAndConstDoubleSumWork, std::plus<>, std::vector<int>&, std::vector<int>&>);
        // A value of a part, or of the fold, that would be cut short on its way into the value is refused.
        static_assert(!ReducesPartsOf<int, ConstDoubleSumWork, std::plus<>, std::vector<double>&>);
        static_assert(!ReducesPartsOf<int, ConstDoubleSumWork, std::plus<>, const std::vector<double>&>);
        static_assert(!ReducesPartsOf<std::uint8_t, ConstIntSumWork, std::plus<>, std::vector<int>&>);
        static_assert(!ReducesPartsOf<std::uint8_t, ConstByteSumWork, std::plus<>, std::vector<std::uint8_t>&>);
        static_assert(ReducesPartsOf<double, ConstDoubleSumWork, std::plus<>, std::vector<double>&>);
        static_assert(ReducesPartsOf<std::int64_t, ConstIntSumWork, std::plus<>, std::vector<int>&>);
        static_assert(
            std::same_as<decltype(Execution::serial().reduce_parts(2, std::declval<std::vector<int>&>(),
                                                                   std::int64_t{0}, ConstIntSumWork{}, std::plus<>{})),
                         std::int64_t>);

        static_assert(Joins<Nothing, Nothing>);
        static_assert(Joins<Nothing, Nothing, Nothing>);
        static_assert(Joins<Number, Text>);
        static_assert(Joins<Number, Text, Number, Text>);
        static_assert(!Joins<Nothing>);
        static_assert(!Joins<Number>);
        static_assert(!Joins<>);
        static_assert(!Joins<Nothing, Number>);
        static_assert(!Joins<Number, Nothing, Number>);
        static_assert(!Joins<Number, Reference>);
        static_assert(!Joins<Number, int>);

        // A value that can be neither copied nor moved, so a join has no way to hand it back.
        struct Pinned
        {
            Pinned() = default;
            Pinned(const Pinned&) = delete;
            Pinned& operator=(const Pinned&) = delete;
            ~Pinned() = default;
        };

        using MakesAPinned = decltype([]
        {
            return Pinned();
        });

        // A side that can be called only as a temporary, while a join calls each side through a reference.
        struct CalledAsATemporary
        {
            void operator()() &&
            {
            }
        };

        static_assert(!Joins<Number, MakesAPinned>);
        static_assert(!Joins<MakesAPinned, MakesAPinned>);
        static_assert(!Joins<CalledAsATemporary, CalledAsATemporary>);
        static_assert(!Joins<Nothing, CalledAsATemporary>);
        static_assert(Joins<Number, Text, Number, Text, Number, Text, Number, Text>);
        static_assert(std::same_as<decltype(Execution::serial().join(Number{}, Text{}, Number{}, Text{}, Number{})),
                                   std::tuple<int, std::string, int, std::string, int>>);

        // How long a test waits for another thread before it fails: far above what a thread needs to arrive.
        constexpr std::chrono::milliseconds kArrivalBound(30'000);

        static_assert(std::same_as<decltype(Execution::serial().join(Number{}, Text{})), std::tuple<int, std::string>>);
        static_assert(std::is_void_v<decltype(Execution::serial().join(Nothing{}, Nothing{}))>);

        TEST(ExecutionTest, TheSerialExecutionIsSerialAndOfOneThread)
        {
            const Execution serial = Execution::serial();

            EXPECT_TRUE(serial.is_serial());
            EXPECT_EQ(serial.thread_count(), ThreadCount::one());
        }

        TEST(ExecutionTest, AnExecutionOnAPoolHasThePoolsThreads)
        {
            ThreadPool one(ThreadCount::one());
            ThreadPool four(ThreadCount::of(4));

            EXPECT_FALSE(Execution::on(one).is_serial());
            EXPECT_EQ(Execution::on(one).thread_count(), ThreadCount::one());
            EXPECT_EQ(Execution::on(four).thread_count(), ThreadCount::of(4));
        }

        TEST(ExecutionTest, TwoExecutionsAreEqualWhereTheyRunInTheSamePlace)
        {
            ThreadPool first(ThreadCount::of(2));
            ThreadPool second(ThreadCount::of(2));

            EXPECT_EQ(Execution::serial(), Execution::serial());
            EXPECT_EQ(Execution::on(first), Execution::on(first));
            EXPECT_NE(Execution::on(first), Execution::on(second));
            EXPECT_NE(Execution::on(first), Execution::serial());
        }

        TEST(ExecutionTest, AnExecutionPrintsWhereItRuns)
        {
            ThreadPool one(ThreadCount::one());
            ThreadPool eight(ThreadCount::of(8));
            std::ostringstream stream;
            stream << Execution::serial() << ", " << Execution::on(eight);

            EXPECT_EQ(absl::StrCat(Execution::serial()), "serial");
            EXPECT_EQ(absl::StrCat(Execution::on(eight)), "pool of 8 threads");
            EXPECT_EQ(absl::StrCat(Execution::on(one)), "pool of 1 thread");
            EXPECT_EQ(stream.str(), "serial, pool of 8 threads");
            EXPECT_EQ(std::format("{}", Execution::on(eight)), "pool of 8 threads");
            EXPECT_EQ(std::format("[{:<8}]", Execution::serial()), "[serial  ]");
        }

        TEST(ExecutionTest, TheLoopOverIndicesCallsEveryIndexOnce)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                for (const std::size_t count : {std::size_t{0}, std::size_t{1}, std::size_t{2}, std::size_t{777}})
                {
                    std::vector<std::uint8_t> calls(count, 0);

                    execution.for_each_index(count, [&calls](const std::size_t index)
                    {
                        ++calls[index];
                    });

                    for (const std::uint8_t called : calls)
                    {
                        EXPECT_EQ(called, 1) << execution << ", " << count << " indices";
                    }
                }
            }
        }

        TEST(ExecutionTest, TheSerialExecutionCallsTheIndicesInTheirOrder)
        {
            std::vector<std::size_t> order;

            Execution::serial().for_each_index(5, [&order](const std::size_t index)
            {
                order.push_back(index);
            });

            EXPECT_THAT(order, ElementsAre(0, 1, 2, 3, 4));
        }

        TEST(ExecutionTest, TheLoopOverItemsHandsEveryItemItsIndex)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                std::vector<std::size_t> items(300, 7);

                execution.for_each(items, [](const std::size_t index, std::size_t& item)
                {
                    item += 2 * index;
                });

                for (std::size_t index = 0; index < items.size(); ++index)
                {
                    EXPECT_EQ(items[index], 7 + 2 * index) << execution;
                }
            }
        }

        TEST(ExecutionTest, TheLoopOverItemsReadsAColumnThatIsConst)
        {
            const testing::Executions executions;
            const std::array<int, 6> items{5, 6, 7, 8, 9, 10};

            for (const Execution execution : executions.all())
            {
                std::array<int, 6> doubled{};

                execution.for_each(items, [&doubled](const std::size_t index, const int& item)
                {
                    doubled[index] = 2 * item;
                });

                EXPECT_THAT(doubled, ElementsAre(10, 12, 14, 16, 18, 20)) << execution;
            }
        }

        TEST(ExecutionTest, TheLoopOverSeveralColumnsHandsEachCallTheItemsOfOneIndex)
        {
            const testing::Executions executions;
            const std::vector<std::int64_t> xs{1, 2, 3, 4, 5, 6, 7};
            const std::array<std::int64_t, 7> ys{10, 20, 30, 40, 50, 60, 70};

            for (const Execution execution : executions.all())
            {
                std::vector<std::int64_t> sums(xs.size(), 0);
                std::vector<std::size_t> indices(xs.size(), 99);

                execution.for_each(xs, ys, sums, indices,
                                   [](const std::size_t index, const std::int64_t& x, const std::int64_t& y,
                                      std::int64_t& sum, std::size_t& seen)
                {
                    sum = 3 * x + y;
                    seen = index;
                });

                EXPECT_THAT(sums, ElementsAre(13, 26, 39, 52, 65, 78, 91)) << execution;
                EXPECT_THAT(indices, ElementsAre(0, 1, 2, 3, 4, 5, 6)) << execution;
            }
        }

        TEST(ExecutionTest, TheLoopOverThePartsOfSeveralColumnsHandsEachCallTheSamePartOfEach)
        {
            const testing::Executions executions;
            std::vector<std::int64_t> xs(10);
            std::iota(xs.begin(), xs.end(), std::int64_t{1});

            for (const Execution execution : executions.all())
            {
                std::vector<std::int64_t> doubled(xs.size(), 0);
                std::array<std::int64_t, 4> sums{};

                const std::int64_t* const first_x = xs.data();
                const std::int64_t* const first_doubled = doubled.data();
                execution.for_each_part(3, xs, doubled,
                                        [&sums, first_x, first_doubled](const std::size_t part,
                                                                        const std::span<const std::int64_t> of_xs,
                                                                        const std::span<std::int64_t> of_doubled)
                {
                    EXPECT_EQ(of_xs.size(), of_doubled.size());
                    EXPECT_EQ(of_xs.data() - first_x, of_doubled.data() - first_doubled);
                    for (std::size_t index = 0; index < of_xs.size(); ++index)
                    {
                        of_doubled[index] = 2 * of_xs[index];
                        sums[part] += of_xs[index];
                    }
                });

                EXPECT_THAT(doubled, ElementsAre(2, 4, 6, 8, 10, 12, 14, 16, 18, 20)) << execution;
                EXPECT_THAT(sums, ElementsAre(6, 15, 24, 10)) << execution;
            }
        }

        TEST(ExecutionTest, TheLoopOverPartsHandsEveryPartItsItems)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                for (const std::size_t part_size : {std::size_t{1}, std::size_t{3}, std::size_t{10}, std::size_t{64}})
                {
                    std::vector<std::size_t> items(10);
                    std::iota(items.begin(), items.end(), std::size_t{0});
                    const Partition partition(items.size(), part_size);
                    std::vector<std::size_t> first_of_part(partition.part_count(), 99);
                    std::vector<std::size_t> size_of_part(partition.part_count(), 99);

                    execution.for_each_part(
                        part_size, items,
                        [&first_of_part, &size_of_part](const std::size_t part, const std::span<std::size_t> of_part)
                    {
                        first_of_part[part] = of_part.front();
                        size_of_part[part] = of_part.size();
                        for (std::size_t& item : of_part)
                        {
                            item += 100;
                        }
                    });

                    for (std::size_t part = 0; part < partition.part_count(); ++part)
                    {
                        EXPECT_EQ(first_of_part[part], partition.indices(part).front()) << execution << partition;
                        EXPECT_EQ(size_of_part[part], partition.indices(part).size()) << execution << partition;
                    }
                    for (std::size_t index = 0; index < items.size(); ++index)
                    {
                        EXPECT_EQ(items[index], index + 100) << execution << partition;
                    }
                }
            }
        }

        TEST(ExecutionTest, ALoopOverAnEmptyColumnCallsNothing)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                std::vector<int> items;
                int calls = 0;

                execution.for_each(items, [&calls](const std::size_t /*index*/, int& /*item*/)
                {
                    ++calls;
                });
                execution.for_each_part(4, items, [&calls](const std::size_t /*part*/, const std::span<int> /*items*/)
                {
                    ++calls;
                });

                EXPECT_EQ(calls, 0) << execution;
            }
        }

        // The sum of a column of numbers that differ wildly in size, reduced part by part in the order of the parts:
        // a sum of doubles depends on its order, so it is the same on two executions only if the parts are.
        [[nodiscard]] double sum_by_parts(const Execution execution, const std::vector<double>& column)
        {
            constexpr std::size_t kPartSize = 37;
            std::vector<double> sums(Partition(column.size(), kPartSize).part_count(), 0.0);

            execution.for_each_part(kPartSize, column,
                                    [&sums](const std::size_t part, const std::span<const double> items)
            {
                sums[part] = std::accumulate(items.begin(), items.end(), 0.0);
            });

            return std::accumulate(sums.begin(), sums.end(), 0.0);
        }

        TEST(ExecutionTest, AReductionByPartsIsTheSameOnEveryExecution)
        {
            const testing::Executions executions;
            std::vector<double> column(5000);
            for (std::size_t index = 0; index < column.size(); ++index)
            {
                const std::uint64_t scrambled = testing::scramble(index);
                column[index] = static_cast<double>(scrambled % 1000) * (scrambled % 2 == 0 ? 1.0e-7 : 1.0e9);
            }
            const double serial = sum_by_parts(Execution::serial(), column);

            for (const Execution execution : executions.all())
            {
                for (int repetition = 0; repetition < 20; ++repetition)
                {
                    EXPECT_EQ(sum_by_parts(execution, column), serial) << execution;
                }
            }
        }

        // The sum `sum_by_parts` gives, by a reduction over the parts.
        [[nodiscard]] double sum_by_reduction(const Execution execution, const std::vector<double>& column)
        {
            constexpr std::size_t kPartSize = 37;

            return execution.reduce_parts(kPartSize, column, 0.0,
                                          [](const std::size_t /*part*/, const std::span<const double> items)
            {
                return std::accumulate(items.begin(), items.end(), 0.0);
            }, std::plus<>{});
        }

        TEST(ExecutionTest, AReductionOfDoublesIsTheSameOnEveryExecutionAsTheLoopWrittenByHand)
        {
            const testing::Executions executions;
            std::vector<double> column(5000);
            for (std::size_t index = 0; index < column.size(); ++index)
            {
                const std::uint64_t scrambled = testing::scramble(index);
                column[index] = static_cast<double>(scrambled % 1000) * (scrambled % 2 == 0 ? 1.0e-7 : 1.0e9);
            }
            const double serial = sum_by_reduction(Execution::serial(), column);
            const double by_hand = sum_by_parts(Execution::serial(), column);

            EXPECT_EQ(serial, by_hand);
            for (const Execution execution : executions.all())
            {
                for (int repetition = 0; repetition < 20; ++repetition)
                {
                    EXPECT_EQ(sum_by_reduction(execution, column), serial) << execution;
                }
            }
        }

        TEST(ExecutionTest, AReductionFoldsTheValuesOfThePartsInTheOrderOfTheirNumbers)
        {
            const testing::Executions executions;
            const std::vector<int> items(10, 0);

            for (const Execution execution : executions.all())
            {
                const std::string folded =
                    execution.reduce_parts(3, items, std::string("<"),
                                           [](const std::size_t part, const std::span<const int> of_part)
                {
                    return absl::StrCat(part, ":", of_part.size());
                }, [](const std::string& reduced, const std::string& value)
                {
                    return absl::StrCat(reduced, " ", value);
                });

                EXPECT_EQ(folded, "< 0:3 1:3 2:3 3:1") << execution;
            }
        }

        TEST(ExecutionTest, AReductionOverNoPartGivesItsInitialValueAndCallsNothing)
        {
            const testing::Executions executions;
            const std::vector<int> items;

            for (const Execution execution : executions.all())
            {
                std::atomic<int> work_calls = 0;
                int fold_calls = 0;

                const int reduced = execution.reduce_parts(
                    4, items, 7,
                    [&work_calls](const std::size_t /*part*/, const std::span<const int> /*of_part*/)
                {
                    ++work_calls;
                    return 1;
                }, [&fold_calls](const int folded, const int value)
                {
                    ++fold_calls;
                    return folded + value;
                });

                EXPECT_EQ(reduced, 7) << execution;
                EXPECT_EQ(work_calls.load(), 0) << execution;
                EXPECT_EQ(fold_calls, 0) << execution;
            }
        }

        TEST(ExecutionTest, AReductionStartsFromAnInitialValueThatNeedNotBeAnIdentity)
        {
            const testing::Executions executions;
            const std::vector<int> items{1, 2, 3, 4, 5};
            const auto summing = [](const std::size_t /*part*/, const std::span<const int> of_part)
            {
                return std::accumulate(of_part.begin(), of_part.end(), 0);
            };

            for (const Execution execution : executions.all())
            {
                // A product of the initial value and the parts' sums: two parts, of 1 + 2 and 3 + 4, and one of 5.
                EXPECT_EQ(execution.reduce_parts(2, items, 10, summing, std::multiplies<>{}), 10 * 3 * 7 * 5)
                    << execution;
                // One part, as long as the column, and one larger than the column: one fold of the initial value.
                EXPECT_EQ(execution.reduce_parts(5, items, 100, summing, std::plus<>{}), 115) << execution;
                EXPECT_EQ(execution.reduce_parts(64, items, 100, summing, std::minus<>{}), 85) << execution;
            }
        }

        TEST(ExecutionTest, AReductionOverManyColumnsHandsEachPartTheSamePartOfEach)
        {
            const testing::Executions executions;
            constexpr std::size_t kCount = 1000;
            std::vector<std::uint64_t> first(kCount);
            std::vector<std::uint64_t> second(kCount);
            std::array<std::uint64_t, kCount> third{};
            std::vector<std::uint64_t> fourth(kCount);
            std::vector<std::uint64_t> fifth(kCount);
            std::uint64_t expected = 0;
            for (std::size_t index = 0; index < kCount; ++index)
            {
                first[index] = index;
                second[index] = 2 * index;
                third[index] = 3 * index;
                fourth[index] = testing::scramble(index) % 100;
                fifth[index] = 1;
                expected += first[index] * second[index] + third[index] * fourth[index] + fifth[index];
            }

            for (const Execution execution : executions.all())
            {
                const std::uint64_t reduced = execution.reduce_parts(
                    33, first, second, std::span<const std::uint64_t>(third), fourth, fifth, std::uint64_t{0},
                    [](const std::size_t /*part*/, const std::span<const std::uint64_t> xs,
                       const std::span<const std::uint64_t> ys, const std::span<const std::uint64_t> zs,
                       const std::span<const std::uint64_t> ws, const std::span<const std::uint64_t> ones)
                {
                    std::uint64_t sum = 0;
                    for (std::size_t index = 0; index < xs.size(); ++index)
                    {
                        sum += xs[index] * ys[index] + zs[index] * ws[index] + ones[index];
                    }
                    return sum;
                },
                    std::plus<>{});

                EXPECT_EQ(reduced, expected) << execution;
            }
        }

        TEST(ExecutionTest, AFoldMayKeepStateOfItsOwnAndIsCalledOncePerPart)
        {
            const testing::Executions executions;
            const std::vector<int> items(10, 1);

            for (const Execution execution : executions.all())
            {
                // The reduction calls the fold through a reference to this object, which changes it.
                CountingFold fold; // NOLINT(misc-const-correctness)

                const int reduced = execution.reduce_parts(3, items, 0, ConstIntSumWork{}, fold);

                EXPECT_EQ(reduced, 4) << execution;
                EXPECT_EQ(fold.calls, std::size_t{4}) << execution;
            }
        }

        TEST(ExecutionTest, AReductionInsideAPieceOfAnotherLoopRunsOnTheSameExecution)
        {
            const testing::Executions executions;
            constexpr std::size_t kRows = 6;
            constexpr std::size_t kColumns = 500;
            std::vector<std::uint64_t> cells(kRows * kColumns);
            for (std::size_t index = 0; index < cells.size(); ++index)
            {
                cells[index] = testing::scramble(index) % 1000;
            }

            for (const Execution execution : executions.all())
            {
                std::vector<std::uint64_t> row_sums(kRows, 0);

                execution.for_each(row_sums, [execution, &cells](const std::size_t row, std::uint64_t& row_sum)
                {
                    const std::span<const std::uint64_t> of_row =
                        std::span<const std::uint64_t>(cells).subspan(row * kColumns, kColumns);
                    row_sum = execution.reduce_parts(
                        16, of_row, std::uint64_t{0},
                        [](const std::size_t /*part*/, const std::span<const std::uint64_t> of_part)
                    {
                        return std::accumulate(of_part.begin(), of_part.end(), std::uint64_t{0});
                    }, std::plus<>{});
                });

                for (std::size_t row = 0; row < kRows; ++row)
                {
                    const std::span<const std::uint64_t> of_row =
                        std::span<const std::uint64_t>(cells).subspan(row * kColumns, kColumns);
                    EXPECT_EQ(row_sums[row], std::accumulate(of_row.begin(), of_row.end(), std::uint64_t{0}))
                        << execution << ", row " << row;
                }
            }
        }

        TEST(ExecutionTest, AJoinCallsEverySideOnce)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                std::array<int, 3> calls{};

                execution.join(
                    [&calls]
                {
                    ++calls[0];
                }, [&calls]
                {
                    ++calls[1];
                });
                execution.join(
                    [&calls]
                {
                    ++calls[0];
                },
                    [&calls]
                {
                    ++calls[1];
                }, [&calls]
                {
                    ++calls[2];
                });

                EXPECT_THAT(calls, ElementsAre(2, 2, 1)) << execution;
            }
        }

        TEST(ExecutionTest, TheSerialExecutionCallsTheSidesOfAJoinInTheirOrder)
        {
            std::vector<int> order;

            Execution::serial().join(
                [&order]
            {
                order.push_back(1);
            },
                [&order]
            {
                order.push_back(2);
            }, [&order]
            {
                order.push_back(3);
            });

            EXPECT_THAT(order, ElementsAre(1, 2, 3));
        }

        TEST(ExecutionTest, AJoinReturnsWhatEverySideReturnedInTheOrderOfTheSides)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const auto [number, text] = execution.join(
                    []
                {
                    return 42;
                }, []
                {
                    return std::string("joined");
                });
                const auto [first, second, third] = execution.join(
                    []
                {
                    return std::size_t{1};
                },
                    []
                {
                    return 2.5;
                }, []
                {
                    return 'c';
                });

                EXPECT_EQ(number, 42) << execution;
                EXPECT_EQ(text, "joined") << execution;
                EXPECT_EQ(first, std::size_t{1}) << execution;
                EXPECT_EQ(second, 2.5) << execution;
                EXPECT_EQ(third, 'c') << execution;
            }
        }

        TEST(ExecutionTest, AJoinReturnsValuesThatAreOnlyMoved)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                const auto [left, right] = execution.join(
                    []
                {
                    return std::make_unique<int>(3);
                }, []
                {
                    return std::make_unique<int>(4);
                });

                EXPECT_EQ(*left + *right, 7) << execution;
            }
        }

        TEST(ExecutionTest, ASideOfAJoinMayKeepStateOfItsOwn)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                int kept = 0;
                auto counting = [calls = 0, &kept]() mutable
                {
                    ++calls;
                    kept = calls;
                };

                execution.join(counting, []
                {
                });

                EXPECT_EQ(kept, 1) << execution;
            }
        }

        // The sum of `items` by halving: each half is one side of a join, down to runs of eight.
        [[nodiscard]] std::uint64_t sum_by_halving(const Execution execution,
                                                   const std::span<const std::uint64_t> items)
        {
            if (items.size() <= 8)
            {
                return std::accumulate(items.begin(), items.end(), std::uint64_t{0});
            }

            const std::span<const std::uint64_t> low = items.first(items.size() / 2);
            const std::span<const std::uint64_t> high = items.subspan(items.size() / 2);
            const auto [low_sum, high_sum] = execution.join(
                [execution, low]
            {
                return sum_by_halving(execution, low);
            }, [execution, high]
            {
                return sum_by_halving(execution, high);
            });
            return low_sum + high_sum;
        }

        TEST(ExecutionTest, AJoinInsideAJoinRunsOnTheSameExecution)
        {
            const testing::Executions executions;
            std::vector<std::uint64_t> items(4000);
            for (std::size_t index = 0; index < items.size(); ++index)
            {
                items[index] = testing::scramble(index) % 1000;
            }
            const std::uint64_t expected = std::accumulate(items.begin(), items.end(), std::uint64_t{0});

            for (const Execution execution : executions.all())
            {
                EXPECT_EQ(sum_by_halving(execution, items), expected) << execution;
            }
        }

        TEST(ExecutionTest, ALoopInsideALoopRunsOnTheSameExecution)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                std::vector<std::vector<std::size_t>> rows(9, std::vector<std::size_t>(50, 0));

                execution.for_each(rows, [execution](const std::size_t row, std::vector<std::size_t>& items)
                {
                    execution.for_each(items, [row](const std::size_t column, std::size_t& item)
                    {
                        item = row * 1000 + column;
                    });
                });

                for (std::size_t row = 0; row < rows.size(); ++row)
                {
                    for (std::size_t column = 0; column < rows[row].size(); ++column)
                    {
                        EXPECT_EQ(rows[row][column], row * 1000 + column) << execution;
                    }
                }
            }
        }

        TEST(ExecutionTest, TheSerialExecutionCallsTheItemsAndThePartsInTheirOrder)
        {
            std::vector<int> items(7, 0);
            std::vector<std::size_t> item_order;
            std::vector<std::size_t> part_order;

            Execution::serial().for_each(items, [&item_order](const std::size_t index, int& /*item*/)
            {
                item_order.push_back(index);
            });
            Execution::serial().for_each_part(3, items,
                                              [&part_order](const std::size_t part, const std::span<int> /*of_part*/)
            {
                part_order.push_back(part);
            });

            EXPECT_THAT(item_order, ElementsAre(0, 1, 2, 3, 4, 5, 6));
            EXPECT_THAT(part_order, ElementsAre(0, 1, 2));
        }

        TEST(ExecutionTest, TheLoopsHandOutTheItemsOfTheColumnsThemselvesAndCopyNone)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                std::vector<int> xs(50, 0);
                const std::array<double, 50> ys{};
                std::vector<std::uint8_t> items_are_own(xs.size(), 0);
                std::vector<std::uint8_t> parts_are_own(Partition(xs.size(), 8).part_count(), 0);

                execution.for_each(xs, ys, [&xs, &ys, &items_are_own](const std::size_t index, int& x, const double& y)
                {
                    items_are_own[index] =
                        std::addressof(x) == std::addressof(xs[index]) && std::addressof(y) == std::addressof(ys[index])
                        ? 1
                        : 0;
                });
                execution.for_each_part(8, xs, ys,
                                        [&xs, &ys, &parts_are_own](const std::size_t part, const std::span<int> of_xs,
                                                                   const std::span<const double> of_ys)
                {
                    const std::size_t first = Partition(xs.size(), 8).indices(part).front();
                    parts_are_own[part] =
                        of_xs.data() == xs.data() + first && of_ys.data() == ys.data() + first ? 1 : 0;
                });

                EXPECT_THAT(items_are_own, ::testing::Each(1)) << execution;
                EXPECT_THAT(parts_are_own, ::testing::Each(1)) << execution;
            }
        }

        TEST(ExecutionTest, ALoopOverAColumnOfOneItemCallsItsWorkOnce)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                std::array<int, 1> items{5};
                int item_calls = 0;
                int part_calls = 0;

                execution.for_each(items, [&item_calls](const std::size_t index, int& item)
                {
                    EXPECT_EQ(index, std::size_t{0});
                    item += 1;
                    ++item_calls;
                });
                for (const std::size_t part_size : {std::size_t{1}, std::size_t{5}})
                {
                    execution.for_each_part(part_size, items,
                                            [&part_calls](const std::size_t part, const std::span<int> of_part)
                    {
                        EXPECT_EQ(part, std::size_t{0});
                        EXPECT_EQ(of_part.size(), std::size_t{1});
                        of_part.front() += 10;
                        ++part_calls;
                    });
                }

                EXPECT_EQ(item_calls, 1) << execution;
                EXPECT_EQ(part_calls, 2) << execution;
                EXPECT_EQ(items.front(), 26) << execution;
            }
        }

        TEST(ExecutionTest, OnAPoolOfTwoThreadsOrMoreTheSidesOfAJoinRunAtTheSameTime)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                if (execution.thread_count().count() < 2)
                {
                    continue;
                }
                std::atomic<std::size_t> arrived = 0;
                std::atomic<std::size_t> met = 0;
                // Each side waits until both are under way, which only holds where two threads call them at once;
                // the one object is both sides, so it is called by two threads at a time.
                const auto side = [&arrived, &met]
                {
                    ++arrived;
                    if (testing::wait_until([&arrived]
                    {
                        return arrived.load() == 2;
                    }, kArrivalBound))
                    {
                        ++met;
                    }
                };

                execution.join(side, side);

                EXPECT_EQ(met.load(), std::size_t{2}) << execution;
            }
        }

        // A value of a side of a join that has no default and is only moved.
        struct Tagged
        {
            explicit Tagged(const int number)
                : tag(std::make_unique<int>(number))
            {
            }

            std::unique_ptr<int> tag;
        };

        static_assert(!std::default_initializable<Tagged>);
        static_assert(!std::copy_constructible<Tagged>);
        static_assert(std::movable<Tagged>);

        TEST(ExecutionTest, AJoinOfManySidesReturnsValuesWithNoDefaultInTheOrderOfTheSides)
        {
            const testing::Executions executions;
            const auto tagging = [](const int number)
            {
                return [number]
                {
                    return Tagged(number);
                };
            };

            for (const Execution execution : executions.all())
            {
                const auto [first, second, third, fourth, fifth, sixth, seventh, eighth] = execution.join(
                    tagging(0), tagging(1), tagging(2), tagging(3), tagging(4), tagging(5), tagging(6), tagging(7));

                EXPECT_EQ(*first.tag, 0) << execution;
                EXPECT_EQ(*second.tag, 1) << execution;
                EXPECT_EQ(*third.tag, 2) << execution;
                EXPECT_EQ(*fourth.tag, 3) << execution;
                EXPECT_EQ(*fifth.tag, 4) << execution;
                EXPECT_EQ(*sixth.tag, 5) << execution;
                EXPECT_EQ(*seventh.tag, 6) << execution;
                EXPECT_EQ(*eighth.tag, 7) << execution;
            }
        }

        TEST(ExecutionTest, AReductionFoldsValuesWithNoDefaultThatAreOnlyMoved)
        {
            const testing::Executions executions;
            const std::vector<int> items(7, 0);

            for (const Execution execution : executions.all())
            {
                const Tagged reduced =
                    execution.reduce_parts(2, items, Tagged(1),
                                           [](const std::size_t part, const std::span<const int> /*of_part*/)
                {
                    return Tagged(static_cast<int>(part));
                }, [](Tagged folded, Tagged value)
                {
                    return Tagged(*folded.tag * 10 + *value.tag);
                });

                // The parts 0 to 3, each a digit behind the initial 1.
                EXPECT_EQ(*reduced.tag, 10123) << execution;
            }
        }

        TEST(ExecutionTest, LoopsAndJoinsNestThreeLevelsDeep)
        {
            const testing::Executions executions;
            constexpr std::size_t kPartSize = 64;
            constexpr std::size_t kHalf = kPartSize / 2;

            for (const Execution execution : executions.all())
            {
                std::vector<std::size_t> items(5 * kPartSize, 0);

                // A loop over parts, a join of the two halves of each part, and a loop over the items of each half.
                execution.for_each_part(kPartSize, items,
                                        [execution](const std::size_t part, const std::span<std::size_t> of_part)
                {
                    const std::span<std::size_t> low = of_part.first(kHalf);
                    const std::span<std::size_t> high = of_part.subspan(kHalf);
                    execution.join(
                        [execution, low, part]
                    {
                        execution.for_each(low, [part](const std::size_t index, std::size_t& item)
                        {
                            item = part * 1000 + index;
                        });
                    }, [execution, high, part]
                    {
                        execution.for_each(high, [part](const std::size_t index, std::size_t& item)
                        {
                            item = part * 1000 + kHalf + index;
                        });
                    });
                });

                for (std::size_t index = 0; index < items.size(); ++index)
                {
                    EXPECT_EQ(items[index], (index / kPartSize) * 1000 + index % kPartSize) << execution;
                }
            }
        }

        TEST(ExecutionTest, SeveralThreadsLoopAndJoinOnOneExecutionAtATime)
        {
            ThreadPool pool(ThreadCount::of(4));
            const Execution execution = Execution::on(pool);
            std::vector<std::uint64_t> items(3000);
            for (std::size_t index = 0; index < items.size(); ++index)
            {
                items[index] = testing::scramble(index) % 1000;
            }
            const std::uint64_t expected = std::accumulate(items.begin(), items.end(), std::uint64_t{0});
            constexpr std::size_t kCallers = 5;
            std::array<std::vector<std::uint64_t>, kCallers> sums;

            {
                std::vector<std::jthread> callers;
                callers.reserve(kCallers);
                for (std::size_t caller = 0; caller < kCallers; ++caller)
                {
                    callers.emplace_back([execution, &items, &of_caller = sums[caller]]
                    {
                        for (int repetition = 0; repetition < 10; ++repetition)
                        {
                            of_caller.push_back(sum_by_halving(execution, items));
                        }
                    });
                }
            }

            for (const std::vector<std::uint64_t>& of_caller : sums)
            {
                EXPECT_THAT(of_caller, ::testing::Each(expected));
                EXPECT_EQ(of_caller.size(), std::size_t{10});
            }
        }

        TEST(ExecutionTest, SeveralThreadsReduceOnOnePoolAtTheSameTime)
        {
            ThreadPool pool(ThreadCount::of(4));
            const Execution execution = Execution::on(pool);
            std::vector<std::uint64_t> items(3000);
            for (std::size_t index = 0; index < items.size(); ++index)
            {
                items[index] = testing::scramble(index) % 1000;
            }
            const std::uint64_t expected = std::accumulate(items.begin(), items.end(), std::uint64_t{0});
            constexpr std::size_t kCallers = 5;
            std::array<std::vector<std::uint64_t>, kCallers> sums;
            std::atomic<std::size_t> arrived = 0;
            std::atomic<std::size_t> met = 0;

            {
                std::vector<std::jthread> callers;
                callers.reserve(kCallers);
                for (std::size_t caller = 0; caller < kCallers; ++caller)
                {
                    callers.emplace_back([execution, &items, &arrived, &met, &of_caller = sums[caller]]
                    {
                        // Every caller waits until all have arrived, so that their reductions overlap.
                        ++arrived;
                        if (testing::wait_until([&arrived]
                        {
                            return arrived.load() == kCallers;
                        }, kArrivalBound))
                        {
                            ++met;
                        }
                        for (int repetition = 0; repetition < 10; ++repetition)
                        {
                            of_caller.push_back(execution.reduce_parts(
                                64, items, std::uint64_t{0},
                                [](const std::size_t /*part*/, const std::span<const std::uint64_t> of_part)
                            {
                                return std::accumulate(of_part.begin(), of_part.end(), std::uint64_t{0});
                            }, std::plus<>{}));
                        }
                    });
                }
            }

            EXPECT_EQ(met.load(), kCallers);
            for (const std::vector<std::uint64_t>& of_caller : sums)
            {
                EXPECT_THAT(of_caller, ::testing::Each(expected));
                EXPECT_EQ(of_caller.size(), std::size_t{10});
            }
        }

        TEST(ExecutionTest, AReductionTakesOneBlockForFewPartsAndForMany)
        {
            const testing::Executions executions;
            const std::vector<std::uint64_t> column(4096, 1);
            const auto summing = [](const std::size_t /*part*/, const std::span<const std::uint64_t> of_part)
            {
                return std::accumulate(of_part.begin(), of_part.end(), std::uint64_t{0});
            };

            for (const Execution execution : executions.all())
            {
                // The first loop lets every thread of a pool wait under its lock once.
                execution.for_each_part(16, column,
                                        [](const std::size_t /*part*/, const std::span<const std::uint64_t> /*of_part*/)
                {
                });

                for (const std::size_t part_size :
                     {std::size_t{4096}, std::size_t{1024}, std::size_t{16}, std::size_t{1}})
                {
                    const testing::Allocations before = testing::allocations_on_this_thread();
                    const std::uint64_t reduced =
                        execution.reduce_parts(part_size, column, std::uint64_t{0}, summing, std::plus<>{});
                    const testing::Allocations after = testing::allocations_on_this_thread();

                    EXPECT_EQ(reduced, std::uint64_t{4096}) << execution << ", parts of " << part_size;
                    EXPECT_EQ((after - before).blocks, std::size_t{1}) << execution << ", parts of " << part_size;
                }

                // A column of no item has no part, and its reduction takes no slot.
                const std::vector<std::uint64_t> empty;
                const testing::Allocations before = testing::allocations_on_this_thread();
                const std::uint64_t reduced =
                    execution.reduce_parts(16, empty, std::uint64_t{7}, summing, std::plus<>{});
                const testing::Allocations after = testing::allocations_on_this_thread();

                EXPECT_EQ(reduced, std::uint64_t{7}) << execution;
                EXPECT_EQ((after - before).blocks, std::size_t{0}) << execution;
            }
        }

        TEST(ExecutionTest, ALoopAllocatesNothingOnItsCaller)
        {
            const testing::Executions executions;

            for (const Execution execution : executions.all())
            {
                std::vector<std::uint64_t> column(512, 1);
                std::uint64_t joined = 0;
                const auto work = [&execution, &column, &joined]
                {
                    execution.for_each(column, [](const std::size_t index, std::uint64_t& item)
                    {
                        item += index;
                    });
                    execution.for_each_part(16, column, [](const std::size_t part, const std::span<std::uint64_t> items)
                    {
                        items.front() += part;
                    });
                    const auto [low, high] = execution.join(
                        [&column]
                    {
                        return column.front();
                    }, [&column]
                    {
                        return column.back();
                    });
                    joined += low + high;
                };
                // The first pass lets every thread of a pool wait under its lock once.
                work();

                const testing::Allocations before = testing::allocations_on_this_thread();
                for (int pass = 0; pass < 20; ++pass)
                {
                    work();
                }
                const testing::Allocations after = testing::allocations_on_this_thread();

                EXPECT_EQ(after - before, testing::Allocations{}) << execution;
                EXPECT_GT(joined, std::uint64_t{0});
            }
        }

        // Reads the count of allocations of the thread of a piece into `reading`, around the piece's own work,
        // and answers what the work answered.
        template<typename Work>
            requires(std::invocable<const Work&> && std::same_as<std::invoke_result_t<const Work&>, std::uint64_t>)
        std::uint64_t read_around(testing::PieceReading& reading, const Work& work)
        {
            reading.thread = std::this_thread::get_id();
            reading.at_start = testing::allocations_on_this_thread();
            const std::uint64_t value = work();
            reading.at_end = testing::allocations_on_this_thread();
            return value;
        }

        TEST(ExecutionTest, TheLoopsOverItemsAndPartsAllocateNothingOnTheThreadsTheyRunOn)
        {
            const testing::Executions executions;
            constexpr std::size_t kItems = 256;
            constexpr std::size_t kPartSize = 4;
            constexpr std::size_t kParts = kItems / kPartSize;
            constexpr std::size_t kPasses = 20;

            for (const Execution execution : executions.all())
            {
                std::vector<std::uint64_t> column(kItems, 1);
                // One place per piece of every pass of the two loops: the items, then the parts.
                std::vector<testing::PieceReading> readings(kPasses * (kItems + kParts));
                const std::span<testing::PieceReading> places(readings);
                // The first pass lets every thread of a pool wait under its lock once.
                execution.for_each(column, [](const std::size_t /*index*/, std::uint64_t& /*item*/)
                {
                });

                for (std::size_t pass = 0; pass < kPasses; ++pass)
                {
                    const std::size_t first = pass * (kItems + kParts);
                    execution.for_each(column, [places, first](const std::size_t index, std::uint64_t& item)
                    {
                        item = read_around(places[first + index], [&item]
                        {
                            return item + 1;
                        });
                    });
                    execution.for_each_part(
                        kPartSize, column, [places, first](const std::size_t part, const std::span<std::uint64_t> items)
                    {
                        items.front() = read_around(places[first + kItems + part], [items]
                        {
                            return items.front() + 1;
                        });
                    });
                }

                EXPECT_TRUE(testing::is_still_on_every_thread(readings)) << execution;
                EXPECT_EQ(column.back(), std::uint64_t{1 + kPasses}) << execution;
            }
        }

        TEST(ExecutionTest, AReductionAllocatesNothingInItsLoopOnTheThreadsItRunsOn)
        {
            const testing::Executions executions;
            constexpr std::size_t kItems = 256;
            constexpr std::size_t kPartSize = 4;
            constexpr std::size_t kParts = kItems / kPartSize;
            constexpr std::size_t kPasses = 20;

            for (const Execution execution : executions.all())
            {
                const std::vector<std::uint64_t> column(kItems, 1);
                std::vector<testing::PieceReading> readings(kParts);
                const std::span<testing::PieceReading> places(readings);
                // The first pass lets every thread of a pool wait under its lock once.
                static_cast<void>(execution.reduce_parts(
                    kPartSize, column, std::uint64_t{0},
                    [](const std::size_t /*part*/, const std::span<const std::uint64_t> /*items*/)
                {
                    return std::uint64_t{0};
                }, std::plus<>{}));

                for (std::size_t pass = 0; pass < kPasses; ++pass)
                {
                    // The slots are taken on the caller before the loop, so each loop's readings are read alone.
                    const std::uint64_t reduced = execution.reduce_parts(
                        kPartSize, column, std::uint64_t{0},
                        [places](const std::size_t part, const std::span<const std::uint64_t> items)
                    {
                        return read_around(places[part], [items]
                        {
                            return std::accumulate(items.begin(), items.end(), std::uint64_t{0});
                        });
                    }, std::plus<>{});

                    EXPECT_TRUE(testing::is_still_on_every_thread(readings)) << execution << ", pass " << pass;
                    EXPECT_EQ(reduced, std::uint64_t{kItems}) << execution << ", pass " << pass;
                }
            }
        }

#if EXELIX_ASSERTIONS_ON
        TEST(ExecutionDeathTest, ALoopOverIndicesOfSoManyPiecesThatAPoolsCounterCouldWrapIsRefused)
        {
            ThreadPool pool(ThreadCount::of(2));
            constexpr std::size_t kCount = std::numeric_limits<std::size_t>::max();

            // The count stands in the message as its digits: GoogleTest's own expressions, which it uses where the
            // system has none, know no class of characters.
            EXPECT_DEATH(
                Execution::on(pool).for_each_index(kCount,
                                                   [](const std::size_t /*index*/)
            {
            }),
                absl::StrCat("called `Execution::for_each_index` with ", kCount, " pieces, on a pool of 2 threads"));
        }

        TEST(ExecutionDeathTest, ALoopOverPartsOfNoSizeIsRefused)
        {
            std::vector<int> items(4, 0);

            EXPECT_DEATH(Execution::serial().for_each_part(0, items,
                                                           [](std::size_t, std::span<int>)
            {
            }),
                         "called `Execution::for_each_part` with a part size of zero");
        }

        TEST(ExecutionDeathTest, ALoopOverColumnsOfDifferentSizesIsRefused)
        {
            std::vector<int> xs(4, 0);
            std::vector<int> ys(3, 0);

            EXPECT_DEATH(Execution::serial().for_each(xs, ys,
                                                      [](std::size_t, int&, int&)
            {
            }),
                         "called `Execution::for_each` with columns of 4, 3 items");
        }

        TEST(ExecutionDeathTest, ALoopOverThePartsOfColumnsOfDifferentSizesIsRefused)
        {
            std::vector<int> xs(4, 0);
            std::vector<int> ys(5, 0);

            EXPECT_DEATH(Execution::serial().for_each_part(2, xs, ys,
                                                           [](std::size_t, std::span<int>, std::span<int>)
            {
            }),
                         "called `Execution::for_each_part` with columns of 4, 5 items");
        }

        TEST(ExecutionDeathTest, AReductionOverPartsOfNoSizeIsRefused)
        {
            const std::vector<int> items(4, 0);

            EXPECT_DEATH(
                static_cast<void>(Execution::serial().reduce_parts(0, items, 0, ConstIntSumWork{}, std::plus<>{})),
                "called `Execution::reduce_parts` with a part size of zero");
        }

        TEST(ExecutionDeathTest, AReductionOverThePartsOfColumnsOfDifferentSizesIsRefused)
        {
            const std::vector<int> xs(4, 0);
            const std::vector<double> ys(6, 0.0);
            const auto part_work = [](const std::size_t /*part*/, const std::span<const int> /*of_xs*/,
                                      const std::span<const double> /*of_ys*/)
            {
                return 1.0;
            };

            EXPECT_DEATH(static_cast<void>(Execution::serial().reduce_parts(2, xs, ys, 0.0, part_work, std::plus<>{})),
                         "called `Execution::reduce_parts` with columns of 4, 6 items");
        }
#endif

    } // namespace
} // namespace exelix
