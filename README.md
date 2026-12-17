# Portfolio

An allocation tracker for several brokerage accounts: import positions exports, see holdings and
allocation in one place, review what changed since the last snapshot, and share a PDF.

The engine is C++23 and exists twice, on purpose: an object-oriented version (`src/oop`) and a
data-oriented version (`src/dod`) that the tests hold to identical results and the benchmark compares.

## Layout

- `src/core` money, dates, CSV
- `src/oop` object-oriented engine: holdings, rollups, diff, reconcile, import
- `src/dod` data-oriented engine: interned ids, struct-of-arrays snapshots, merge-join diff
- `src/import` Schwab and Fidelity export readers, and the neutral positions format
- `src/app`, `src/capi` operations shared by the front ends, and the C interface the Mac app calls
- `src/cli`, `src/bench` command-line tool and benchmark
- `app` SwiftUI Mac app
- `samples` made-up data; real data lives in `data/`, which git ignores

## Build

    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build
    ctest --test-dir build
    ./build/portfolio_bench

    ./scripts/make-app.sh
    open Portfolio.app

## Command line

    ./build/portfolio import data <schwab-or-fidelity-export.csv>
    ./build/portfolio show data
    ./build/portfolio diff data
    ./build/portfolio reconcile data

## Getting positions in

- Drag a Schwab or Fidelity positions export onto the app, or use `portfolio import`.
- Sync in the app pulls every brokerage connected to a SnapTrade personal account. The client ID and
  consumer key are kept in the macOS Keychain; each SnapTrade account is matched to one of yours once.
- Anything else can be written as a positions file (`samples/exports/generic-positions.csv`):
  `date, account, broker, symbol, description, shares, price, value, cost_basis`.
- An import never stops on something new: unknown accounts are added with an unknown tax type and
  unknown symbols are filed as Uncategorized, and both are reported.

## Data folder

- `accounts.csv` account, broker, tax_type, import_name
- `categories.csv` category, group, asset_class
- `securities.csv` symbol, category, note, formerly
- `snapshots/YYYY-MM-DD.csv` one holdings file per date
- `reconciliations/YYYY-MM-DD.csv` account, symbol, reason, amount, note
