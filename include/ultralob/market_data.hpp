#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ultralob/types.hpp"

namespace ultralob {

struct GeneratorConfig {
    std::size_t num_commands = 100'000;
    std::uint64_t seed = 42;
    Price start_price = to_fixed_price(100, 0);   // 100.0000
    Price tick_size = 100;                        // 0.0100
    int limit_pct = 75;                           // % New Limit Orders
    int market_pct = 5;                           // % New Market Orders
    int cancel_pct = 15;                          // % Cancel Orders (remainder = Modify)
    Quantity min_qty = 1;
    Quantity max_qty = 100;
    std::uint64_t num_users = 16;
};

// Generates a deterministic, realistic stream of order commands (random-walk mid-price,
// mixture of limit, market, cancel, and modify commands) for reproducible testing/benchmarks.
[[nodiscard]] std::vector<OrderCommand> generate_synthetic_orders(const GeneratorConfig& config);

// Loads order commands from a simple CSV file:
//   type,side,order_type,order_id,price,qty,user_id
// Example:
//   NEW,BUY,LIMIT,1,1002500,50,1
//   CANCEL,BUY,LIMIT,1,0,0,1
//   MODIFY,BUY,LIMIT,2,1003000,25,2
// Lines starting with '#' or blank lines are skipped.
[[nodiscard]] std::vector<OrderCommand> load_orders_from_csv(const std::string& path);

// Formats a fixed-point Price (e.g., 1002500) as a readable string ("100.2500").
[[nodiscard]] std::string format_price(Price price);

}  // namespace ultralob
