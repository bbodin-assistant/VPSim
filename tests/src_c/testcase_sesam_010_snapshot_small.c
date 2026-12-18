/*
 * VPSIM_EXPECT:
 * [*_stats.log]
 * ABSENT    "ERROR"
 * CONTAINS  "system_bus: written_bytes[0] ="
 * IN_RANGE  "cpu_0: load_store = ([0-9]+)" = 7200..7600
 * [platform:gpp04] [file:*_stats.log]
 * IN_RANGE  "cpu_0: executed_instructions = ([0-9]+)" = 15000..17000

 *
 * [*_run.log]
 * CONTAINS  "Snapshot file (STATS_NONDELAYED)"
 * OCCURS    "Snapshot file" = 4
 * ABSENT    "CRITICAL"
 * ABSENT    "FAILED"
 * ABSENT    "SEGFAULT"
 *
 * [sesamSnapshot_snap_empty_1.log]
 * CONTAINS  "(system_bus)"
 * [sesamSnapshot_snap_100_100_2.log]
 * CONTAINS  "(system_bus)"
 * [sesamSnapshot_snap_100_200_3.log]
 * CONTAINS  "(system_bus)"
 * [sesamSnapshot_snap_200_300_4.log]
 * CONTAINS  "(system_bus)"
 */

#include <sesam.h>

#include <stress.h>
#include <sleep.h>
#include <printf.h>
#include <qemu.h>

void test_snapshot() {

    // Do snapshot
    sesam_reset_args();
    sesam_push_string("snapshot");
    sesam_push_string("snap_empty");
    sesam_exec_params();

  stress_memory(100,100);

        // Do snapshot
    sesam_reset_args();
    sesam_push_string("snapshot");
    sesam_push_string("snap_100_100");
    sesam_exec_params();

    
  stress_memory(0,100);

        // Do snapshot
    sesam_reset_args();
    sesam_push_string("snapshot");
    sesam_push_string("snap_100_200");
    sesam_exec_params();

  stress_memory(100,100);

        // Do snapshot
    sesam_reset_args();
    sesam_push_string("snapshot");
    sesam_push_string("snap_200_300");
    sesam_exec_params();


}

void c_entry() {
  printf_str("Start snapshot test\n");
  test_snapshot();
  printf_str("Quit\n");
  sesam_quit();
  qemu_exit(0);
}