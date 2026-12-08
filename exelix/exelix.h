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
/// exelix: where work runs, and how workers take turns.
///
/// This header is the map of the library and the one header a user includes. It includes the headers of what the
/// library lends, which are the lent file set of the build, and nothing else. Every name of the library is declared in
/// the namespace `exelix`, whatever folder its header stands in, so a header is interface exactly where this file
/// includes it. A header of the implementation set, such as `attributes.h`, is no interface, though its names stand
/// beside the library's: this file does not include it, and the lent headers include it only for what they use.
///
/// It lends: a value on lines of the cache of its own, `base/cache_padded.h`; the threads work runs on: how many,
/// `pool/thread_count.h`, and the pool that owns them, `pool/thread_pool.h`; the loops: what a loop walks and the work
/// on it, `parallel/column.h`, the split of a run of indices into parts, `parallel/partition.h`, and where work runs,
/// on the calling thread or on a pool, with the loop over indices, over the items of one or more columns and over their
/// parts, the reduction over their parts, and the join, `parallel/execution.h`; and the workers that take turns: a
/// worker's id, `turns/worker_id.h`, what a worker answers in its exchange and how a run ends, `turns/status.h`, the
/// order of the exchanges, `turns/schedule.h`, the bound on busy turns every run carries, `turns/busy_turn_bound.h`,
/// what every worker does first, `turns/opening.h`, what a step is handed, `turns/turn.h`, and the run itself,
/// `turns/workers.h`.

/// @mainpage exelix
///
/// Where work runs, and how workers take turns, for C++23: loops and joins that run on the calling thread or on a pool
/// of threads the program owns, and workers that step side by side and exchange one at a time, in an order that is the
/// same on every run where the program asks for that.
///
/// A program includes one header, `exelix/exelix.h`. Start at `exelix::Execution`, in `exelix/parallel/execution.h`,
/// for loops, and at `exelix::Workers`, in `exelix/turns/workers.h`, for workers: every member is declared there with
/// its contract, and each `@pre` is a condition a build with assertions checks. This reference is generated from the
/// headers and says what each type and function guarantees; it shows what `exelix/exelix.h` lends and nothing of
/// the implementation.
///
/// The pages of the repository go further:
///
/// - [Getting started](https://github.com/FelixKahle/exelix/blob/main/docs/getting-started.md), the tutorial: a
///   first loop, from an empty folder to a program that runs.
/// - [The documentation](https://github.com/FelixKahle/exelix/blob/main/docs/README.md), the map of the pages.
/// - The guides by task: [loops](https://github.com/FelixKahle/exelix/blob/main/docs/guides/loops.md),
///   [reductions](https://github.com/FelixKahle/exelix/blob/main/docs/guides/reductions.md),
///   [joins](https://github.com/FelixKahle/exelix/blob/main/docs/guides/joins.md),
///   [workers](https://github.com/FelixKahle/exelix/blob/main/docs/guides/workers.md),
///   [threads and pools](https://github.com/FelixKahle/exelix/blob/main/docs/guides/pools.md) and
///   [troubleshooting](https://github.com/FelixKahle/exelix/blob/main/docs/guides/troubleshooting.md).
/// - [Preconditions](https://github.com/FelixKahle/exelix/blob/main/docs/reference/preconditions.md), every
///   condition a call takes as given in a release build.
/// - [The design](https://github.com/FelixKahle/exelix/blob/main/docs/explanation/design.md), why the library is as
///   it is.

/// @namespace exelix
/// Every name of the library: the pool and its count of threads, the execution with its loops, its reductions and
/// its join, and the workers that take turns. A program includes `exelix/exelix.h` and finds them all here.

#ifndef EXELIX_EXELIX_H_14295E47_D3F7_4B6C_A9B6_9756400DC063
#define EXELIX_EXELIX_H_14295E47_D3F7_4B6C_A9B6_9756400DC063

#include "exelix/base/cache_padded.h"     // IWYU pragma: export
#include "exelix/parallel/column.h"       // IWYU pragma: export
#include "exelix/parallel/execution.h"    // IWYU pragma: export
#include "exelix/parallel/partition.h"    // IWYU pragma: export
#include "exelix/pool/thread_count.h"     // IWYU pragma: export
#include "exelix/pool/thread_pool.h"      // IWYU pragma: export
#include "exelix/turns/busy_turn_bound.h" // IWYU pragma: export
#include "exelix/turns/opening.h"         // IWYU pragma: export
#include "exelix/turns/schedule.h"        // IWYU pragma: export
#include "exelix/turns/status.h"          // IWYU pragma: export
#include "exelix/turns/turn.h"            // IWYU pragma: export
#include "exelix/turns/worker_id.h"       // IWYU pragma: export
#include "exelix/turns/workers.h"         // IWYU pragma: export

#endif // EXELIX_EXELIX_H_14295E47_D3F7_4B6C_A9B6_9756400DC063
