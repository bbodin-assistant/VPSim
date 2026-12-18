/*
 * VPSIM_EXPECT:
 * [*_stats.log]
 * CONTAINS  "[Stats] (global) real_execution_time"
 * CONTAINS  "[Stats] (global) sc_simulation_time"
 * ABSENT    "ERROR"
 * OCCURS    "[Stats] (global) sc_simulation_time" = 1
 * IN_RANGE  "\\[Stats\\] \\(global\\) sc_simulation_time\\s+([0-9]+)\\s+ns" = 1..3600000000000
 * [*_run.log]
 * CONTAINS  "SESAM value is correct (42)"
 * ABSENT    "SESAM value mismatch"
 */
#include <sesam.h>

#include <stress.h>
#include <sleep.h>
#include <printf.h>
#include <qemu.h>

void test_read_base_address() {
 uint8_t val = sesam_mem[0];

    if (val == 42) {
<<<<<<< HEAD
<<<<<<< HEAD
        printf_str("SESAM value is correct (42)\n");
    } else {
        printf_str("SESAM value mismatch: got ");
        printf_hex(val);
        printf_str(", expected 2A\n");
=======
        printf_str("SESAM value is correct (42)\\n");
    } else {
        printf_str("SESAM value mismatch: got ");
        printf_hex(val);
        printf_str(", expected 2A\\n");
>>>>>>> b7b78c9 (Pull upstream SESAM test rollback)
=======
        printf_str("SESAM value is correct (42)\n");
    } else {
        printf_str("SESAM value mismatch: got ");
        printf_hex(val);
        printf_str(", expected 2A\n");
>>>>>>> f0c38da (Fix escaped newlines in upstream SESAM rollback)
    }

}

void c_entry() {
<<<<<<< HEAD
<<<<<<< HEAD
  printf_str("Start test_read_base_address\n");
  test_read_base_address();
  printf_str("Quit\n");
=======
  printf_str("Start test_read_base_address\\n");
  test_read_base_address();
  printf_str("Quit\\n");
>>>>>>> b7b78c9 (Pull upstream SESAM test rollback)
=======
  printf_str("Start test_read_base_address\n");
  test_read_base_address();
  printf_str("Quit\n");
>>>>>>> f0c38da (Fix escaped newlines in upstream SESAM rollback)
  sesam_quit();
  qemu_exit(0);
}
