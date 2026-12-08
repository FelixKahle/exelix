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

/// @file
/// The threads work runs on: `ThreadPool`.
///
/// A pool of `n` threads is `n - 1` threads it starts and the thread that calls it. Its one operation is the loop,
/// `run_pieces`: a number of pieces, each called once. The calling thread takes pieces itself from the first, and the
/// pool's threads that are free take the others, so a loop never waits for a thread to come and a loop inside a
/// piece never waits for the pool: whoever opens a loop can finish it alone. A program hands the pool to an
/// `Execution` and calls the operations of that; the loop is what they are all written with.
///
/// The file uses `attributes.h`, `mutex.h` and `thread_count.h` of the library, and Abseil's checks and function
/// reference. `execution.h` uses it.

#ifndef EXELIX_POOL_THREAD_POOL_H_1163166D_803C_4487_B176_1F12F71B98EA
#define EXELIX_POOL_THREAD_POOL_H_1163166D_803C_4487_B176_1F12F71B98EA

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <limits>
#include <optional>
#include <thread>
#include <vector>

#include "absl/functional/function_ref.h"
#include "absl/log/check.h"

#include "exelix/base/attributes.h"
#include "exelix/base/mutex.h"
#include "exelix/pool/thread_count.h"

namespace exelix
{
    /// A fixed number of threads that run the pieces of loops: the threads the pool starts, and each thread that
    /// calls it, for as long as its call lasts.
    ///
    /// A pool of `n` threads starts `n - 1` when it is made and joins them when it is destroyed; a pool of one starts
    /// none, and its loops run on their caller alone. The threads wait, asleep, while no loop has a piece for them.
    /// Any number of threads may call one pool at a time, and a piece may itself call the pool it runs on: each
    /// caller takes part in its own loop, so a pool of `n` runs one loop on at most `n` threads and several loops at
    /// a time on more.
    ///
    /// Neither copyable nor movable: its threads hold its address.
    ///
    /// @invariant While the pool lives, every thread it started either runs a piece of a loop under way or waits
    ///     for one.
    class ThreadPool
    {
    public:
        /// The pool of `thread_count` threads: it starts one fewer, and the calling thread of each loop is the last.
        /// A thread the system refuses to start ends the program.
        ///
        /// @param thread_count The number of threads a loop runs on, its caller included.
        explicit ThreadPool(const ThreadCount thread_count)
        {
            const std::size_t started = thread_count.count() - 1;
            threads_.reserve(started);
            for (std::size_t thread = 0; thread < started; ++thread)
            {
                threads_.emplace_back([this]
                {
                    serve();
                });
            }
        }

        /// Not copyable: its threads hold its address.
        ThreadPool(const ThreadPool&) = delete;

        /// Not copyable: its threads hold its address.
        ///
        /// @return This pool.
        ThreadPool& operator=(const ThreadPool&) = delete;

        /// Not movable: its threads hold its address.
        ThreadPool(ThreadPool&&) = delete;

        /// Not movable: its threads hold its address.
        ///
        /// @return This pool.
        ThreadPool& operator=(ThreadPool&&) = delete;

        /// Wakes the pool's threads, which end, and joins each.
        ///
        /// @pre No loop of the pool is under way.
        ~ThreadPool() EXELIX_EXCLUDES(mutex_)
        {
            {
                const MutexLock lock(mutex_);
                // A loop that runs on its caller alone holds nothing of the pool, and every other is counted from
                // its opening to its closing, whether or not it still waits for threads.
                DCHECK(loops_under_way_ == 0)
                    << "called `ThreadPool::~ThreadPool` while a loop of the pool is under way";
                stopping_ = true;
                // `stopping_` makes `has_loop_or_stops` true for every thread of the pool, and each must end. The
                // write and every thread's asking are under this lock, so a thread asked after the write and does
                // not sleep, or asked before it and sleeps on the variable when this notify comes. The variable is
                // a member, and the threads are joined below, before it is destroyed.
                loop_or_stop_.notify_all();
            }

            // Destroying a `std::jthread` joins it: every thread has ended before the lock and the variable it waits
            // on are gone.
            threads_.clear();
        }

        /// The number of threads a loop of the pool runs on, its caller included.
        ///
        /// @return The count the pool was made with.
        [[nodiscard]] ThreadCount thread_count() const
        {
            return ThreadCount::of(threads_.size() + 1);
        }

        /// Calls `piece(index)` once for every `index` below `count`, and returns when every call has returned.
        ///
        /// The calling thread takes pieces from the first on; the pool's threads that are free take pieces too, each
        /// the lowest that no thread has taken. Two pieces may run at the same time, in any order, so a piece writes
        /// only what is its own. A piece may call `run_pieces` of this pool itself. What the pieces wrote is seen by
        /// the caller when the call returns.
        ///
        /// It allocates nothing. A loop of fewer than two pieces, and every loop of a pool of one thread, runs on
        /// the calling thread without a lock; any other takes the pool's lock twice on the calling thread, and twice
        /// on each thread of the pool that comes to help. Each piece is taken by one read and one addition of an
        /// atomic counter, and each thread that takes part reads the counter once more, and adds to it at most once
        /// more, to find that no piece is left. Opening the loop wakes as many of the pool's waiting threads as the
        /// loop has pieces beyond the first, and every one where it has as many as the pool has threads or more; a
        /// thread that wakes and finds no loop that wants it takes the lock once and sleeps again.
        ///
        /// @param count The number of pieces.
        /// @param piece The work of one piece, called with the number of the piece. It may be called by several
        ///     threads at a time.
        /// @pre `count` is at most the largest `std::size_t` less the pool's thread count.
        void run_pieces(const std::size_t count, const absl::FunctionRef<void(std::size_t)> piece)
        {
            DCHECK(count <= std::numeric_limits<std::size_t>::max() - thread_count().count())
                << "called `ThreadPool::run_pieces` with " << count << " pieces, on a pool of " << thread_count()
                << ", whose counter of pieces may pass the count by one per thread";

            // Only a loop of two pieces has a piece that a second thread could take, and only a pool that started a
            // thread has one to take it.
            if (count < 2 || threads_.empty())
            {
                for (std::size_t index = 0; index < count; ++index)
                {
                    piece(index);
                }
                return;
            }

            Loop loop{
                .count = count,
                .piece = piece,
                .wanted = count - 1,
            };
            open(loop);
            loop.take_pieces();
            close(loop);
        }

    private:
        /// One call of `run_pieces` that the pool's threads may help with: its pieces, the count of those taken, and
        /// its place in the pool's line of open loops. It stands on the stack of its caller, which makes it with its
        /// count, its piece and `count - 1` threads wanted.
        ///
        /// @invariant The members below `next` are read and written under the pool's lock alone, and `left` is
        ///     waited on and notified under it. While `is_open`, the loop stands in the pool's line, between `older`
        ///     and `newer`.
        struct Loop
        {
            /// Calls every piece that no thread has taken, one after another, until none is left to take.
            void take_pieces()
            {
                // Each pass takes one of the `count` pieces, which no other pass or thread takes again.
                while (const std::optional<std::size_t> index = take())
                {
                    piece(*index);
                }
            }

            /// Takes the lowest piece that no thread has taken. A thread that is handed nothing takes no further
            /// piece of the loop.
            ///
            /// @return The number of the piece, which is the caller's alone, or nothing where every piece is taken.
            [[nodiscard]] std::optional<std::size_t> take()
            {
                // The counter orders no other memory: a piece reads what its caller wrote before the loop was
                // opened, under the pool's lock, and the caller reads what a piece wrote after its thread left the
                // loop, under that lock again. So the read and the addition need only be atomic, and are relaxed.
                //
                // The read keeps a thread that finds every piece taken from adding to the counter at all. A thread
                // whose read came before the last piece was taken adds once more and is handed a number of `count`
                // or more, which is no piece: then it returns nothing, and its loop of `take_pieces` ends, so each
                // thread adds at most once beyond the pieces. The threads that take from a loop are its caller and
                // the pool's threads that enter it, each once, as `enter_oldest` counts them: at most the pool's
                // thread count. So `next` ends at most that count above `count`, and the precondition of
                // `run_pieces` keeps it from wrapping, so that no number below `count` is handed out twice.
                if (next.load(std::memory_order_relaxed) >= count)
                {
                    return std::nullopt;
                }
                const std::size_t index = next.fetch_add(1, std::memory_order_relaxed);

                return index < count ? std::optional<std::size_t>(index) : std::nullopt;
            }

            /// The number of pieces.
            const std::size_t count;

            /// The work of one piece.
            const absl::FunctionRef<void(std::size_t)> piece;

            /// The number of pieces taken so far, which is the number of the next to take, while it is below
            /// `count`. Once every piece is taken it is `count` or above, by at most one for each thread that
            /// took from the loop.
            std::atomic<std::size_t> next = 0;

            /// How many more of the pool's threads the loop has a piece for: one per piece but the first, which is
            /// its caller's, less the threads that came.
            std::size_t wanted;

            /// The number of the pool's threads that are inside the loop: that came and have not left.
            std::size_t helpers = 0;

            /// The loop that was opened before this one and is still open, or null.
            Loop* older = nullptr;

            /// The loop that was opened after this one and is still open, or null.
            Loop* newer = nullptr;

            /// Whether the loop stands in the pool's line.
            bool is_open = false;

            /// Where the caller waits, in `close`, for `helpers` to be zero; the helper that leaves last notifies
            /// it. It stands on the caller's stack with the loop, so it is waited on and notified under the pool's
            /// lock alone, and ends with the loop once no thread of the pool is inside.
            std::condition_variable left{};
        };

        /// Puts `loop` in the line of open loops, behind every other, so that the pool's threads come to it.
        ///
        /// @param loop The loop.
        /// @pre `loop` is not open.
        void open(Loop& loop) EXELIX_EXCLUDES(mutex_)
        {
            const MutexLock lock(mutex_);
            DCHECK(!loop.is_open) << "called `ThreadPool::open` with a loop that is open";

            loop.older = newest_;
            if (newest_ == nullptr)
            {
                oldest_ = &loop;
            }
            else
            {
                newest_->newer = &loop;
            }
            newest_ = &loop;
            loop.is_open = true;
            ++loops_under_way_;

            // `oldest_` is not null now, which makes `has_loop_or_stops` true, and the loop wants `wanted` threads,
            // so that many waiting threads are woken, or all of them where the pool has no more. The write and
            // every thread's asking are under this lock, so a thread asked after the write and does not sleep, or
            // asked before it and sleeps on the variable when a notify comes: no wakeup is lost. The variable is a
            // member of the pool, which outlives the loop.
            //
            // A thread that is woken for this loop may go to an older one, and one that is not woken may sleep
            // while this loop still wants it: the loop's caller takes every piece no thread came for, so a thread
            // that comes late or not at all only leaves more to the caller. A woken thread finds a loop in the line
            // or sleeps again; a loop in the line wants a thread, as `enter_oldest` keeps it, so a thread that
            // enters one with no piece left leaves it at once and takes it out of the line: the wakeup ends in a
            // wait, never in a spin.
            if (loop.wanted >= threads_.size())
            {
                loop_or_stop_.notify_all();
            }
            else
            {
                // Each pass wakes one thread, of the `wanted` the loop has fewer than the pool's threads.
                for (std::size_t woken = 0; woken < loop.wanted; ++woken)
                {
                    loop_or_stop_.notify_one();
                }
            }
        }

        /// Takes `loop` out of the line where it still stands in it, and waits until every thread that came to it
        /// has left: after that no thread knows of the loop.
        ///
        /// @param loop The loop.
        /// @pre Every piece of `loop` is taken.
        void close(Loop& loop) EXELIX_EXCLUDES(mutex_)
        {
            MutexLock lock(mutex_);
            // Relaxed: the caller was handed nothing by the counter itself, on this thread.
            DCHECK(loop.next.load(std::memory_order_relaxed) >= loop.count)
                << "called `ThreadPool::close` with a loop of " << loop.count << " pieces of which "
                << loop.next.load(std::memory_order_relaxed) << " are taken";
            if (loop.is_open)
            {
                unlink(loop);
            }

            // A thread inside the loop runs a piece to its end and then leaves under this lock, and no thread comes
            // to a loop that is out of the line: the wait ends with the pieces under way. The last to leave
            // notifies `left`, in `leave`.
            lock.wait(loop.left, [&loop]
            {
                return loop.helpers == 0;
            });
            // Every thread that took from the loop has left it, under this lock, so the counter is read at its end:
            // one addition beyond the pieces at most for the caller and for each of the pool's threads that came,
            // the `count - 1 - wanted` that `enter_oldest` counted.
            DCHECK(loop.next.load(std::memory_order_relaxed) - loop.count <= loop.count - loop.wanted)
                << "a loop of " << loop.count << " pieces that " << loop.count - 1 - loop.wanted
                << " of the pool's threads came to should have a counter of at most " << 2 * loop.count - loop.wanted
                << ", not " << loop.next.load(std::memory_order_relaxed);
            DCHECK(loops_under_way_ > 0) << "a loop that closes should be counted as under way";
            --loops_under_way_;
        }

        /// Takes `loop` out of the line of open loops.
        ///
        /// @param loop The loop.
        /// @pre `loop` is open.
        void unlink(Loop& loop) EXELIX_REQUIRES(mutex_)
        {
            DCHECK(loop.is_open) << "called `ThreadPool::unlink` with a loop that is not open";

            // A loop is taken out, so `oldest_` becomes null or the loop after it, which stood in the line already:
            // `has_loop_or_stops` turns false or stays as it was, never true, and no thread is to be woken.
            (loop.older == nullptr ? oldest_ : loop.older->newer) = loop.newer;
            (loop.newer == nullptr ? newest_ : loop.newer->older) = loop.older;
            loop.older = nullptr;
            loop.newer = nullptr;
            loop.is_open = false;
        }

        /// What a thread of the pool does from its start to its end: it comes to the oldest open loop, takes pieces
        /// of it until none is left, leaves it, and waits where no loop is open.
        void serve() EXELIX_EXCLUDES(mutex_)
        {
            MutexLock lock(mutex_);
            // The thread serves for as long as the pool lives; the pool's end is what ends the loop.
            while (true)
            {
                // Each loop's opener notifies the variable, in `open`, and so does the pool's destructor: whom the
                // thread waits for is a thread that opens a loop or ends the pool, and neither waits for this one,
                // which is inside no loop.
                lock.wait(loop_or_stop_, [this]() EXELIX_REQUIRES(mutex_)
                {
                    return has_loop_or_stops();
                });
                if (stopping_)
                {
                    break;
                }

                Loop& loop = enter_oldest();
                {
                    // The pieces run with the lock let go, and the thread takes it again to leave the loop.
                    const MutexRelease release(mutex_);
                    loop.take_pieces();
                }
                leave(loop);
            }
        }

        /// Whether a thread of the pool has something to wake for.
        ///
        /// @return `true` where a loop is open or the pool is being destroyed.
        [[nodiscard]] bool has_loop_or_stops() const EXELIX_REQUIRES(mutex_)
        {
            return stopping_ || oldest_ != nullptr;
        }

        /// Counts the calling thread into the oldest open loop, and takes the loop out of the line where it has no
        /// piece for a further thread.
        ///
        /// @return The loop, which its caller does not leave before the calling thread has left it.
        /// @pre A loop is open.
        [[nodiscard]] Loop& enter_oldest() EXELIX_REQUIRES(mutex_)
        {
            DCHECK(oldest_ != nullptr) << "called `ThreadPool::enter_oldest` with no open loop";

            Loop& loop = *oldest_;
            DCHECK(loop.wanted > 0) << "an open loop should have a piece for a further thread";
            ++loop.helpers;
            --loop.wanted;
            if (loop.wanted == 0)
            {
                unlink(loop);
            }
            return loop;
        }

        /// Counts the calling thread out of `loop`, whose every piece it found taken, and takes the loop out of the
        /// line where it still stands in it.
        ///
        /// @param loop The loop the calling thread entered.
        /// @pre A thread of the pool is inside `loop`.
        /// @pre Every piece of `loop` is taken.
        void leave(Loop& loop) EXELIX_REQUIRES(mutex_)
        {
            DCHECK(loop.helpers > 0) << "called `ThreadPool::leave` with a loop no thread is inside";
            // Relaxed: the calling thread was handed nothing by this same counter itself.
            DCHECK(loop.next.load(std::memory_order_relaxed) >= loop.count)
                << "called `ThreadPool::leave` with a loop of " << loop.count << " pieces of which "
                << loop.next.load(std::memory_order_relaxed) << " are taken";

            --loop.helpers;
            if (loop.is_open)
            {
                unlink(loop);
            }

            // The loop's caller waits in `close` for `helpers` to be zero, and is the one thread that waits on
            // `left`, so one notify suffices. The write and the caller's asking are under this lock, so the caller
            // asks after the write and does not sleep, or asked before it and sleeps on `left` when this notify
            // comes. The notify is made with the lock held: the caller returns from its wait only once it holds the
            // lock again, which is after this thread released it, and only then may it end the loop, and `left`
            // with it. After the release this thread touches the loop no more.
            if (loop.helpers == 0)
            {
                loop.left.notify_one();
            }
        }

        /// The lock of the line of open loops and of what each loop keeps under it.
        Mutex mutex_;

        /// Where the pool's threads wait for `has_loop_or_stops`; `open` notifies it, and so does the destructor.
        std::condition_variable loop_or_stop_;

        /// The open loop that was opened first, or null where none is open. The open loops are those that may have a
        /// piece for a further thread; they stand in a line from the oldest to the newest.
        Loop* oldest_ EXELIX_GUARDED_BY(mutex_) = nullptr;

        /// The open loop that was opened last, or null where none is open.
        Loop* newest_ EXELIX_GUARDED_BY(mutex_) = nullptr;

        /// The number of loops opened and not yet closed: those in the line, and those that want no further thread
        /// but whose pieces or helpers are not done.
        std::size_t loops_under_way_ EXELIX_GUARDED_BY(mutex_) = 0;

        /// Whether the pool is being destroyed, and its threads are to end.
        bool stopping_ EXELIX_GUARDED_BY(mutex_) = false;

        /// The threads the pool started: one fewer than its count. Written by the maker and the destructor alone.
        std::vector<std::jthread> threads_;
    };
} // namespace exelix

#endif // EXELIX_POOL_THREAD_POOL_H_1163166D_803C_4487_B176_1F12F71B98EA
