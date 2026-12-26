#ifndef ULTRALOB_C_API_H
#define ULTRALOB_C_API_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Opaque handle hiding C++ MatchingEngine internals from C callers (and Python ctypes/cffi). */
typedef struct ultralob_engine ultralob_engine_t;

typedef enum {
    ULTRALOB_SIDE_BUY  = 0,
    ULTRALOB_SIDE_SELL = 1
} ultralob_side_t;

typedef enum {
    ULTRALOB_TYPE_LIMIT  = 0,
    ULTRALOB_TYPE_MARKET = 1
} ultralob_order_type_t;

typedef enum {
    ULTRALOB_STATUS_ACCEPTED         = 0,
    ULTRALOB_STATUS_PARTIALLY_FILLED = 1,
    ULTRALOB_STATUS_FILLED           = 2,
    ULTRALOB_STATUS_CANCELED         = 3,
    ULTRALOB_STATUS_MODIFIED         = 4,
    ULTRALOB_STATUS_REJECTED         = 5
} ultralob_status_t;

typedef struct {
    uint64_t order_id;
    uint8_t  status;
    uint8_t  reject_reason;
    uint32_t filled_qty;
    uint32_t remaining_qty;
    int64_t  last_price;
    uint32_t trade_count;
} ultralob_exec_report_t;

typedef struct {
    int64_t  price;
    uint32_t total_qty;
    uint32_t order_count;
} ultralob_level_t;

ultralob_engine_t* ultralob_create(size_t max_orders);
void               ultralob_destroy(ultralob_engine_t* engine);

int ultralob_submit_order(ultralob_engine_t* engine,
                          uint64_t order_id,
                          ultralob_side_t side,
                          ultralob_order_type_t order_type,
                          int64_t price,
                          uint32_t quantity,
                          ultralob_exec_report_t* out_report);

int ultralob_cancel_order(ultralob_engine_t* engine,
                          uint64_t order_id,
                          ultralob_exec_report_t* out_report);

int ultralob_modify_order(ultralob_engine_t* engine,
                          uint64_t order_id,
                          int64_t new_price,
                          uint32_t new_quantity,
                          ultralob_exec_report_t* out_report);

int ultralob_best_bid(const ultralob_engine_t* engine, int64_t* out_price);
int ultralob_best_ask(const ultralob_engine_t* engine, int64_t* out_price);

size_t   ultralob_order_count(const ultralob_engine_t* engine);
uint64_t ultralob_total_trades(const ultralob_engine_t* engine);
uint64_t ultralob_total_volume(const ultralob_engine_t* engine);

size_t ultralob_get_depth(const ultralob_engine_t* engine,
                          ultralob_side_t side,
                          ultralob_level_t* out_levels,
                          size_t max_levels);

#ifdef __cplusplus
}
#endif

#endif /* ULTRALOB_C_API_H */
