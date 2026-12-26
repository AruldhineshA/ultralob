#include <stdio.h>
#include <stdlib.h>

#include "ultralob/c_api.h"

/* Always-active check macro: unlike assert(), never stripped by -DNDEBUG in Release builds. */
#define CHECK(cond)                                                                        \
    do {                                                                                   \
        if (!(cond)) {                                                                     \
            fprintf(stderr, "FAIL: %s (%s:%d)\n", #cond, __FILE__, __LINE__);              \
            return 1;                                                                      \
        }                                                                                  \
    } while (0)

int main(void) {
    ultralob_engine_t* engine = ultralob_create(1024);
    CHECK(engine != NULL);

    ultralob_exec_report_t rep;
    int rc = ultralob_submit_order(engine, 1, ULTRALOB_SIDE_SELL, ULTRALOB_TYPE_LIMIT,
                                   1005000, 100, &rep);
    CHECK(rc == 0);
    CHECK(rep.status == ULTRALOB_STATUS_ACCEPTED);

    int64_t best_ask = 0;
    CHECK(ultralob_best_ask(engine, &best_ask) == 1);
    CHECK(best_ask == 1005000);

    rc = ultralob_submit_order(engine, 2, ULTRALOB_SIDE_BUY, ULTRALOB_TYPE_LIMIT,
                               1005000, 40, &rep);
    CHECK(rc == 0);
    CHECK(rep.status == ULTRALOB_STATUS_FILLED);
    CHECK(rep.filled_qty == 40U);
    CHECK(ultralob_total_trades(engine) == 1U);
    CHECK(ultralob_total_volume(engine) == 40U);

    ultralob_level_t levels[4];
    size_t n = ultralob_get_depth(engine, ULTRALOB_SIDE_SELL, levels, 4);
    CHECK(n == 1U);
    CHECK(levels[0].total_qty == 60U);

    rc = ultralob_cancel_order(engine, 1, &rep);
    CHECK(rc == 0);
    CHECK(rep.status == ULTRALOB_STATUS_CANCELED);
    CHECK(ultralob_order_count(engine) == 0U);

    ultralob_destroy(engine);
    printf("PASS: test_c_api (pure C11 ABI integration)\n");
    return 0;
}
