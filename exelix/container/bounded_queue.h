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
/// A queue of a fixed capacity, first in, first out: `BoundedQueue`.
///
/// The queue takes its room once, when it is made, and never again: a push and a pop each move one element and
/// allocate nothing. It is what a line of waiting things is kept in where their number has a bound known when the
/// line is made, as the workers of a run are at most as many as the run has.
///
/// The file uses nothing of the library, and Abseil's checks. The drivers of a run of workers use it.

#ifndef EXELIX_CONTAINER_BOUNDED_QUEUE_H_964E593D_E19B_4524_A4D9_1ADC8ED0ADC7
#define EXELIX_CONTAINER_BOUNDED_QUEUE_H_964E593D_E19B_4524_A4D9_1ADC8ED0ADC7

#include <concepts>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

#include "absl/log/check.h"

namespace exelix
{
    /// A queue of at most `capacity()` elements that gives them back in the order they came.
    ///
    /// Its room is one block, taken when it is made. A push and a pop cost one move of an element each and allocate
    /// nothing. Movable and not copyable: it holds elements that are moved, and need not be copyable.
    ///
    /// @tparam T The type of the elements, which is moved in and moved out.
    template<typename T>
        requires(std::movable<T>)
    class BoundedQueue
    {
    public:
        /// The empty queue that holds up to `capacity` elements. One block of `capacity` slots is allocated.
        ///
        /// @param capacity The most elements the queue holds at a time.
        explicit BoundedQueue(const std::size_t capacity)
            : slots_(capacity)
        {
        }

        /// Not copyable: its elements need not be.
        BoundedQueue(const BoundedQueue&) = delete;

        /// Not copyable: its elements need not be.
        ///
        /// @return This queue.
        BoundedQueue& operator=(const BoundedQueue&) = delete;

        /// Moves the elements and the room. The queue moved from is only destroyed or assigned to.
        BoundedQueue(BoundedQueue&&) noexcept = default;

        /// Moves the elements and the room. The queue moved from is only destroyed or assigned to.
        ///
        /// @return This queue.
        BoundedQueue& operator=(BoundedQueue&&) noexcept = default;

        /// Destroys the elements still held.
        ~BoundedQueue() = default;

        /// The most elements the queue holds at a time.
        ///
        /// @return The capacity the queue was made with.
        [[nodiscard]] std::size_t capacity() const
        {
            return slots_.size();
        }

        /// The number of elements held.
        ///
        /// @return The count, at most `capacity()`.
        [[nodiscard]] std::size_t size() const
        {
            return size_;
        }

        /// Whether the queue holds no element.
        ///
        /// @return `true` where `size()` is 0.
        [[nodiscard]] bool is_empty() const
        {
            return size_ == 0;
        }

        /// Whether the queue holds as many elements as it has room for.
        ///
        /// @return `true` where `size()` is `capacity()`.
        [[nodiscard]] bool is_full() const
        {
            return size_ == slots_.size();
        }

        /// Puts `element` behind every element held.
        ///
        /// @param element The element, which is moved in.
        /// @pre The queue is not full.
        void push_back(T element)
        {
            DCHECK(!is_full()) << "called `BoundedQueue::push_back` on a queue that holds its capacity of "
                               << slots_.size() << " elements";

            slot(place_of(size_)).emplace(std::move(element));
            ++size_;
        }

        /// Takes the element that came first out of the queue.
        ///
        /// @return The element, moved out.
        /// @pre The queue is not empty.
        [[nodiscard]] T pop_front()
        {
            DCHECK(!is_empty()) << "called `BoundedQueue::pop_front` on a queue that holds no element";

            std::optional<T>& first = slot(first_);
            DCHECK(first.has_value()) << "the slot of the first of " << size_ << " elements should hold one";
            T element = std::move(*first);
            first.reset();
            first_ = place_of(1);
            --size_;
            return element;
        }

    private:
        /// The slot `offset` places behind the first element, the slots taken as a ring.
        ///
        /// @param offset The number of slots behind the first.
        /// @return The place of the slot among the slots; 0 where the queue has no slot.
        /// @pre `offset <= capacity()`.
        [[nodiscard]] std::size_t place_of(const std::size_t offset) const
        {
            DCHECK(offset <= slots_.size()) << "called `BoundedQueue::place_of` with offset " << offset << " past the "
                                            << slots_.size() << " slots";

            // `first_` lies below the count of slots and `offset` at most at it, so one step back reaches the ring;
            // a queue with no slot has only place 0.
            const std::size_t place = first_ + offset;
            return place >= slots_.size() ? place - slots_.size() : place;
        }

        /// The slot at `place`.
        ///
        /// @param place The place of the slot among the slots.
        /// @return The slot, which holds an element or none.
        /// @pre `place < capacity()`.
        [[nodiscard]] std::optional<T>& slot(const std::size_t place)
        {
            DCHECK(place < slots_.size())
                << "called `BoundedQueue::slot` with place " << place << " of " << slots_.size() << " slots";

            return slots_[place];
        }

        /// The room: one slot per element the queue can hold, taken as a ring. The slots from `first_` on, `size_` of
        /// them, hold the elements in the order they came; every other slot holds none.
        std::vector<std::optional<T>> slots_;

        /// The place of the slot of the element that came first; below `capacity()`, or 0 where that is 0.
        std::size_t first_ = 0;

        /// The number of elements held.
        std::size_t size_ = 0;
    };
} // namespace exelix

#endif // EXELIX_CONTAINER_BOUNDED_QUEUE_H_964E593D_E19B_4524_A4D9_1ADC8ED0ADC7
