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

// A race to the first result: four searchers look for a divisor of 10967535067, which is 104723 x 104729, the 9999th
// prime times the 10000th.
//
// The searchers share the odd candidates from 3 on between them: searcher `w` tries the candidates
// 3 + 2 (4k + w) for k = 0, 1, 2, ..., a thousand of them in each step. In its exchange a searcher that has found a
// divisor writes it down, if none is written yet, and stops the run; one that has not takes another turn. A step
// that finds the run halted gives up at once.
//
// 104723 is 3 + 2 (4 x 13090 + 0) and 104729 is 3 + 2 (4 x 13090 + 3): searcher 0 and searcher 3 each find a divisor
// in their fourteenth step, at the same k.
//
// - Under the deterministic schedule the exchanges of a round are made in the order of the searchers, so searcher 0
//   writes its divisor first, on every execution: the run finds 104723, found by searcher 0.
// - Under the opportunistic schedule the searcher whose fourteenth step ends first wins: the run finds 104723 or
//   104729, found by searcher 0 or searcher 3.
// - Under a bound of 20 busy turns, the run ends before any searcher is done: five rounds of four searchers use the
//   bound up, and the first answer of the sixth round is past it. No divisor is found.
//
// It shows workers, a step that polls its turn for the halt, an exchange that stops the run, the two schedules, the
// bound on busy turns, and the three ways a run ends.

#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <optional>
#include <string_view>

#include "exelix/exelix.h"

namespace
{
    constexpr std::uint64_t kNumber = 10'967'535'067;
    constexpr std::uint64_t kSmallDivisor = 104'723;
    constexpr std::uint64_t kLargeDivisor = 104'729;
    static_assert(kSmallDivisor * kLargeDivisor == kNumber);

    constexpr std::size_t kSearchers = 4;
    constexpr std::uint64_t kCandidatesPerStep = 1000;

    bool expect(const bool holds, const std::string_view what)
    {
        if (!holds)
        {
            std::cerr << "wrong answer: " << what << '\n';
        }
        return holds;
    }

    // A searcher: how many candidates it has tried, and the divisor it has found.
    struct Searcher
    {
        std::uint64_t tried = 0;
        std::optional<std::uint64_t> found;
    };

    // What the searchers share: the first divisor written down, and the searcher that wrote it.
    struct Result
    {
        std::optional<std::uint64_t> divisor;
        std::optional<exelix::WorkerId> finder;
    };

    void try_candidates(Searcher& searcher, const exelix::Turn& turn)
    {
        for (std::uint64_t attempt = 0; attempt < kCandidatesPerStep && !turn.is_halted(); ++attempt)
        {
            const std::uint64_t candidate = 3 + 2 * (kSearchers * searcher.tried + turn.worker().value());
            ++searcher.tried;
            if (kNumber % candidate == 0)
            {
                searcher.found = candidate;
                return;
            }
        }
    }

    exelix::Status report(const Searcher& searcher, const exelix::WorkerId worker, Result& result)
    {
        if (!searcher.found.has_value())
        {
            return exelix::Status::kBusy;
        }
        if (!result.divisor.has_value())
        {
            result.divisor = searcher.found;
            result.finder = worker;
        }
        return exelix::Status::kStop;
    }

    // What a race left: how it ended, and what the searchers wrote down.
    struct Race
    {
        exelix::End end;
        Result result;
    };

    Race race(const exelix::Workers workers, const exelix::BusyTurnBound busy_turn_bound)
    {
        std::array<Searcher, kSearchers> searchers{};
        Result result;
        const exelix::End end =
            workers.run(searchers, result, busy_turn_bound, exelix::Opening::kStep, try_candidates, report);
        return Race{
            .end = end,
            .result = result,
        };
    }

    void print(const std::string_view name, const Race& race)
    {
        std::cout << name << ": " << race.end;
        if (race.result.divisor.has_value() && race.result.finder.has_value())
        {
            std::cout << ", " << *race.result.finder << " found " << *race.result.divisor;
        }
        std::cout << '\n';
    }
} // namespace

int main()
{
    exelix::ThreadPool pool(exelix::ThreadCount::of(4));
    const exelix::Execution execution = exelix::Execution::on(pool);

    const Race in_rounds =
        race(exelix::Workers(execution, exelix::Schedule::kDeterministic), exelix::BusyTurnBound::of(1000));
    const Race first_come =
        race(exelix::Workers(execution, exelix::Schedule::kOpportunistic), exelix::BusyTurnBound::of(1000));
    const Race cut_short =
        race(exelix::Workers(execution, exelix::Schedule::kDeterministic), exelix::BusyTurnBound::of(20));

    print("in rounds", in_rounds);
    // Which of the two divisors the opportunistic race finds differs from run to run, so it is not printed.
    std::cout << "first come, first served: " << first_come.end << '\n';
    print("under a bound of 20 busy turns", cut_short);
    const bool correct = expect(in_rounds.end == exelix::End::kStopped && in_rounds.result.divisor == kSmallDivisor &&
                                    in_rounds.result.finder == exelix::WorkerId{0},
                                "in rounds, searcher 0 finds 104723") &&
        expect(first_come.end == exelix::End::kStopped &&
                   (first_come.result.divisor == kSmallDivisor || first_come.result.divisor == kLargeDivisor),
               "first come, first served, a searcher finds 104723 or 104729") &&
        expect(cut_short.end == exelix::End::kBoundPassed && !cut_short.result.divisor.has_value(),
               "under a bound of 20 busy turns the race ends with no divisor");
    return correct ? 0 : 1;
}
