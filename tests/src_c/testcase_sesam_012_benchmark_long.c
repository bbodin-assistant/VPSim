/*
 * VPSIM_EXPECT:
 * [*_stats.log]
 * CONTAINS  "[Stats] (global) real_execution_time"
 * CONTAINS  "[Stats] (global) sc_simulation_time"
 * ABSENT    "ERROR"
 * OCCURS    "[Stats] (global) sc_simulation_time" = 1
 * IN_RANGE  "\\[Stats\\] \\(global\\) sc_simulation_time\\s+([0-9]+)\\s+ns" = 1..3600000000000
 */
#include <sesam.h>

#include <sleep.h>
#include <printf.h>
#include <qemu.h>
#include <stress.h>

void test_benchmark() {

    // Begin benchmark with a bench name
    sesam_reset_args();
    sesam_push_string("benchmark");
    sesam_push_string("myBench_1000000");
    sesam_exec_params();
    stress_memory(1000000,1000000);
    sesam_end_benchmark();     // opcode 0x54
}

void c_entry() {
  printf_str("Start benchmark\n");
  test_benchmark();
  printf_str("Quit\n");
  sesam_quit();
  qemu_exit(0);
}