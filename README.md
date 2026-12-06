# Order Book

A limit order book and matching engine in C++20. It supports limit orders, market orders and cancels with price-time priority, and processes about **15 million operations per second** on a realistic mixed workload. It is covered by a GoogleTest suite that also runs clean under AddressSanitizer and UBSan.

## What it does

- **Limit orders** match against the opposite side for as long as the price crosses. Any remainder rests in the book at its limit price.
- **Market orders** match at any price and never rest. Whatever can't be filled is dropped.
- **Cancels** remove a resting order by id. They return `false` if the id is unknown, already filled or already cancelled.
- **Queries:** best bid, best ask, total resting quantity at a price, and whether an id is resting.

### Matching rules

- **Price-time priority.** The best price fills first. Within a price level, orders fill in the order they arrived. A partially filled order keeps its place in the queue.
- **Trades happen at the resting order's price.** A buy at 105 that matches an ask at 100 trades at 100.
- **Ids are unique** among resting orders. A new order with a resting id is rejected.

## Design

```cpp
std::map<Price, std::list<Order>>                       asks;   // lowest price first
std::map<Price, std::list<Order>, std::greater<Price>>  bids;   // highest price first
std::unordered_map<std::int64_t, std::list<Order>::iterator> orders;  // id -> position in its queue
```

- **Price levels in a `std::map`.** Levels stay sorted, so the best bid or ask is always `begin()`. Bids use `std::greater`, so both sides share one matching loop. The limit check is the side's own comparator: `key_comp()(limit, levelPrice)`.
- **A FIFO queue per level in a `std::list`.** New orders go to the back and fills come off the front. List iterators stay valid when other orders are removed, which is what makes fast cancels possible.
- **An id → iterator index in an `std::unordered_map`.** A cancel jumps straight to the order's position in its queue, with no search.
- **Strong types.** `Price` and `Quantity` are separate classes that check their own invariants (price > 0, quantity ≥ 0), so they can't be mixed up or created invalid.

| Operation | Cost (P = number of price levels) |
|---|---|
| Best bid / best ask | O(1) |
| Add a resting order | O(log P) |
| Cancel | O(1) average to find the order, plus O(log P) to find its level |
| Each fill while matching | O(1) |
| Quantity at a price | O(log P + orders at that level) |

## Testing

There are 22 GoogleTest tests:

- an order resting on an empty book
- full fills, partial fills (on both the incoming and the resting side) and trading at the resting price
- sweeps across several price levels, tested separately on the buy and sell sides because they use different comparators
- FIFO order within a level, including a partial fill keeping its place
- a limit order that crosses some levels, then rests at its limit
- market orders: on an empty book, sweeping at any price, larger than the book, and with quantity 0
- cancels: resting, twice, unknown id, already filled, one of several at a level, the best level, and queue order after a cancel
- duplicate-id rejection for limit and market orders

The whole suite also passes in a Debug build with AddressSanitizer and UBSan enabled. The same sanitizers caught an undefined-behaviour bug in the benchmark's order generator: a negative `double` converted to `size_t`.

## Benchmark

**Workload.** 1,000,000 operations are generated in advance from a fixed seed, so every run is identical:

- 60% limit orders, 30% cancels, 10% market orders
- prices drawn from a normal distribution (mean 10,000, standard deviation 20), with asks offset 20 ticks above bids, so the book stays two-sided and crosses some of the time
- quantities uniform between 1 and 100
- cancels aimed at one of the last 1,000 limit orders; about a third succeed, because the rest have already been filled or cancelled

A warm-up of 10,000 operations runs on a separate book first. Throughput and latency are then measured in **separate runs**, each on a fresh book, so the cost of timing each order doesn't affect the throughput figure.

**Results.** Apple Silicon MacBook Air, AppleClang 21, Release build (`-O3`):

| Metric | Result |
|---|---|
| Throughput | **65.2 ns per operation** (about 15.3 million per second) |
| Median latency | 42 ns |
| p99 latency | 208 ns |
| p99.9 latency | 334 ns |

**A note on resolution.** On Apple Silicon, `std::chrono::steady_clock` ticks at 24 MHz, which is about 41.7 ns per tick. So per-order latencies are rounded to the nearest tick, and the 42 ns median really means "under one tick". The throughput figure doesn't have this limit, because it times all one million operations together. The p99 and p99.9 figures are several ticks long, so they are still meaningful. They mostly reflect memory allocation, since `std::list` allocates for every resting order.

## Building and running

Requires CMake 3.20+ and a C++20 compiler. GoogleTest is downloaded automatically.

```sh
cmake -B build
cmake --build build
./build/tests    # run the test suite
./build/bench    # run the benchmark
```

The build defaults to Release. For a sanitizer build:

```sh
cmake -B build-asan -DORDERBOOK_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build-asan
./build-asan/tests
```

## What I'd do next

- **Reduce allocations.** Replace `std::list` with a pool allocator or an intrusive or vector-based queue, then compare the p99 and p99.9 before and after.
- **Keep a running total per level**, so that quantity at a price becomes O(log P).
- **Modify and replace orders**, including the rule that increasing an order's size loses its queue priority.
- **Self-trade prevention**, so an order can't match against another order from the same owner.
