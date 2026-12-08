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
#include <limits>
#include <memory>
#include <mutex>
#include <set>
#include <span>
#include <thread>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "exelix/base/attributes.h"
#include "exelix/pool/thread_count.h"
#include "exelix/pool/thread_pool.h"
#include "exelix/testing/bounded_wait.h"
#include "exelix/testing/counting_new.h"

namespace exelix
{
    namespace
    {

        static_assert(!std::copy_constructible<ThreadPool>);
        static_assert(!std::move_constructible<ThreadPool>);
        static_assert(!std::assignable_from<ThreadPool&, ThreadPool>);
        static_assert(!std::convertible_to<ThreadCount, ThreadPool>);

        // The numbers of threads the tests of every pool run with.
        constexpr std::array<std::size_t, 4> kThreadCounts{1, 2, 3, 8};

        // How long a test waits for another thread before it fails: far above what a thread needs to arrive.
        constexpr std::chrono::milliseconds kArrivalBound(30'000);

        TEST(ThreadPoolTest, APoolHasTheThreadsItWasMadeWith)
        {
            for (const std::size_t threads : kThreadCounts)
            {
                const ThreadPool pool(ThreadCount::of(threads));

                EXPECT_EQ(pool.thread_count(), ThreadCount::of(threads));
            }
        }

        TEST(ThreadPoolTest, EveryPieceOfALoopIsCalledOnce)
        {
            for (const std::size_t threads : kThreadCounts)
            {
                ThreadPool pool(ThreadCount::of(threads));
                for (const std::size_t count : {std::size_t{0}, std::size_t{1}, std::size_t{2}, std::size_t{1000}})
                {
                    std::vector<std::uint8_t> calls(count, 0);

                    pool.run_pieces(count, [&calls](const std::size_t index)
                    {
                        ++calls[index];
                    });

                    for (const std::uint8_t called : calls)
                    {
                        EXPECT_EQ(called, 1) << threads << " threads, " << count << " pieces";
                    }
                }
            }
        }

        TEST(ThreadPoolTest, APoolOfOneThreadRunsEveryPieceOnItsCaller)
        {
            ThreadPool pool(ThreadCount::one());
            std::vector<std::thread::id> ran_on(64);

            pool.run_pieces(ran_on.size(), [&ran_on](const std::size_t index)
            {
                ran_on[index] = std::this_thread::get_id();
            });

            for (const std::thread::id thread : ran_on)
            {
                EXPECT_EQ(thread, std::this_thread::get_id());
            }
        }

        TEST(ThreadPoolTest, ALoopOfOnePieceRunsOnItsCaller)
        {
            ThreadPool pool(ThreadCount::of(8));
            std::thread::id ran_on;

            pool.run_pieces(1, [&ran_on](const std::size_t /*index*/)
            {
                ran_on = std::this_thread::get_id();
            });

            EXPECT_EQ(ran_on, std::this_thread::get_id());
        }

        TEST(ThreadPoolTest, ALoopRunsOnNoMoreThreadsThanThePoolHas)
        {
            for (const std::size_t threads : kThreadCounts)
            {
                ThreadPool pool(ThreadCount::of(threads));
                std::mutex mutex;
                std::set<std::thread::id> ran_on;

                pool.run_pieces(2000, [&mutex, &ran_on](const std::size_t /*index*/)
                {
                    const std::scoped_lock lock(mutex);
                    ran_on.insert(std::this_thread::get_id());
                });

                EXPECT_GE(ran_on.size(), std::size_t{1});
                EXPECT_LE(ran_on.size(), threads);
            }
        }

        TEST(ThreadPoolTest, TheThreadsOfAPoolTakePiecesBesideTheCaller)
        {
            for (const std::size_t threads : {std::size_t{2}, std::size_t{3}, std::size_t{8}})
            {
                ThreadPool pool(ThreadCount::of(threads));
                std::atomic<std::size_t> arrived = 0;
                std::atomic<std::size_t> met = 0;

                // Each piece waits until every thread of the pool is inside a piece, which only holds where every
                // thread took one: a pool that left the loop to its caller would let every wait run to its bound.
                pool.run_pieces(threads, [threads, &arrived, &met](const std::size_t /*index*/)
                {
                    ++arrived;
                    if (testing::wait_until([threads, &arrived]
                    {
                        return arrived.load() == threads;
                    }, kArrivalBound))
                    {
                        ++met;
                    }
                });

                EXPECT_EQ(met.load(), threads) << threads << " threads";
            }
        }

        TEST(ThreadPoolTest, APieceMayRunALoopOfThePoolItRunsOn)
        {
            for (const std::size_t threads : kThreadCounts)
            {
                ThreadPool pool(ThreadCount::of(threads));
                constexpr std::size_t kOuter = 12;
                constexpr std::size_t kInner = 40;
                std::vector<std::uint8_t> calls(kOuter * kInner, 0);

                pool.run_pieces(kOuter, [&pool, &calls](const std::size_t row)
                {
                    pool.run_pieces(kInner, [&calls, row](const std::size_t column)
                    {
                        ++calls[row * kInner + column];
                    });
                });

                for (const std::uint8_t called : calls)
                {
                    EXPECT_EQ(called, 1) << threads << " threads";
                }
            }
        }

        TEST(ThreadPoolTest, LoopsNestToAnyDepthAndEveryCallerFinishesItsOwn)
        {
            ThreadPool pool(ThreadCount::of(3));
            std::atomic<std::size_t> leaves = 0;

            // Four levels of three pieces each: 81 leaves, far more open loops at a time than the pool has threads.
            pool.run_pieces(3, [&pool, &leaves](const std::size_t /*first*/)
            {
                pool.run_pieces(3, [&pool, &leaves](const std::size_t /*second*/)
                {
                    pool.run_pieces(3, [&pool, &leaves](const std::size_t /*third*/)
                    {
                        pool.run_pieces(3, [&leaves](const std::size_t /*fourth*/)
                        {
                            ++leaves;
                        });
                    });
                });
            });

            EXPECT_EQ(leaves.load(), std::size_t{81});
        }

        TEST(ThreadPoolTest, SeveralThreadsMayCallOnePoolAtATime)
        {
            ThreadPool pool(ThreadCount::of(4));
            constexpr std::size_t kCallers = 6;
            constexpr std::size_t kPieces = 500;
            std::array<std::vector<std::uint8_t>, kCallers> calls;
            for (std::vector<std::uint8_t>& of_caller : calls)
            {
                of_caller.assign(kPieces, 0);
            }

            {
                std::vector<std::jthread> threads;
                threads.reserve(kCallers);
                for (std::size_t caller = 0; caller < kCallers; ++caller)
                {
                    threads.emplace_back([&pool, &of_caller = calls[caller]]
                    {
                        for (int repetition = 0; repetition < 20; ++repetition)
                        {
                            pool.run_pieces(kPieces, [&of_caller](const std::size_t index)
                            {
                                ++of_caller[index];
                            });
                        }
                    });
                }
            }

            for (const std::vector<std::uint8_t>& of_caller : calls)
            {
                for (const std::uint8_t called : of_caller)
                {
                    EXPECT_EQ(called, 20);
                }
            }
        }

        TEST(ThreadPoolTest, APoolRunsManyLoopsOneAfterAnother)
        {
            ThreadPool pool(ThreadCount::of(4));
            std::vector<std::uint64_t> column(256, 0);

            for (std::uint64_t pass = 1; pass <= 2000; ++pass)
            {
                pool.run_pieces(column.size(), [&column, pass](const std::size_t index)
                {
                    column[index] += pass;
                });
            }

            for (const std::uint64_t item : column)
            {
                EXPECT_EQ(item, std::uint64_t{2000 * 2001 / 2});
            }
        }

        TEST(ThreadPoolTest, ALoopAllocatesNothingOnItsCaller)
        {
            for (const std::size_t threads : kThreadCounts)
            {
                ThreadPool pool(ThreadCount::of(threads));
                std::vector<std::uint64_t> column(512, 0);
                const auto add_one = [&column](const std::size_t index)
                {
                    ++column[index];
                };
                // The first loop lets every thread of the pool wait under the lock once.
                pool.run_pieces(column.size(), add_one);

                const testing::Allocations before = testing::allocations_on_this_thread();
                for (int pass = 0; pass < 50; ++pass)
                {
                    pool.run_pieces(column.size(), add_one);
                }
                const testing::Allocations after = testing::allocations_on_this_thread();

                EXPECT_EQ(after - before, testing::Allocations{}) << threads << " threads";
            }
        }

        TEST(ThreadPoolTest, ALoopAllocatesNothingOnThePoolsThreads)
        {
            constexpr std::size_t kPieces = 512;
            constexpr std::size_t kPasses = 50;

            for (const std::size_t threads : kThreadCounts)
            {
                ThreadPool pool(ThreadCount::of(threads));
                std::vector<testing::PieceReading> readings(kPasses * kPieces);
                const std::span<testing::PieceReading> places(readings);
                // The first loop lets every thread of the pool wait under the lock once.
                pool.run_pieces(kPieces, [](const std::size_t /*index*/)
                {
                });

                for (std::size_t pass = 0; pass < kPasses; ++pass)
                {
                    // Each piece reads its own thread's count around its work, into a place of its own.
                    pool.run_pieces(kPieces, [places, pass](const std::size_t index)
                    {
                        testing::PieceReading& reading = places[pass * kPieces + index];
                        reading.thread = std::this_thread::get_id();
                        reading.at_start = testing::allocations_on_this_thread();
                        reading.at_end = testing::allocations_on_this_thread();
                    });
                }

                EXPECT_TRUE(testing::is_still_on_every_thread(readings)) << threads << " threads";
            }
        }

        TEST(ThreadPoolTest, APoolThatRanNoLoopEnds)
        {
            for (const std::size_t threads : kThreadCounts)
            {
                const ThreadPool pool(ThreadCount::of(threads));
            }

            SUCCEED();
        }

        // The pools of the tests that wake a pool's threads over and over: the smallest with a thread of its own, and
        // one with more threads than a loop of the test may need at once.
        constexpr std::array<std::size_t, 2> kWakingThreadCounts{2, 8};

        // How long a piece waits for the other pieces of its loop in the tests that wake a pool's threads over and
        // over: far above what a woken thread needs to arrive, and short enough that a loop whose threads never come
        // ends the test long before its time runs out.
        constexpr std::chrono::milliseconds kWakingBound(5'000);

        TEST(ThreadPoolTest, EveryThreadOfThePoolIsWokenForEachOfManyLoopsOneAfterAnother)
        {
            constexpr std::size_t kLoops = 200;

            for (const std::size_t threads : kWakingThreadCounts)
            {
                ThreadPool pool(ThreadCount::of(threads));
                std::size_t loops_met = 0;

                for (std::size_t loop = 0; loop < kLoops; ++loop)
                {
                    std::atomic<std::size_t> arrived = 0;
                    std::atomic<std::size_t> met = 0;
                    // A loop of one piece per thread, each of which waits until every piece is under way: only every
                    // thread of the pool, each woken for this loop after it left the last one, meets the others.
                    pool.run_pieces(threads, [threads, &arrived, &met](const std::size_t /*index*/)
                    {
                        ++arrived;
                        if (testing::wait_until([threads, &arrived]
                        {
                            return arrived.load() == threads;
                        }, kWakingBound))
                        {
                            ++met;
                        }
                    });

                    if (met.load() != threads)
                    {
                        break;
                    }
                    ++loops_met;
                }

                EXPECT_EQ(loops_met, kLoops) << threads << " threads";
            }
        }

        TEST(ThreadPoolTest, AThreadIsWokenForEachOfManyLoopsOfTwoPiecesOnAPoolOfEight)
        {
            constexpr std::size_t kLoops = 2000;
            ThreadPool pool(ThreadCount::of(8));
            std::size_t loops_met = 0;

            for (std::size_t loop = 0; loop < kLoops; ++loop)
            {
                std::atomic<std::size_t> arrived = 0;
                std::atomic<std::size_t> met = 0;
                // A loop of two pieces wakes one of the seven waiting threads, and each piece waits, with a bound,
                // until both are under way: only a thread woken for this loop meets the caller.
                pool.run_pieces(2, [&arrived, &met](const std::size_t /*index*/)
                {
                    ++arrived;
                    if (testing::wait_until([&arrived]
                    {
                        return arrived.load() == 2;
                    }, kWakingBound))
                    {
                        ++met;
                    }
                });

                if (met.load() != 2)
                {
                    break;
                }
                ++loops_met;
            }

            EXPECT_EQ(loops_met, kLoops);
        }

        TEST(ThreadPoolTest, ManyLoopsOpenedFromSeveralThreadsAtOnceAllEnd)
        {
            constexpr std::size_t kCallers = 4;
            constexpr std::size_t kLoops = 200;
            constexpr std::size_t kPieces = 3;

            for (const std::size_t threads : kWakingThreadCounts)
            {
                ThreadPool pool(ThreadCount::of(threads));
                std::array<std::array<std::size_t, kPieces>, kCallers> calls{};

                {
                    std::array<std::jthread, kCallers> callers;
                    for (std::size_t caller = 0; caller < kCallers; ++caller)
                    {
                        callers[caller] = std::jthread([&pool, &of_caller = calls[caller]]
                        {
                            for (std::size_t loop = 0; loop < kLoops; ++loop)
                            {
                                pool.run_pieces(kPieces, [&of_caller](const std::size_t index)
                                {
                                    ++of_caller[index];
                                });
                            }
                        });
                    }
                }

                for (const std::array<std::size_t, kPieces>& of_caller : calls)
                {
                    for (const std::size_t called : of_caller)
                    {
                        EXPECT_EQ(called, kLoops) << threads << " threads";
                    }
                }
            }
        }

        TEST(ThreadPoolTest, ManyNestedLoopsOneAfterAnotherAllEnd)
        {
            constexpr std::size_t kRepetitions = 100;
            constexpr std::size_t kOuter = 4;
            constexpr std::size_t kInner = 4;

            for (const std::size_t threads : kWakingThreadCounts)
            {
                ThreadPool pool(ThreadCount::of(threads));
                std::atomic<std::size_t> leaves = 0;

                for (std::size_t repetition = 0; repetition < kRepetitions; ++repetition)
                {
                    pool.run_pieces(kOuter, [&pool, &leaves](const std::size_t /*outer*/)
                    {
                        pool.run_pieces(kInner, [&leaves](const std::size_t /*inner*/)
                        {
                            ++leaves;
                        });
                    });
                }

                EXPECT_EQ(leaves.load(), kRepetitions * kOuter * kInner) << threads << " threads";
            }
        }

        TEST(ThreadPoolTest, APoolMadeAndEndedManyTimesEndsEachTimeIdleOrRightAfterALoop)
        {
            constexpr std::size_t kRepetitions = 100;

            for (const std::size_t threads : kWakingThreadCounts)
            {
                std::size_t pieces = 0;
                for (std::size_t repetition = 0; repetition < kRepetitions; ++repetition)
                {
                    // Ended at once, while its threads may not yet have come to wait.
                    {
                        const ThreadPool idle(ThreadCount::of(threads));
                    }

                    // Ended right after a loop, while its threads go back to wait.
                    ThreadPool busy(ThreadCount::of(threads));
                    std::atomic<std::size_t> called = 0;
                    busy.run_pieces(threads, [&called](const std::size_t /*index*/)
                    {
                        ++called;
                    });
                    pieces += called.load();
                }

                EXPECT_EQ(pieces, kRepetitions * threads) << threads << " threads";
            }
        }

#if EXELIX_ASSERTIONS_ON
        TEST(ThreadPoolDeathTest, APoolIsNotDestroyedWhileALoopWhoseThreadsAllCameIsUnderWay)
        {
            EXPECT_DEATH(
                {
                    auto pool = std::make_unique<ThreadPool>(ThreadCount::of(2));
                    const std::thread::id caller = std::this_thread::get_id();
                    std::atomic<std::size_t> arrived = 0;
                    // Both pieces wait until both are under way, so the pool's thread has come to the loop and the
                    // loop wants no further thread; then the caller's piece destroys the pool.
                    pool->run_pieces(2, [&pool, caller, &arrived](const std::size_t /*index*/)
                    {
                        ++arrived;
                        static_cast<void>(testing::wait_until([&arrived]
                        {
                            return arrived.load() == 2;
                        }, kArrivalBound));
                        if (std::this_thread::get_id() == caller)
                        {
                            pool.reset();
                        }
                    });
                },
                "called `ThreadPool::~ThreadPool` while a loop of the pool is under way");
        }

        TEST(ThreadPoolDeathTest, ALoopOfSoManyPiecesThatItsCounterCouldWrapIsRefused)
        {
            ThreadPool pool(ThreadCount::of(2));
            constexpr std::size_t kCount = std::numeric_limits<std::size_t>::max() - 1;

            // The count stands in the message as its digits: GoogleTest's own expressions, which it uses where the
            // system has none, know no class of characters.
            EXPECT_DEATH(
                pool.run_pieces(kCount,
                                [](const std::size_t /*index*/)
            {
            }),
                absl::StrCat("called `ThreadPool::run_pieces` with ", kCount, " pieces, on a pool of 2 threads"));
        }
#endif

    } // namespace
} // namespace exelix
