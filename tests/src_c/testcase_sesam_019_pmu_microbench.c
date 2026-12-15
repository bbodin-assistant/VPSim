/*
 * VPSIM_EXPECT:
 * [*_stats.log]
 * CONTAINS  "[Stats] (global) real_execution_time"
 * CONTAINS  "[Stats] (global) sc_simulation_time"
 * ABSENT    "ERROR"
 * OCCURS    "[Stats] (global) sc_simulation_time" = 1
 * IN_RANGE  "\[Stats\] \(global\) sc_simulation_time\s+([0-9]+)\s+ns" = 1..3600000000000
 * [*_run.log]
 * CONTAINS  "AArch64 PMU latency-oriented benchmark"
 * OCCURS    "load_latency count=" = 3
 * OCCURS    "store_sequence count=" = 3
 * OCCURS    "add_latency count=" = 3
 * CONTAINS  "Latency benchmark complete"
 */
/*
 * SESAM-wrapped AArch64 PMU latency-oriented microbenchmark.
 * Benchmark mode covers the PMU workloads, not initialization.
 */
#include <stdint.h>
#include <printf.h>
#include <qemu.h>
#include <pmu.h>
#include <benchmark.h>
#include <sesam.h>

#define OP_COUNT_SMALL 100ULL
#define OP_COUNT_LARGE 1000000ULL

static uintptr_t load_chain[OP_COUNT_LARGE];
static volatile uint64_t store_target;
static volatile uint64_t result_sink;

static void init_load_chain(void)
{
    for (uint64_t i = 0; i < OP_COUNT_LARGE; ++i)
        load_chain[i] = (uintptr_t)&load_chain[(i + 1) % OP_COUNT_LARGE];
}

static void workload_load_latency(uint64_t count)
{
    uintptr_t address = pmu_run_dependent_load((uintptr_t)&load_chain[0], count);
    result_sink = address;
}

static void workload_store_sequence(uint64_t count)
{
    pmu_run_store_sequence(&store_target, 0x123456789abcdef0ULL, count);
}

static void workload_add_latency(uint64_t count)
{
    result_sink = pmu_run_dependent_add(count);
}

void c_entry(void)
{
    printf_str("AArch64 PMU latency-oriented benchmark\n");
    pmu_init();
    init_load_chain();
    printf_str("Counter: PMCCNTR_EL0; dependent loads/adds; serialized stores\n");
    printf_str("Totals include loop control; store sequence includes DSB drain.\n");

    sesam_start_bench_simple("pmu_microbench");

    benchmark_run_case("load_latency", 1, workload_load_latency);
    benchmark_run_case("load_latency", OP_COUNT_SMALL, workload_load_latency);
    benchmark_run_case("load_latency", OP_COUNT_LARGE, workload_load_latency);
    benchmark_run_case("store_sequence", 1, workload_store_sequence);
    benchmark_run_case("store_sequence", OP_COUNT_SMALL, workload_store_sequence);
    benchmark_run_case("store_sequence", OP_COUNT_LARGE, workload_store_sequence);
    benchmark_run_case("add_latency", 1, workload_add_latency);
    benchmark_run_case("add_latency", OP_COUNT_SMALL, workload_add_latency);
    benchmark_run_case("add_latency", OP_COUNT_LARGE, workload_add_latency);

    sesam_end_bench_simple();
    printf_str("Latency benchmark complete\n");
    sesam_quit();
    qemu_exit(0);
}
