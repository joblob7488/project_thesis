#include <neorv32.h>
#include "model_blob.h"

#define BAUD_RATE   19200

#define CLASSES           2
#define FEATURES          12
#define CLAUSES           10
#define NUMBER_OF_STATES  50
#define THRESHOLD         15



static int g_ta_state[CLASSES][CLAUSES][FEATURES][2];

#define TM_FUNCT7_CLAUSE   0b0000000
#define TM_FUNCT3_CLAUSE   0b000 

// pack pos/neg masks into rs2 the same way as in the VHDL:
// rs2(11:0)  = pos_mask
// rs2(23:12) = neg_mask
#define TM_PACK_RS2(pos_mask, neg_mask) \
  ((((uint32_t)(neg_mask) & 0x0fffu) << 12) | ((uint32_t)(pos_mask) & 0x0fffu))

// macro wrapper around neorv32_cfu_r3_instr
#define TM_CFU_CLAUSE_EVAL(x_bits, pos_mask, neg_mask) \
  neorv32_cfu_r3_instr( \
      TM_FUNCT7_CLAUSE, \
      TM_FUNCT3_CLAUSE, \
      (uint32_t)(x_bits), \
      TM_PACK_RS2((pos_mask), (neg_mask)) \
  )

static uint16_t pos_mask[CLASSES][CLAUSES];
static uint16_t neg_mask[CLASSES][CLAUSES];

// pack input array into bitmask
static inline uint32_t tm_pack_input(const int x[FEATURES]) {
  uint32_t mask = 0;
  for (int i = 0; i < FEATURES; ++i) {
    if (x[i]) mask |= (1u << i);
  }
  return mask;
}


static void tm_build_masks_from_state(void) {
  for (int cls = 0; cls < CLASSES; ++cls) {
    for (int j = 0; j < CLAUSES; ++j) {
      uint16_t pm = 0, nm = 0;
      for (int k = 0; k < FEATURES; k++) {
        if (g_ta_state[cls][j][k][0] > NUMBER_OF_STATES) pm |= (uint16_t)(1u << k);
        if (g_ta_state[cls][j][k][1] > NUMBER_OF_STATES) nm |= (uint16_t)(1u << k);
      }
      pos_mask[cls][j] = pm;
      neg_mask[cls][j] = nm;
    }
  }
}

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


static inline int tm_eval_clause(int cls,
                                 int clause_idx,
                                 uint32_t x_bits) {

  uint16_t pm = pos_mask[cls][clause_idx];
  uint16_t nm = neg_mask[cls][clause_idx];

  uint32_t res = TM_CFU_CLAUSE_EVAL(x_bits, pm, nm);

  // CFU puts clause_out in bit 0 of result_o
  return (int)(res & 1u);
}

// sum up clauses for one class
static inline int tm_score_class(int cls, uint32_t x_bits) {
    int sum = 0;
    for (int j = 0; j < CLAUSES; ++j) {
        int c = tm_eval_clause(cls, j, x_bits);   // 0 or 1
        int sign = 1 - 2 * (j & 1);          // +1, -1, +1, -1, ...
        sum += c * sign;
    }

    if (sum > THRESHOLD)  sum = THRESHOLD;
    if (sum < -THRESHOLD) sum = -THRESHOLD;
    return sum;
}

// pick best class
int tm_predict(const int x[FEATURES]) {
    // pack input
    uint32_t x_bits = tm_pack_input(x);  
  
    int best_cls  = 0;
    int best_score = tm_score_class(0, x_bits);

    for (int cls = 1; cls < CLASSES; ++cls) {
        int s = tm_score_class(cls, x_bits);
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
    uint32_t x_bits = tm_pack_input(x);
    static volatile int sink;
    uint32_t t0 = neorv32_cpu_get_cycle();
    sink ^= tm_eval_clause(0, 0, x_bits);
    uint32_t t1 = neorv32_cpu_get_cycle();
    return t1 - t0;
}

__attribute__((noinline))
static uint32_t bench_all_clauses(const int *x) {
    uint32_t x_bits = tm_pack_input(x);
    static volatile int sink;
    uint32_t total_cycles = 0;
    for (int cls = 0; cls < CLASSES; ++cls) {
        for (int j = 0; j < CLAUSES; ++j) {
            uint32_t t0 = neorv32_cpu_get_cycle();
            sink ^= tm_eval_clause(cls, j, x_bits);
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
    neorv32_uart0_puts("\n--- TM Inference CFU Demo ---\n");

    // turn of LEDS
    neorv32_gpio_port_set(0);
    //
    tm_load_from_blob();
    tm_build_masks_from_state();

    // some example inputs (12 bits each)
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