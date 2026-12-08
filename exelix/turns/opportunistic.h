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
/// The driver of the opportunistic schedule: `run_opportunistic`, which gives each worker its next turn as soon as
/// its exchange is made, and `Desk`, where the threads of a pool take the turns and hand them back.
///
/// No worker waits for a round to end: a worker whose step has ended makes its exchange at once, or as soon as the
/// exchange under way has ended, and steps again. The exchanges are still made one at a time. Which worker
/// exchanges first depends on which step ends first, so on more than one thread two runs may differ; on one thread
/// the workers take their turns in a line, each going to the back of it, and a run is the same every time.
///
/// The file uses `attributes.h`, `mutex.h`, `bounded_queue.h`, `execution.h`, `halt.h`, `run.h`, `seat.h`,
/// `status.h` and `table.h` of the library, and Abseil's checks. `workers.h` uses it.

#ifndef EXELIX_TURNS_OPPORTUNISTIC_H_ABDE8C67_B364_4655_B3A2_0C54523836C7
#define EXELIX_TURNS_OPPORTUNISTIC_H_ABDE8C67_B364_4655_B3A2_0C54523836C7

#include <algorithm>
#include <condition_variable>
#include <cstddef>
#include <memory>
#include <span>
#include <utility>

#include "absl/log/check.h"

#include "exelix/base/attributes.h"
#include "exelix/base/mutex.h"
#include "exelix/container/bounded_queue.h"
#include "exelix/parallel/execution.h"
#include "exelix/turns/halt.h"
#include "exelix/turns/run.h"
#include "exelix/turns/seat.h"
#include "exelix/turns/status.h"
#include "exelix/turns/table.h"

namespace exelix
{
    /// Runs the workers of `run` on the calling thread, one turn at a time: the workers stand in a line, the first
    /// takes its step and makes its exchange, and whoever that gives a turn goes to the back of the line.
    ///
    /// The line begins with the seats the table hands out first: every worker in the order of the ids, or, under
    /// `Opening::kExchange`, the workers the opening exchanges give a turn. The run ends when the line is empty or the
    /// table closes; a worker that still stands in the line then takes no further step. A run is the same every
    /// time.
    ///
    /// It allocates three blocks, each for one seat per worker, before the first turn, and nothing in a turn.
    ///
    /// @tparam State The type of a worker's own state.
    /// @tparam Shared The type of the state the workers share.
    /// @tparam Step The type of the step.
    /// @tparam Exchange The type of the exchange.
    /// @param run What the run is made of.
    /// @return How the run ended.
    template<typename State, typename Shared, typename Step, typename Exchange>
        requires(RunnableWorkers<State, Shared, Step, Exchange>)
    [[nodiscard]] End run_in_line(const Run<State, Shared, Step, Exchange>& run)
    {
        Halt halt;
        Table<State, Shared> table(run.states.size(), run.busy_turn_bound, *run.shared, halt);

        BoundedQueue<Seat<State>> line(run.states.size());
        table.hand_out_first_turns(run.states, run.opening, *run.exchange, line);

        // Each pass is one turn, of which a run takes `most_turns` at most.
        std::size_t turns_left = most_turns(run.states.size(), run.busy_turn_bound, run.opening);
        while (!line.is_empty() && table.is_open())
        {
            DCHECK(turns_left > 0) << "a run of " << run.states.size() << " workers under a bound of "
                                   << run.busy_turn_bound << " should take no further turn";
            --turns_left;

            Seat<State> seat = line.pop_front();
            seat.take_step(*run.step, run.execution, halt);
            for (Seat<State>& turn : table.make_exchange(std::move(seat), *run.exchange))
            {
                line.push_back(std::move(turn));
            }
        }

        return table.end();
    }

    /// Where the threads of a pool take the turns of a run and hand them back: the seats that are ready for a step,
    /// the seats whose exchange is due, and the right to the table, which one thread holds at a time.
    ///
    /// A thread that serves the desk takes a ready seat, takes its step with no lock held, and hands the seat back
    /// as due. If no thread holds the table then, it takes the table and makes the exchanges that are due, its own
    /// and those that come due meanwhile, each with no lock held; the seats an exchange gives a turn are ready. A
    /// thread that finds the table held leaves its seat as due and takes the next ready seat. So no thread ever
    /// waits for the table, and a thread sleeps only while no seat is ready and another thread is at work for the
    /// run.
    ///
    /// Neither copyable nor movable: the threads that serve it hold its address.
    ///
    /// @tparam State The type of a worker's own state.
    /// @tparam Shared The type of the state the workers share.
    /// @tparam Step The type of the step.
    /// @tparam Exchange The type of the exchange.
    /// @invariant It points to what the run is made of, to the table of the run and to its halt flag, none null,
    ///     all of which the driver owns and keeps alive and in place while a thread serves the desk. The table is
    ///     used by the thread that holds the right to it alone. Whenever the lock is free, a seat is due only while
    ///     a thread holds the table.
    template<typename State, typename Shared, typename Step, typename Exchange>
        requires(RunnableWorkers<State, Shared, Step, Exchange>)
    class Desk
    {
    public:
        /// The desk of `run`, with the seats the table hands out first ready, in their order: every worker's, in the
        /// order of the ids, or, under `Opening::kExchange`, those the opening exchanges give a turn, which the
        /// calling thread makes before any thread serves the desk. Two blocks are allocated, each for one seat per
        /// worker.
        ///
        /// @param run What the run is made of.
        /// @param table The table of the run, which is open and has made no exchange.
        /// @param halt The halt flag of the run, which the table sets when it closes.
        Desk(const Run<State, Shared, Step, Exchange>& run EXELIX_LIFETIME_BOUND,
             Table<State, Shared>& table EXELIX_LIFETIME_BOUND, const Halt& halt EXELIX_LIFETIME_BOUND)
            : run_(std::addressof(run))
            , table_(std::addressof(table))
            , halt_(std::addressof(halt))
            , ready_(run.states.size())
            , due_(run.states.size())
            , turns_left_(most_turns(run.states.size(), run.busy_turn_bound, run.opening))
        {
            // No thread serves the desk yet, so the calling thread is the one that uses the table, and no thread
            // waits for a seat to become ready.
            table.hand_out_first_turns(run.states, run.opening, *run.exchange, ready_);
        }

        /// Not copyable: the threads that serve it hold its address.
        Desk(const Desk&) = delete;

        /// Not copyable: the threads that serve it hold its address.
        ///
        /// @return This desk.
        Desk& operator=(const Desk&) = delete;

        /// Not movable: the threads that serve it hold its address.
        Desk(Desk&&) = delete;

        /// Not movable: the threads that serve it hold its address.
        ///
        /// @return This desk.
        Desk& operator=(Desk&&) = delete;

        /// Destroys the seats that were given no further turn.
        ///
        /// @pre No thread serves the desk.
        ~Desk() EXELIX_EXCLUDES(mutex_)
        {
            // A thread that serves the desk between its steps and exchanges is seen by none of these, but one that
            // takes a step or holds the table is.
            const MutexLock lock(mutex_);
            DCHECK(stepping_ == 0 && !is_exchanging_ && due_.is_empty())
                << "called `Desk::~Desk` while a thread serves the desk: " << stepping_ << " steps under way, "
                << (is_exchanging_ ? "the table held" : "the table free") << ", " << due_.size() << " exchanges due";
        }

        /// Takes turns of the run on the calling thread until the run is over: until no seat is ready, no step is
        /// under way and no thread holds the table. Any number of threads may serve one desk at a time, and each
        /// returns when the run is over.
        ///
        /// A seat taken from the ready ones once this thread has seen the run halted takes no step and is given no
        /// further turn. A step may still begin in the moment the run halts, on a thread that has not seen it yet:
        /// its exchange is made as any other, its answer changes nothing, and its worker is given no further turn.
        void serve() EXELIX_EXCLUDES(mutex_)
        {
            MutexLock lock(mutex_);
            // A pass takes one seat out of the ready ones, which hold a seat `most_turns` times at most, or ends
            // the loop.
            while (true)
            {
                // Whom the thread waits for is a thread that takes a step or holds the table: the first hands its
                // seat back and the second makes the exchanges, and the one that makes a seat ready or lets the
                // table go with no step under way notifies the variable. Neither waits for this thread: a step runs
                // with no lock held, and a thread that holds the table never waits while it does.
                lock.wait(turn_or_over_, [this]() EXELIX_REQUIRES(mutex_)
                {
                    return has_turn_or_is_over();
                });
                if (ready_.is_empty())
                {
                    break;
                }

                Seat<State> seat = ready_.pop_front();
                // The thread that holds the table sets the flag with no lock held, so this read may come before the
                // flag is set, or before the set is seen, and one more step begins. That turn is a first turn or one
                // that an answer the bound allowed gave, so it is counted in `most_turns`; its exchange, on a closed
                // table, gives no seat a turn, so the ready seats only drain and each worker takes one such step at
                // most.
                if (halt_->is_set())
                {
                    continue;
                }

                DCHECK(turns_left_ > 0) << "a run of " << run_->states.size() << " workers under a bound of "
                                        << run_->busy_turn_bound << " should take no further turn";
                --turns_left_;
                ++stepping_;
                {
                    // The step runs with the lock let go, and the thread takes it again to hand the seat back.
                    const MutexRelease release(mutex_);
                    seat.take_step(*run_->step, run_->execution, *halt_);
                }
                hand_back(std::move(seat));
            }
        }

    private:
        /// Whether a thread that serves the desk has something to wake for.
        ///
        /// @return `true` where a seat is ready, or where the run is over: no step is under way and no thread holds
        ///     the table, so that no seat can become ready any more.
        [[nodiscard]] bool has_turn_or_is_over() const EXELIX_REQUIRES(mutex_)
        {
            return !ready_.is_empty() || (stepping_ == 0 && !is_exchanging_);
        }

        /// Hands `seat`, whose step has ended, back as due, and takes the table and makes the exchanges that are due
        /// where no thread holds it.
        ///
        /// @param seat The seat.
        /// @pre A step is under way.
        void hand_back(Seat<State> seat) EXELIX_REQUIRES(mutex_)
        {
            DCHECK(stepping_ > 0) << "called `Desk::hand_back` with no step under way";

            --stepping_;
            due_.push_back(std::move(seat));
            // No step under way is half of `has_turn_or_is_over`, but no thread is woken here, since the other
            // half is false whenever this thread next releases the lock: another thread holds the table, and wakes
            // the waiting threads when it lets the table go; or this thread takes the table below.
            if (!is_exchanging_)
            {
                exchange_while_due();
            }
        }

        /// Takes the table and makes every exchange that is due, the ones that come due meanwhile included, each
        /// with the lock released; the seats an exchange gives a turn are ready after it.
        ///
        /// @pre No thread holds the table.
        void exchange_while_due() EXELIX_REQUIRES(mutex_)
        {
            DCHECK(!is_exchanging_) << "called `Desk::exchange_while_due` while a thread holds the table";

            is_exchanging_ = true;
            // A pass makes one exchange, of which a run makes one per turn.
            while (!due_.is_empty())
            {
                Seat<State> seat = due_.pop_front();
                // The turns are lent until the next exchange, which this thread alone makes.
                std::span<Seat<State>> turns;
                {
                    // The exchange runs with the lock let go, and the thread takes it again to make the turns ready.
                    const MutexRelease release(mutex_);
                    turns = table_->make_exchange(std::move(seat), *run_->exchange);
                }
                make_ready(turns);
            }
            let_table_go();
        }

        /// Makes each seat of `turns` ready, in its order, and wakes a waiting thread for each.
        ///
        /// @param turns The seats an exchange gave a turn.
        void make_ready(const std::span<Seat<State>> turns) EXELIX_REQUIRES(mutex_)
        {
            for (Seat<State>& turn : turns)
            {
                ready_.push_back(std::move(turn));
                // A ready seat makes `has_turn_or_is_over` true. The write and every thread's asking are under this
                // lock, so a thread asks after the write and takes the seat, or asked before it and sleeps on the
                // variable when this notify comes. One thread per seat suffices, since a seat is taken by one
                // thread. A woken thread that finds no seat asks again and sleeps where the run is not over; then
                // another thread, awake, took the seat it was woken for, so the wakeup was not lost. And this
                // thread, which holds the table, asks before it sleeps too, once it returns to `serve`. The
                // variable is a member of the desk, which outlives every thread that serves it, this one included.
                turn_or_over_.notify_one();
            }
        }

        /// Lets the table go, and wakes every waiting thread where no step is under way, as the run is then over
        /// or has a seat ready.
        ///
        /// @pre The calling thread holds the table.
        void let_table_go() EXELIX_REQUIRES(mutex_)
        {
            DCHECK(is_exchanging_) << "called `Desk::let_table_go` while no thread holds the table";

            is_exchanging_ = false;
            // With no step under way, the table let go makes `has_turn_or_is_over` true; where the run is over,
            // every thread that serves the desk must wake and return, so all are woken. The write and every
            // thread's asking are under this lock, so a thread asks after the write, or asked before it and sleeps
            // on the variable when this notify comes. The variable is a member of the desk, which outlives every
            // thread that serves it, this one included.
            if (stepping_ == 0)
            {
                turn_or_over_.notify_all();
            }
        }

        /// What the run is made of.
        const Run<State, Shared, Step, Exchange>* run_;

        /// The table of the run, used by the thread that set `is_exchanging_` alone.
        Table<State, Shared>* table_;

        /// The halt flag of the run.
        const Halt* halt_;

        /// The lock of everything below.
        Mutex mutex_;

        /// Where the threads that serve the desk wait for `has_turn_or_is_over`; `make_ready` and `let_table_go`
        /// notify it.
        std::condition_variable turn_or_over_;

        /// The seats that may take a step, in the order they became ready.
        BoundedQueue<Seat<State>> ready_ EXELIX_GUARDED_BY(mutex_);

        /// The seats whose step has ended and whose exchange is not made, in the order their steps ended.
        BoundedQueue<Seat<State>> due_ EXELIX_GUARDED_BY(mutex_);

        /// The number of seats whose step is under way.
        std::size_t stepping_ EXELIX_GUARDED_BY(mutex_) = 0;

        /// Whether a thread holds the table: it makes the exchanges that are due, and no other thread makes one.
        bool is_exchanging_ EXELIX_GUARDED_BY(mutex_) = false;

        /// The number of turns the run may still take, of the `most_turns` it takes at most.
        std::size_t turns_left_ EXELIX_GUARDED_BY(mutex_);
    };

    /// Runs the workers of `run` first come, first served, until none has a turn, a worker stops the run, or the
    /// bound is passed.
    ///
    /// The steps run on as many threads of the run's execution as the run has workers, at most; where that is one
    /// thread, the workers take their turns in a line, as `run_in_line` says. Under `Opening::kExchange` the opening
    /// exchanges are all made, in the order of the workers' ids, before the first step. A worker whose step has ended
    /// makes its exchange as soon as no other exchange is under way, in the order the steps ended. When a worker stops
    /// the run, or the bound is passed, the turns under way find themselves halted; each still makes its exchange,
    /// whose answer changes nothing, and no worker is given a further turn. A step may still begin in the moment the
    /// run halts, on a thread that has not seen the halt yet, so each worker takes one further step at most, which is
    /// exchanged as the others are.
    ///
    /// On more than one thread it allocates four blocks, each for one seat per worker, before the first turn, and
    /// nothing in a turn.
    ///
    /// @tparam State The type of a worker's own state.
    /// @tparam Shared The type of the state the workers share.
    /// @tparam Step The type of the step.
    /// @tparam Exchange The type of the exchange.
    /// @param run What the run is made of.
    /// @return How the run ended.
    template<typename State, typename Shared, typename Step, typename Exchange>
        requires(RunnableWorkers<State, Shared, Step, Exchange>)
    [[nodiscard]] End run_opportunistic(const Run<State, Shared, Step, Exchange>& run)
    {
        // A thread serves one seat at a time, so more threads than workers would only wait.
        const std::size_t runner_count = std::min(run.execution.thread_count().count(), run.states.size());
        if (runner_count < 2)
        {
            return run_in_line(run);
        }

        Halt halt;
        Table<State, Shared> table(run.states.size(), run.busy_turn_bound, *run.shared, halt);
        Desk<State, Shared, Step, Exchange> desk(run, table, halt);
        run.execution.for_each_index(runner_count, [&desk](const std::size_t /*runner*/)
        {
            desk.serve();
        });

        return table.end();
    }
} // namespace exelix

#endif // EXELIX_TURNS_OPPORTUNISTIC_H_ABDE8C67_B364_4655_B3A2_0C54523836C7
