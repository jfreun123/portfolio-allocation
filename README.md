# Portfolio

[![CI](https://github.com/jfreun123/portfolio-allocation/actions/workflows/ci.yml/badge.svg)](https://github.com/jfreun123/portfolio-allocation/actions/workflows/ci.yml)

An allocation tracker for several brokerage accounts: import positions exports, see holdings and
allocation in one place, review what changed since the last snapshot, and share a PDF.

The engine is C++23 and exists twice, on purpose: an object-oriented version (`src/oop`) and a
data-oriented version (`src/dod`) that the tests hold to identical results and the benchmark compares.

## Layout

- `src/core` money, dates, CSV, log
- `src/oop` object-oriented engine: holdings, rollups, diff, reconcile, import
- `src/dod` data-oriented engine: interned ids, struct-of-arrays snapshots, merge-join diff
- `src/import` Schwab and Fidelity export readers, and the neutral positions format
- `src/app` what the front ends share: history, returns, importing, backups, checks
- `src/app/life` the planner, one component a step
- `src/capi` the C interface the Mac app calls: it turns answers into JSON and works nothing out
- `src/cli`, `src/bench` command-line tool and benchmark
- `app` SwiftUI Mac app. `app/Life` is the six planning screens: plain logic in `LifePlan`, `LifeBudget` and `HomeSums`, one view
  a file for the rest
- `samples` made-up data; real data lives in `data/`, which git ignores

## Build

    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build
    ctest --test-dir build
    ./scripts/test-app.sh
    ./build/portfolio_bench

    ./scripts/make-app.sh
    open Portfolio.app

## How the code is organized

[docs/architecture.md](docs/architecture.md) lists every component, what it is for and what it rests on. It follows John
Lakos: a component is a header and its source, each has a level, and nothing depends on anything in a circle.

    ./scripts/check-fill.py DATA_DIR  # screens that leave the right side empty
    ./scripts/check-stable.py DATA_DIR # controls that move when you click or type
    ./scripts/components.py check     # also part of ctest
    ./scripts/components.py write     # after adding or moving a component
    ./scripts/docs.sh                 # browsable pages with diagrams, in build/docs/html
    ./scripts/sanitize.sh             # the tests again, watching for memory, undefined behavior and thread mistakes

sanitize.sh takes `address`, `undefined` or `thread` to run only one. Apple's address and
thread checkers fail on some versions of macOS 26, even on an empty program. A newer Clang works, and the script uses it if it is there:
`CONDA_SUBDIR=osx-arm64 conda create -n asan -c conda-forge clang clangxx compiler-rt`. GitHub runs the tests, the structure check and all three on every push and pull request
(`.github/workflows/ci.yml`).

docs.sh needs Doxygen and Graphviz: `conda create -n doxygen -c conda-forge doxygen graphviz`, or any on the path.

## Command line

    ./build/portfolio import data <schwab-or-fidelity-export.csv>
    ./build/portfolio show data
    ./build/portfolio diff data
    ./build/portfolio reconcile data
    ./build/portfolio audit data
    ./build/portfolio verify data <schwab-or-fidelity-export.csv>

## Getting positions in

- Drag a Schwab or Fidelity positions export onto the app, or use `portfolio import`.
- Sync in the app pulls every brokerage connected to a SnapTrade personal account. The client ID and
  consumer key are kept in the macOS Keychain; each SnapTrade account is matched to one of yours once.
- Anything else can be written as a positions file (`samples/exports/generic-positions.csv`):
  `date, account, broker, symbol, description, shares, price, value, cost_basis`.
- An import never stops on something new: unknown accounts are added with an unknown tax type and
  unknown symbols are filed as Uncategorized, and both are reported.

## Accuracy

- `portfolio audit data` runs every check that can be made from the data alone: totals add up along
  every dimension, the two engines agree on every total and change, changes add up to the difference
  between snapshots, gains add up to what the portfolio earned, each account matches the total its broker
  reported, no holding is missing from the weekly history, and nothing moved implausibly. A price drop and
  extra shares that a distribution explains are recognised and reported.
  The app runs the same audit on every snapshot and shows the result in the header and on the Accuracy
  screen.
- `portfolio verify data <export.csv>` compares a stored snapshot with a broker's own export, position
  by position, without importing it.

## Weekly history

- The app's "Build or refresh weekly history" fetches a year of transactions from SnapTrade and daily
  public prices, writes them to `history/`, and rebuilds an estimated snapshot for every Friday into
  `estimates/`. `portfolio estimates data <start>` reruns the rebuild from the files already fetched.
- Each refresh fetches the last year and merges it into `history/transactions.csv`; older rows are kept, so
  the history grows past what the broker still sends. Backups include it.
- Each week is rebuilt by starting from the latest real snapshot and undoing every later transaction.
  Earlier real snapshots are rebuilt the same way as a check; any share count or cash balance that does
  not come back exactly is reported.
- Estimates only feed the Over time charts. Reviews and accuracy checks use real snapshots only.
- Broker quirks are recognised without setup, and each is reported: a plan's internal fund code is
  matched to the holding it always traded at the price of; a fund exchanged into another takes its
  successor's label; a symbol that only trades at $1.00 is treated as cash; and at import, a new symbol
  replacing a holding with the same share count and a similar price is recorded as a ticker change.

## Returns, gains and comparisons

- Put in vs earned splits the change in value into money put in, dividends and interest, and price moves, and
  gives two returns: time-weighted (how the investments did) and dollar-weighted (what the dollars earned).
- The same starting value and deposits are replayed into index funds from `history/benchmarks.csv`
  (dividend-adjusted prices), so the portfolio can be compared with them over the same dates.
- Put in vs earned can cover any of the Gains periods or all history. A period starts on the same exact date as on
  Gains, so the dollars earned are the same on both. The PDF covers one year.
- Below it, risk compares volatility, worst drop, Sharpe, Sortino and beta with the same funds, from Friday-to-Friday
  returns over periods of about six months or longer. The risk-free rate is a Treasury bill fund (BIL).
- Where your swings come from splits the variation in those returns by label and holding, next to how much of the
  money each held. The shares add up to 100%.
- Gains shows what each account and each label earned over the last month, three months, six months, year to date and year.
  The rows add up to exactly what the whole portfolio earned, and each opens to show its holdings. The PDF
  has the same tables on its second page.
- The audit accepts a share count that differs from a snapshot by exactly the transactions dated that
  snapshot's own day, and reports it as a late posting.

## Yearly review and planning

- Yearly review keeps one row a year. Income, expenses and notes are typed; contribution, broker return and net worth
  are filled in from the data for years it covers, and a typed figure always wins.
- The sidebar follows the questions. How am I investing? holds the portfolio. Where am I going? has What I want (the
  plan), What I can do today (what spending, saving or earning a little more now changes, in months and dollars), Is it
  reasonable? (which single setbacks the goal survives) and What could change it (bets ranked by how far they move retiring).
- What I want starts from one question: where do I end up if nothing changes? Each decision that is switched on forks the path
  at its age and answers it again. A decision is a set of changes to pay, expenses, growth, one-off amounts or a home,
  so new ones need no code. For one that changes pay, such as retiring, it also finds the earliest age your money lasts.
- "Fill in from YNAB" replaces the expenses with the average of the last 12 full months. It needs a YNAB personal access
  token, which is kept in the Keychain, and only makes GET requests. Card payments are left out, and you confirm which
  categories are saving rather than spending. `--render-screens DIR --ynab-fixture DIR` tries it with saved replies.
- It uses the same growth every year, typed with inflation included, and shows every result in today's money, or in the actual dollars of each year with one switch. Retirement accounts are spent last and
  lose tax and, before 60, a penalty; every budget cost rises with prices and creeps up while working.
- The screen leads with the earliest age to retire. A decision shows its own numbers, then a budget with every cost at that age: type one to change it, or leave it to carry on.
- Growth, and the size of the fall in the crash bet, follow the share held in stocks unless typed in.
- Work, family, health and what money does are bets. `src/app/life/bets.hpp` works the plan out again with each one gone worse or
  better, and with all the ticked ones at once. The budget and the years below follow what is ticked. A job or a home can also start once enough is saved (`src/app/life/timing.hpp`), so it moves by itself.
  Each bet edits a plan in `changes.hpp`, `outcome.hpp` says how a plan turns out, and `standing.hpp` finds which ticks cancel
  each other by working the plan out both ways, so a new bet needs no rules of its own.
- Pay is typed as a yearly total before tax. `src/app/tax.hpp` works out what is left in New York City by the 2026 rules,
  on this machine, and works a total back from take-home pay when only that is known.
- Budget at each stage opens to every cost. Year by year, closed at first, splits each year into take-home pay, housing, other costs and what is saved. An amount to
  leave behind holds back the earliest age to retire until that much is left, a home included.
- With a mortgage, interest on up to $750,000 of it lowers federal tax when that beats the standard deduction. State and
  city tax are left as they are. A home that costs more or less moves its taxes and fees with it.
- You have one job at a time: each lasts until the next one starts, or until you retire.
- Retiring has its own budget. While kids' costs last, they come first.
- Social Security is worked out from the pay on the path (`src/app/benefits.hpp`), less a cut you can change.
- Getting married adds a partner's pay with taxes filed together. Their jobs start, change and stop on their own, not with yours.
  Marrying starts a budget for two that later budgets build on, so their pay is extra, in its own column.
- **Your budget at each stage** splits the path wherever pay or a cost moves. Open a stage to see money in by
  source, every cost, what changed, and which decision set it. The second working-out checks that both lists add up.
- Kids' costs follow their ages: daycare, then school with after-school and camps, then college, for as many kids as you say, as far apart as you say. Costs
  nobody typed, such as rent and food, follow how many there are.
- **What could change it** lets you tick what goes wrong or right, a crash included, and what you would do about it. The
  answer, the budget at each stage and the chart follow what is ticked. The plan itself does not change.
- Teaching follows New York City's pay schedule and earns a Tier 6 pension (`src/app/life/teaching.hpp`), and a home can be sold
  later, after costs, the mortgage and tax (`src/app/life/home.hpp`).
- `src/app/life/replay.hpp` retires into every year since 1928 and counts how often the money lasts. Real returns are levelled to the
  average the plan expects, so only their order is real.
- `src/app/life/track.hpp` puts what was really saved and earned next to what the plan expects.
- `src/app/life/plans.hpp` keeps versions of the plan in `plans/` and compares them side by side.
- `src/app/life/work_out.cpp` is the list of steps that work a plan out. Each step is a small file in `src/app/life` with its own
  tests.
- `src/app/life/recheck.hpp` works every plan out a second way, sharing only the tax code, and the screen says if the two
  ever disagree. The tests compare them on hundreds of random plans.
- `src/app/life/checks.hpp` points out plans that make no sense, such as two jobs at the same age, and years that cost more
  than they bring in. It never changes the numbers.
- Dollar boxes add commas as you type, and take `500k` or `1.5m`.
- Every box has a default, shown in grey: YNAB for the budget, the last year of contributions for the 401(k). Typing
  overrides it, and clearing the box brings it back.

## Data folder

- `accounts.csv` account, broker, tax_type, import_name
- `categories.csv` category, group, asset_class
- `securities.csv` symbol, category, note, formerly, import_symbol
- `snapshots/YYYY-MM-DD.csv` one holdings file per date
- `reconciliations/YYYY-MM-DD.csv` account, symbol, event, note
- `sources/YYYY-MM-DD.csv` account, source, reported_total, as_of
- `yearly.csv` year, income, expenses, contribution, performance, outside, net_worth, notes
- `life.csv` kind, name, item, value (described in `src/app/life/life.hpp`)
- `profile.csv` item, value (date of birth, for the current age in the plan)
- `history/transactions.csv` date, account, symbol, type, units, amount, description
- `history/prices.csv` symbol, date, price
- `history/benchmarks.csv` symbol, name, date, price
- `estimates/YYYY-MM-DD.csv` rebuilt weekly snapshots, same format as real ones

## Log

The app writes what it does to `~/Library/Logs/Portfolio/portfolio.log`: which part of a plan changed, how long it took to
work out, and why anything failed. It leaves out the amounts. Help, then Show Log, opens the folder.
