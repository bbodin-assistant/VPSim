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
#include <printf.h>
#include <qemu.h>


void test_configure() {
    sesam_reset_args();
    sesam_push_string("configure");
    sesam_push_string("domain0");
    sesam_push_string("fast_mode");
    sesam_exec_params();
}

void c_entry() {
  
  printf_str("Test CONFIGURE\n");
  test_configure();
  printf_str("Quit\n");
  sesam_quit();
  qemu_exit(0);
}