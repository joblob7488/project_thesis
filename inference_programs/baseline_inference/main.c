#include <neorv32.h>
#include "model_blob.h"

#define BAUD_RATE   19200

#define CLASSES           2
#define FEATURES          12
#define CLAUSES           10
#define NUMBER_OF_STATES  50
#define THRESHOLD         15

static int g_ta_state[CLASSES][CLAUSES][FEATURES][2];


// -----------------------------------------------------------------------------
// 1) Load from embedded blob
// -----------------------------------------------------------------------------

static void tm_load_from_blob(void) {
    const size_t cells_per_tm = (size_t)CLAUSES * FEATURES * 2u;
    const size_t total_cells  = (size_t)CLASSES * cells_per_tm;
    const size_t total_bytes  = total_cells * sizeof(int);

    memcpy(g_ta_state, NoisyXOR_model, total_bytes);
}

// -----------------------------------------------------------------------------
// 2) Core TM helpers (inference only)
// -----------------------------------------------------------------------------

// same as in original: > NUMBER_OF_STATES means "include"
static inline int tm_action(int state) {
    return state > NUMBER_OF_STATES;
}

// evaluate one clause for one class
// returns 0 or 1
static inline int tm_eval_clause(int cls,
                                 int clause_idx,
                                 const int x[FEATURES])
{
    int all_exclude = 1;
    int clause_out = 1;

    for (int k = 0; k < FEATURES; ++k) {
        int include_pos = tm_action(g_ta_state[cls][clause_idx][k][0]);
        int include_neg = tm_action(g_ta_state[cls][clause_idx][k][1]);

        all_exclude = all_exclude && !(include_pos || include_neg);

        // standard TM clause eval
        if ((include_pos && x[k] == 0) || (include_neg && x[k] == 1)) {
            clause_out = 0;
            break;
        }
    }
    clause_out = clause_out && !all_exclude;
    return clause_out;
}

// sum up clauses for one class
static inline int tm_score_class(int cls, const int x[FEATURES]) {
    int sum = 0;
    for (int j = 0; j < CLAUSES; ++j) {
        int c = tm_eval_clause(cls, j, x);   // 0 or 1
        int sign = 1 - 2 * (j & 1);          // +1, -1, +1, -1, ...
        sum += c * sign;
    }

    if (sum > THRESHOLD)  sum = THRESHOLD;
    if (sum < -THRESHOLD) sum = -THRESHOLD;
    return sum;
}

// pick best class
int tm_predict(const int x[FEATURES]) {
    int best_cls  = 0;
    int best_score = tm_score_class(0, x);

    for (int cls = 1; cls < CLASSES; ++cls) {
        int s = tm_score_class(cls, x);
        if (s > best_score) {
            best_score = s;
            best_cls   = cls;
        }
    }
    return best_cls;
}

// -----------------------------------------------------------------------------
// Help functions
// -----------------------------------------------------------------------------
void delay_ms(uint32_t time_ms) {
  neorv32_aux_delay_ms(neorv32_sysinfo_get_clk(), time_ms);
}
// -----------------------------------------------------------------------------
// Testing functions
// -----------------------------------------------------------------------------

// noinline to prevent inlining and optimize away
__attribute__((noinline))
static uint32_t bench_inference(const int *x) {
  static volatile int sink;
  uint32_t t0 = neorv32_cpu_get_cycle();
  sink ^= tm_predict(x);
  uint32_t t1 = neorv32_cpu_get_cycle();
  return t1 - t0;
}

__attribute__((noinline))
static uint32_t bench_one_clause(const int *x) {
    static volatile int sink;
    uint32_t t0 = neorv32_cpu_get_cycle();
    sink ^= tm_eval_clause(0, 0, x);
    uint32_t t1 = neorv32_cpu_get_cycle();
    return t1 - t0;
}

__attribute__((noinline))
static uint32_t bench_all_clauses(const int *x) {
    static volatile int sink;
    uint32_t total_cycles = 0;
    for (int cls = 0; cls < CLASSES; ++cls) {
        for (int j = 0; j < CLAUSES; ++j) {
            uint32_t t0 = neorv32_cpu_get_cycle();
            sink ^= tm_eval_clause(cls, j, x);
            uint32_t t1 = neorv32_cpu_get_cycle();
            neorv32_uart0_printf("Cycles for clause eval: %u\n", t1 - t0);
            total_cycles += (t1 - t0);
        }
    }
    // return the average cycles per clause
    return total_cycles / (CLASSES * CLAUSES);
}

// -----------------------------------------------------------------------------
// 3) main
// -----------------------------------------------------------------------------

int main(void) {

    neorv32_rte_setup();

    neorv32_uart0_setup(BAUD_RATE, 0);
    neorv32_uart0_puts("\n--- TM Inference Baseline Demo ---\n");

    // turn of LEDS
    neorv32_gpio_port_set(0);
    //
    tm_load_from_blob();

    // example inputs (12 bits each)
    const int inputs[][FEATURES + 1] = {
        {0, 1, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1},
        {0, 0, 1, 0, 0, 1, 1, 0, 1, 0, 1, 0, 0},
        {0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 1, 0, 0},
        {1, 0, 1, 0, 0, 1, 0, 1, 0, 0, 1, 0, 1},
        {0, 0, 1, 0, 0, 1, 1, 0, 0, 0, 0, 1, 0},
        {0, 0, 0, 0, 1, 0, 1, 1, 1, 0, 1, 0, 0},
        {1, 0, 1, 1, 0, 0, 0, 0, 0, 1, 0, 0, 1},
        {1, 1, 0, 1, 0, 1, 1, 0, 0, 0, 1, 1, 0},
        {0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 1, 0},
        {1, 1, 0, 0, 0, 1, 1, 1, 0, 1, 1, 0, 0},
        {0, 1, 1, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1},
        {1, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 0},
        {1, 1, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0},
        {1, 0, 0, 1, 1, 1, 0, 0, 1, 0, 1, 1, 1},
        {1, 1, 1, 0, 1, 1, 1, 0, 0, 0, 1, 1, 0},
        {0, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 0, 1},
        {1, 1, 0, 1, 1, 1, 0, 0, 0, 1, 1, 1, 0},
        {1, 0, 0, 1, 1, 0, 0, 1, 0, 0, 1, 0, 1},
        {1, 1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0},
        {1, 1, 1, 1, 0, 1, 0, 0, 0, 1, 1, 1, 0},
        {0, 1, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 1},
        {1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 1, 0, 1},
        {0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 1, 1, 1},
        {0, 0, 0, 0, 0, 0, 1, 1, 0, 1, 0, 0, 0},
        {1, 0, 0, 1, 0, 0, 0, 1, 1, 1, 1, 1, 1},
        {1, 1, 1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0},
        {1, 0, 0, 1, 1, 0, 0, 0, 0, 1, 0, 1, 1},
        {0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 0, 0, 0},
        {0, 0, 1, 1, 1, 1, 0, 0, 1, 1, 0, 1, 0},
        {0, 0, 1, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0},
        {0, 1, 1, 0, 1, 0, 1, 1, 1, 0, 1, 0, 1},
        {0, 0, 1, 0, 0, 1, 1, 0, 1, 0, 1, 0, 0},
        {0, 1, 0, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1},
        {0, 1, 1, 1, 0, 0, 1, 1, 1, 1, 0, 0, 1},
        {1, 0, 0, 1, 0, 1, 0, 1, 1, 0, 0, 0, 1},
        {1, 1, 0, 0, 1, 1, 1, 0, 0, 1, 1, 0, 0},
        {1, 0, 0, 0, 1, 0, 1, 0, 0, 0, 1, 0, 1},
        {0, 1, 1, 1, 1, 1, 0, 0, 0, 1, 0, 1, 1},
        {0, 1, 0, 1, 1, 0, 0, 1, 1, 1, 1, 0, 1},
        {1, 1, 1, 1, 1, 1, 0, 0, 0, 1, 0, 0, 0},
        {1, 1, 1, 1, 0, 1, 1, 1, 1, 1, 0, 1, 0},
        {1, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 0},
        {0, 1, 1, 1, 1, 0, 1, 0, 0, 0, 0, 1, 1},
        {1, 1, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0},
        {1, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 1},
        {1, 1, 1, 1, 1, 0, 1, 0, 0, 0, 0, 0, 0},
        {1, 1, 0, 0, 0, 1, 0, 1, 0, 0, 1, 1, 0},
        {0, 1, 1, 1, 1, 1, 0, 1, 1, 0, 1, 1, 1},
        {1, 1, 1, 0, 0, 1, 0, 1, 0, 0, 0, 1, 0},
        {1, 0, 1, 0, 1, 0, 1, 0, 0, 1, 1, 1, 1},
        {1, 0, 0, 0, 1, 0, 1, 0, 1, 0, 1, 1, 1},
        {0, 0, 1, 1, 0, 1, 0, 0, 0, 0, 1, 0, 0},
        {1, 0, 1, 0, 0, 0, 1, 0, 0, 1, 1, 0, 1},
        {1, 0, 1, 1, 0, 1, 1, 0, 0, 1, 0, 0, 1},
        {1, 1, 1, 1, 1, 1, 0, 0, 1, 0, 0, 1, 0},
        {0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0},
        {0, 0, 0, 1, 0, 1, 1, 1, 0, 0, 1, 1, 0},
        {1, 0, 1, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1},
        {1, 1, 1, 1, 0, 1, 0, 0, 0, 0, 1, 1, 0},
        {1, 1, 0, 1, 0, 0, 0, 1, 0, 1, 1, 1, 0},
        {1, 1, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1, 0},
        {0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 0, 0, 0},
        {1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 0, 0, 0},
        {0, 0, 0, 0, 1, 1, 0, 1, 0, 0, 0, 1, 0},
        {1, 0, 1, 1, 1, 0, 0, 0, 0, 1, 0, 1, 1},
        {0, 1, 1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1},
        {0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 1, 0},
        {0, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 0},
        {0, 0, 1, 0, 0, 0, 1, 1, 1, 0, 1, 1, 0},
        {1, 0, 0, 1, 1, 1, 1, 0, 1, 0, 0, 0, 1},
        {1, 1, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0},
        {1, 1, 1, 0, 0, 0, 0, 1, 0, 1, 0, 1, 0},
        {0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 1, 1},
        {1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0},
        {0, 1, 0, 1, 1, 0, 1, 0, 0, 0, 1, 1, 1},
        {0, 1, 1, 1, 0, 0, 1, 1, 1, 1, 1, 1, 1},
        {1, 0, 0, 1, 0, 0, 1, 1, 1, 0, 1, 1, 1},
        {0, 1, 0, 0, 0, 1, 1, 0, 0, 0, 1, 0, 1},
        {0, 0, 1, 1, 1, 0, 0, 0, 0, 1, 1, 0, 0},
        {1, 1, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 0},
        {1, 0, 0, 1, 0, 1, 0, 1, 1, 0, 0, 1, 1},
        {1, 0, 0, 1, 1, 0, 0, 1, 0, 0, 1, 1, 1},
        {1, 1, 1, 0, 1, 1, 1, 1, 0, 1, 1, 0, 0},
        {0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1},
        {1, 1, 1, 0, 1, 1, 1, 0, 1, 0, 0, 0, 0},
        {1, 0, 1, 1, 1, 1, 1, 0, 1, 1, 1, 0, 1},
        {0, 1, 0, 0, 1, 1, 1, 1, 1, 0, 1, 0, 1},
        {1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 1, 0, 1},
        {1, 0, 0, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1},
        {0, 1, 0, 1, 1, 0, 0, 0, 0, 0, 1, 0, 1},
        {0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0},
        {1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1},
        {0, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 0},
        {0, 1, 0, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1},
        {0, 0, 0, 1, 1, 1, 1, 0, 1, 0, 1, 1, 0},
        {1, 1, 1, 1, 0, 1, 1, 0, 1, 0, 0, 0, 0},
        {1, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 1},
        {1, 0, 0, 1, 1, 1, 0, 0, 1, 0, 1, 0, 1},
        {1, 0, 0, 1, 0, 1, 1, 1, 0, 1, 0, 0, 1},
        {1, 1, 0, 0, 0, 1, 1, 0, 1, 1, 1, 1, 0}
    };
    
    const int *x = &inputs[0][0];
    // single inference test
    neorv32_uart0_puts("Running  single inference...\n");
    neorv32_uart0_printf("Inference cycles: %u\n", bench_inference(x));
    // single clause evaluation test
    neorv32_uart0_puts("Running single clause evaluation...\n");
    neorv32_uart0_printf("Clause evaluation cycles: %u\n", bench_one_clause(x));
    // all clauses evaluation test
    neorv32_uart0_puts("Running multiple clause evaluations...\n");
    neorv32_uart0_printf("Average clause evaluation cycles: %u\n", bench_all_clauses(x));
    
    // bulk (1 million) inference test
    const int n_samples = sizeof(inputs)/sizeof(inputs[0]);
    static volatile int dummy = 0;

    for (int j = 0; j < 10000; j++){
      for (int i = 0; i < n_samples; ++i) {
          const int *row = inputs[i];
          const int *x   = row;                  // first 12
          int pred       = tm_predict(x);
          dummy ^= pred;
      }
    }
    // indicate end of demo by turning on all LEDs
    neorv32_gpio_port_set(0xFF);
    return 0;
}