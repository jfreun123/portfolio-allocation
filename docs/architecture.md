# How the code is organized

Written by `scripts/components.py write`. Do not edit it by hand.

A component is a header and its source file, and a package is a folder of them. A component's level is 1 when it
uses no other, and otherwise one more than the highest it uses. Nothing depends on anything in a circle, which the
tests check, so any component can be read and tested with only the levels below it.

Arrows point at what a package uses. One that follows from the others is left out.

```mermaid
graph TD
    app["app"]
    app_life["app/life"]
    bench["bench"]
    capi["capi"]
    cli["cli"]
    core["core"]
    dod["dod"]
    import["import"]
    oop["oop"]
    synthetic["synthetic"]
    app --> dod
    app_life --> app
    bench --> dod
    bench --> synthetic
    capi --> app_life
    cli --> app
    dod --> oop
    import --> core
    oop --> import
    synthetic --> oop
```

## core

| Level | Component | What it is for |
| ---: | --- | --- |
| 1 | `csv` | Minimal CSV reader |
| 1 | `date` | A calendar day, written and read as YYYY-MM-DD. |
| 1 | `lists` | Lists of names kept in the order they were first seen, and the size of a number whatever its sign. |
| 1 | `log` | One log for the whole engine. |
| 1 | `money` | Fixed-point money types. |
| 1 | `tax_type` | How an account is taxed |

## import

| Level | Component | What it is for |
| ---: | --- | --- |
| 2 | `positions` | Broker-neutral shape of a positions export |
| 3 | `fidelity` | Reader for Fidelity's "Portfolio_Positions" CSV export. |
| 3 | `generic` | Reader for the neutral positions format, the one every other source can be converted to. |
| 3 | `schwab` | Reader for Schwab's "All-Accounts-Positions" CSV export. |
| 4 | `parse_export` | Reads any export this program knows. |

## oop

| Level | Component | What it is for |
| ---: | --- | --- |
| 1 | `category_scheme` | The list of allocation categories, in display order. |
| 2 | `holding` | Object-oriented baseline engine. |
| 3 | `account` | One account at a broker and the holdings in it. |
| 4 | `portfolio` | Every account on one day. |
| 5 | `allocation` | Rollups of a portfolio's value along one dimension. |
| 5 | `diff` | What changed between two snapshots, holding by holding. |
| 5 | `loader` | Builds a Portfolio from CSV tables and rejects anything inconsistent |
| 6 | `import` | Turns a broker's positions export into a snapshot. |
| 6 | `reconcile` | Reconciliation is a review of everything that differs between two snapshots, one security at a time. |

## dod

| Level | Component | What it is for |
| ---: | --- | --- |
| 2 | `snapshot` | Data-oriented engine, part two |
| 2 | `universe` | Data-oriented engine, part one |
| 5 | `convert` | Turns a Portfolio into the data-oriented snapshot that holds the same thing. |
| 6 | `ops` | Data-oriented engine, part three |

## synthetic

| Level | Component | What it is for |
| ---: | --- | --- |
| 5 | `generate` | Deterministic made-up portfolios, large enough for layout to matter. |

## app

| Level | Component | What it is for |
| ---: | --- | --- |
| 1 | `backup` | backup copies the data files (not earlier backups, reference files or reports) into a timestamped folder and keeps the newest backups_to_keep. |
| 2 | `benchmark` | What the same money would have done in an index fund. |
| 2 | `benefits` | What Social Security would pay, by the 2026 formula. |
| 2 | `history` | Keeping transactions for longer than the source does. |
| 2 | `labels` | The label of a security and the tax type of an account, as the owner sets them. |
| 2 | `profile` | The date of birth, kept in profile.csv (item, value), and the age it gives. |
| 2 | `sources` | Where each account's data came from, when, and the total the broker reported are recorded per snapshot in sources/YYYY-MM-DD.csv (account, source, reported_total, as_of) when a snapshot is imported. |
| 2 | `transactions` | Everything the brokers say happened, from history/transactions.csv |
| 3 | `tax` | What is left of a year's pay in New York City, by the 2026 rules. |
| 6 | `contributions` | What was put into each account each month, and what the holdings paid out. |
| 7 | `comparison` | What changed between two snapshots, in numbers and in words. |
| 7 | `ledger` | The transactions and every real snapshot, read together and made to agree. |
| 7 | `reviews` | What the owner says a change between two snapshots was, one row a change in reconciliations/YYYY-MM-DD.csv. |
| 7 | `verify` | verify_against compares a stored snapshot with a broker export obtained some other way, position by position. |
| 8 | `distributions` | distributions lists what each holding paid between two dates |
| 8 | `earnings` | What each holding earned between two dates. |
| 8 | `import_file` | Reads a broker's export into the data folder as a snapshot. |
| 8 | `rebuild` | What was held on any date, worked out backwards from the latest real snapshot. |
| 9 | `gains` | gains answers "what did each account and each label earn" over the last month, three months, six months, year to date (from the close of 31 December) and year, for as far back as the history reaches. |
| 9 | `history_check` | As a check on the transaction history, each earlier real snapshot is also rebuilt the same way; any share count or cash balance that does not come back to what was actually held is reported as a mismatch. |
| 9 | `performance` | How the whole portfolio did over time, one entry in every list per date. |
| 9 | `swings` | swings splits how much the whole portfolio's weekly return varied between the holdings and labels that made it vary. |
| 9 | `year_facts` | year_facts gives, for every calendar year the history covers from its first day, what the yearly review (years.hpp) fills in |
| 10 | `audit` | Accuracy checks. |
| 10 | `estimate` | Estimated weekly snapshots for the gaps between real ones. |
| 10 | `years` | The yearly review |

## bench

| Level | Component | What it is for |
| ---: | --- | --- |
| 7 | `main` | Times the object-oriented engine against the data-oriented one on a synthetic portfolio and checks that they produce the same answers. |

## app/life

| Level | Component | What it is for |
| ---: | --- | --- |
| 2 | `items` | What a row of life.csv may hold |
| 4 | `life` | The words the rest of the planner speaks |
| 5 | `recheck` | A second working-out of a plan, to catch mistakes in the first. |
| 5 | `stages` | Splits a path into stretches of years with the same budget. |
| 5 | `templates` | The kinds of decision that can be added, with the words that explain each and the changes it starts with. |
| 6 | `amounts` | The amounts a plan is made of, looked up by name. |
| 7 | `teaching` | What teaching in New York City pays beyond the first year |
| 8 | `path` | The decisions that are on, in order, and the questions the rest of the plan asks about them |
| 9 | `file` | life.csv on disk and what its rows say. |
| 9 | `home` | A home bought by a decision, year by year |
| 9 | `kids` | The kids of a decision, kids_apart years between one and the next, and what each costs as they grow up. |
| 9 | `social_security` | Fills in what Social Security pays each person, from the pay they have on a path between now and the age it is claimed. |
| 10 | `checks` | Finds plans that do not make sense, in plain words for the person to read. |
| 10 | `defaults` | Works out every amount nobody typed. |
| 10 | `edit` | Changes to the plan in life.csv, one row at a time. |
| 10 | `walk` | Lives a path out one year at a time, from now to its last age. |
| 11 | `timing` | When each decision starts and ends, and the path that follows from it. |
| 11 | `today` | Where a plan starts |
| 12 | `retire` | Finds the first age a decision that sets pay, such as retiring, could start with the money lasting to long_life, or end_age if that is later. |
| 13 | `actions` | What something done now changes later. |
| 13 | `changes` | What each bet and each part of Plan B does to a plan. |
| 13 | `replay` | The plan again with markets that rise and fall as they really did. |
| 14 | `outcome` | How a whole plan turns out, starting from the plan as it was read. |
| 15 | `standing` | Which ticks matter next to each other. |
| 16 | `bets` | What the plan takes for granted, and what happens when it turns out worse or better. |
| 17 | `work_out` | A plan worked out from start to end. |
| 18 | `plans` | Plans kept to compare with the one being edited. |
| 18 | `track` | What really happened next to what the plan would have expected. |

## cli

| Level | Component | What it is for |
| ---: | --- | --- |
| 11 | `main` | Command-line front end for the engine. |

## capi

| Level | Component | What it is for |
| ---: | --- | --- |
| 2 | `json` | Just enough JSON writing for the C interface |
| 11 | `history_json` | What happened over time, as JSON for the front end. |
| 11 | `portfolio_json` | One snapshot and how it differs from an earlier one, as JSON for the front end. |
| 19 | `life_json` | A plan as the JSON document pf_life returns. |
| 20 | `portfolio_c` | C interface to the portfolio engine, for the Swift app. |
