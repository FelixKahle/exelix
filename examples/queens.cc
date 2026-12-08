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

// A tree search whose searchers hand each other work: the ways to set eight queens on a chessboard so that no two
// attack each other, counted by four searchers.
//
// A node of the tree is a placement of queens in the first rows of the board, one per row, no two attacking each
// other. Its children set a queen in the next row. The root is the empty board; a node with eight queens is a
// solution. The tree has 2057 nodes, the root included, and 92 of them are solutions.
//
// Each searcher keeps a stack of open nodes of its own and, in a step, visits up to 32 of them, the deepest first,
// alone. Only the first searcher starts with a node, the root. What the searchers share is a board of spare nodes
// and the counts. In its exchange a searcher adds its counts to the board. Then, if it has no node left, it takes
// a spare one, and rests if there is none; if it has more than one, it gives its oldest to the spares, as long as
// the spares are fewer than the searchers. A searcher that goes on with spare nodes on the board rouses the
// searchers that rest, which take them in their next exchange. When every searcher rests, no node is open anywhere,
// and the run is over.
//
// The search is run under both schedules. Every node is visited once whichever searcher visits it, so both runs
// count 2057 nodes and 92 solutions; who visits how many differs, and under the opportunistic schedule from run to
// run.
//
// It shows workers that rest and are roused, the three answers busy, rouse and idle, and a run that ends because no
// worker has work.

#include <array>
#include <cstddef>
#include <iostream>
#include <string_view>
#include <vector>

#include "absl/log/check.h"

#include "exelix/exelix.h"

namespace
{
    constexpr std::size_t kSize = 8;
    constexpr std::size_t kSearchers = 4;
    constexpr std::size_t kNodesPerStep = 32;

    bool expect(const bool holds, const std::string_view what)
    {
        if (!holds)
        {
            std::cerr << "wrong answer: " << what << '\n';
        }
        return holds;
    }

    // Queens in the first `rows` rows of the board, the queen of row `r` in column `columns[r]`, no two attacking
    // each other.
    struct Placement
    {
        std::array<std::size_t, kSize> columns{};
        std::size_t rows = 0;
    };

    // Whether a queen in the next row of `placement`, in column `column`, is attacked by none of its queens.
    bool fits(const Placement& placement, const std::size_t column)
    {
        for (std::size_t row = 0; row < placement.rows; ++row)
        {
            DCHECK(row < placement.columns.size()) << "a placement has no row " << row << " of " << kSize;
            const std::size_t other = placement.columns[row];
            const std::size_t distance = placement.rows - row;
            if (other == column || other + distance == column || column + distance == other)
            {
                return false;
            }
        }
        return true;
    }

    // A searcher: its open nodes, the deepest last, and what it counted since its last exchange.
    struct Searcher
    {
        std::vector<Placement> open;
        std::size_t visited = 0;
        std::size_t solutions = 0;
    };

    // What the searchers share: the spare nodes, and the counts of all of them.
    struct Board
    {
        std::vector<Placement> spare;
        std::size_t visited = 0;
        std::size_t solutions = 0;
    };

    void search(Searcher& searcher, const exelix::Turn& /*turn*/)
    {
        for (std::size_t visit = 0; visit < kNodesPerStep && !searcher.open.empty(); ++visit)
        {
            const Placement placement = searcher.open.back();
            searcher.open.pop_back();
            ++searcher.visited;
            if (placement.rows == kSize)
            {
                ++searcher.solutions;
                continue;
            }

            for (std::size_t column = 0; column < kSize; ++column)
            {
                if (fits(placement, column))
                {
                    // A placement with a free row is no solution, which the visit above sets apart.
                    Placement child = placement;
                    DCHECK(child.rows < child.columns.size()) << "a placement of " << child.rows << " queens is full";
                    child.columns[child.rows] = column;
                    ++child.rows;
                    searcher.open.push_back(child);
                }
            }
        }
    }

    exelix::Status share(Searcher& searcher, const exelix::WorkerId /*worker*/, Board& board)
    {
        board.visited += searcher.visited;
        board.solutions += searcher.solutions;
        searcher.visited = 0;
        searcher.solutions = 0;

        if (searcher.open.empty())
        {
            if (board.spare.empty())
            {
                return exelix::Status::kIdle;
            }
            searcher.open.push_back(board.spare.back());
            board.spare.pop_back();
        }
        else if (searcher.open.size() > 1 && board.spare.size() < kSearchers)
        {
            board.spare.push_back(searcher.open.front());
            searcher.open.erase(searcher.open.begin());
        }

        return board.spare.empty() ? exelix::Status::kBusy : exelix::Status::kRouse;
    }

    // What a search left: how the run ended, and the counts.
    struct Search
    {
        exelix::End end;
        std::size_t visited;
        std::size_t solutions;
    };

    Search count_solutions(const exelix::Workers workers)
    {
        std::vector<Searcher> searchers(kSearchers);
        searchers.front().open.push_back(Placement{});
        Board board;
        // A searcher answers busy or rouse only with a node of its own, which its next step visits, and the tree has
        // 2057 nodes: the bound is far above what the search needs.
        const exelix::End end =
            workers.run(searchers, board, exelix::BusyTurnBound::of(100'000), exelix::Opening::kStep, search, share);
        return Search{
            .end = end,
            .visited = board.visited,
            .solutions = board.solutions,
        };
    }

    bool is_complete(const Search& search)
    {
        return search.end == exelix::End::kExhausted && search.visited == 2057 && search.solutions == 92;
    }
} // namespace

int main()
{
    exelix::ThreadPool pool(exelix::ThreadCount::of(4));
    const exelix::Execution execution = exelix::Execution::on(pool);

    const Search in_rounds = count_solutions(exelix::Workers(execution, exelix::Schedule::kDeterministic));
    const Search first_come = count_solutions(exelix::Workers(execution, exelix::Schedule::kOpportunistic));

    std::cout << "in rounds: " << in_rounds.solutions << " solutions in " << in_rounds.visited << " nodes, "
              << in_rounds.end << '\n';
    std::cout << "first come, first served: " << first_come.solutions << " solutions in " << first_come.visited
              << " nodes, " << first_come.end << '\n';
    const bool correct = expect(is_complete(in_rounds), "in rounds, the search visits 2057 nodes and finds 92") &&
        expect(is_complete(first_come), "first come, first served, the search visits 2057 nodes and finds 92");
    return correct ? 0 : 1;
}
