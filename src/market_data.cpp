#include "ultralob/market_data.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>
#include <stdexcept>

namespace ultralob {

namespace {

std::vector<std::string> split_csv_line(const std::string& line) {
    std::vector<std::string> fields;
    std::stringstream ss(line);
    std::string field;
    while (std::getline(ss, field, ',')) {
        fields.push_back(field);
    }
    return fields;
}

}  // namespace

std::vector<OrderCommand> generate_synthetic_orders(const GeneratorConfig& config) {
    std::vector<OrderCommand> commands;
    commands.reserve(config.num_commands);

    std::mt19937_64 rng(config.seed);
    std::uniform_int_distribution<int> pct_dist(0, 99);
    std::uniform_int_distribution<int> side_dist(0, 1);
    std::uniform_int_distribution<int> walk_dist(-1, 1);
    std::uniform_int_distribution<int> offset_dist(-5, 5);
    std::uniform_int_distribution<Quantity> qty_dist(config.min_qty, config.max_qty);
    std::uniform_int_distribution<std::uint64_t> user_dist(1, config.num_users);

    Price mid_price = config.start_price;
    OrderId next_id = 1;
    std::vector<OrderId> live_ids;
    live_ids.reserve(config.num_commands);

    const int market_threshold = config.limit_pct + config.market_pct;
    const int cancel_threshold = market_threshold + config.cancel_pct;

    for (std::size_t i = 0; i < config.num_commands; ++i) {
        // Random-walk the reference mid price while keeping it strictly positive.
        const Price next_mid = mid_price + walk_dist(rng) * config.tick_size;
        if (next_mid > config.tick_size * 10) {
            mid_price = next_mid;
        }

        const int roll = pct_dist(rng);
        OrderCommand cmd{};

        if (roll < config.limit_pct || live_ids.empty()) {
            cmd.type = CommandType::NewOrder;
            cmd.order_type = OrderType::Limit;
            cmd.side = (side_dist(rng) == 0) ? Side::Buy : Side::Sell;
            cmd.order_id = next_id++;
            cmd.price = std::max(config.tick_size,
                                 mid_price + offset_dist(rng) * config.tick_size);
            cmd.quantity = qty_dist(rng);
            cmd.user_id = user_dist(rng);
            live_ids.push_back(cmd.order_id);
        } else if (roll < market_threshold) {
            cmd.type = CommandType::NewOrder;
            cmd.order_type = OrderType::Market;
            cmd.side = (side_dist(rng) == 0) ? Side::Buy : Side::Sell;
            cmd.order_id = next_id++;
            cmd.price = 0;
            cmd.quantity = qty_dist(rng);
            cmd.user_id = user_dist(rng);
        } else if (roll < cancel_threshold) {
            std::uniform_int_distribution<std::size_t> pick(0, live_ids.size() - 1);
            const std::size_t idx = pick(rng);
            cmd.type = CommandType::CancelOrder;
            cmd.order_id = live_ids[idx];
            live_ids[idx] = live_ids.back();
            live_ids.pop_back();
        } else {
            std::uniform_int_distribution<std::size_t> pick(0, live_ids.size() - 1);
            const std::size_t idx = pick(rng);
            cmd.type = CommandType::ModifyOrder;
            cmd.order_id = live_ids[idx];
            cmd.price = std::max(config.tick_size,
                                 mid_price + offset_dist(rng) * config.tick_size);
            cmd.quantity = qty_dist(rng);
        }

        commands.push_back(cmd);
    }

    return commands;
}

std::vector<OrderCommand> load_orders_from_csv(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        throw std::runtime_error("Failed to open CSV market data file: " + path);
    }

    std::vector<OrderCommand> commands;
    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const auto fields = split_csv_line(line);
        if (fields.size() < 7) {
            continue;
        }
        if (fields[0] == "type") {
            continue;  // Header row
        }

        OrderCommand cmd{};
        if (fields[0] == "NEW") {
            cmd.type = CommandType::NewOrder;
        } else if (fields[0] == "CANCEL") {
            cmd.type = CommandType::CancelOrder;
        } else if (fields[0] == "MODIFY") {
            cmd.type = CommandType::ModifyOrder;
        } else {
            continue;
        }

        cmd.side = (fields[1] == "SELL") ? Side::Sell : Side::Buy;
        cmd.order_type = (fields[2] == "MARKET") ? OrderType::Market : OrderType::Limit;
        cmd.order_id = static_cast<OrderId>(std::stoull(fields[3]));
        cmd.price = static_cast<Price>(std::stoll(fields[4]));
        cmd.quantity = static_cast<Quantity>(std::stoul(fields[5]));
        cmd.user_id = static_cast<std::uint64_t>(std::stoull(fields[6]));

        commands.push_back(cmd);
    }
    return commands;
}

std::string format_price(Price price) {
    const bool negative = price < 0;
    const Price abs_val = negative ? -price : price;
    const Price whole = abs_val / kPriceScale;
    const Price frac = abs_val % kPriceScale;

    std::ostringstream oss;
    if (negative) {
        oss << '-';
    }
    oss << whole << '.' << std::setw(4) << std::setfill('0') << frac;
    return oss.str();
}

}  // namespace ultralob
