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
/// The executions a test runs its work on: `Executions`, the serial one and one on a pool of each size of
/// `kPoolSizes`.
///
/// What the library promises holds wherever work runs, so a test of it makes one `Executions` and runs its body on
/// each. The pools are of one thread, which is the caller alone; of two, the smallest that runs two pieces at a time;
/// and of eight.
///
/// The file uses `attributes.h`, `execution.h`, `thread_count.h` and `thread_pool.h` of the library. Tests and
/// benchmarks use it.

#ifndef EXELIX_TESTING_EXECUTIONS_H_F5A53818_B746_442C_859B_31D9348CDBFA
#define EXELIX_TESTING_EXECUTIONS_H_F5A53818_B746_442C_859B_31D9348CDBFA

#include <array>
#include <cstddef>
#include <span>
#include <utility>

#include "exelix/base/attributes.h"
#include "exelix/parallel/execution.h"
#include "exelix/pool/thread_count.h"
#include "exelix/pool/thread_pool.h"

namespace exelix::testing
{
    /// The numbers of threads of the pools a test runs on.
    inline constexpr std::array<std::size_t, 3> kPoolSizes{1, 2, 8};

    /// The serial execution and one execution on a pool of each size of `kPoolSizes`, with the pools.
    ///
    /// Neither copyable nor movable: the executions point to the pools it holds.
    class Executions
    {
    public:
        /// Starts the pools.
        Executions()
            : Executions(std::make_index_sequence<kPoolSizes.size()>{})
        {
        }

        /// Not copyable: the executions point to the pools it holds.
        Executions(const Executions&) = delete;

        /// Not copyable: the executions point to the pools it holds.
        ///
        /// @return This object.
        Executions& operator=(const Executions&) = delete;

        /// Not movable: the executions point to the pools it holds.
        Executions(Executions&&) = delete;

        /// Not movable: the executions point to the pools it holds.
        ///
        /// @return This object.
        Executions& operator=(Executions&&) = delete;

        /// Joins the threads of the pools.
        ~Executions() = default;

        /// The executions: the serial one first, then one per pool, in the order of `kPoolSizes`.
        ///
        /// @return The executions, lent for as long as this object lives.
        [[nodiscard]] std::span<const Execution> all() const EXELIX_LIFETIME_BOUND
        {
            return all_;
        }

    private:
        /// Starts the pool at each of `kPlaces` of `kPoolSizes`.
        ///
        /// @tparam kPlaces The places of `kPoolSizes`, each once and in order.
        template<std::size_t... kPlaces>
            requires(sizeof...(kPlaces) == kPoolSizes.size())
        explicit Executions(const std::index_sequence<kPlaces...> /*places*/)
            : pools_{ThreadPool(ThreadCount::of(kPoolSizes[kPlaces]))...}
            , all_{Execution::serial(), Execution::on(pools_[kPlaces])...}
        {
        }

        /// The pools, in the order of `kPoolSizes`.
        std::array<ThreadPool, kPoolSizes.size()> pools_;

        /// The serial execution, then one on each pool.
        std::array<Execution, kPoolSizes.size() + 1> all_;
    };
} // namespace exelix::testing

#endif // EXELIX_TESTING_EXECUTIONS_H_F5A53818_B746_442C_859B_31D9348CDBFA
