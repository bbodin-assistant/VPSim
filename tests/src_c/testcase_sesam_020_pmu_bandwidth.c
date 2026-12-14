/*
 * VPSIM_EXPECT
{
  "files": [
    {
      "path": "*_stats.log",
      "contains": [
        "[Stats] (global) real_execution_time",
        "[Stats] (global) sc_simulation_time"
      ],
      "count": [
        {
          "text": "[Stats] (global) sc_simulation_time",
          "equals": 1
        }
      ]
    }
  ],
  "values": [
    {
      "file": "*_stats.log",
      "name": "simulation_time_ns",
      "pattern": "\\[Stats\\] \\(global\\) sc_simulation_time\\s+([0-9]+)\\s+ns",
      "type": "int",
      "min": 1,
      "max": 3600000000000
    }
  ]
}
*/
/*
 * SESAM-wrapped AArch64 PMU throughput/bandwidth-oriented microbenchmark.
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

static uint64_t data[OP_COUNT_LARGE];
static volatile uint64_t result_sink;

static void init_data(void)
{
    for (uint64_t i = 0; i < OP_COUNT_LARGE; ++i)
        data[i] = i + 1;
}

static void workload_load_bandwidth(uint64_t count)
{
    uint64_t i = 0, sum0 = 0, sum1 = 0, sum2 = 0, sum3 = 0;

    for (; i + 4 <= count; i += 4) {
        sum0 += data[i];
        sum1 += data[i + 1];
        sum2 += data[i + 2];
        sum3 += data[i + 3];
    }
    for (; i < count; ++i)
        sum0 += data[i];

    result_sink = sum0 + sum1 + sum2 + sum3;
}

static void workload_store_bandwidth(uint64_t count)
{
    uint64_t i = 0;

    for (; i + 4 <= count; i += 4) {
        data[i] = i;
        data[i + 1] = i + 1;
        data[i + 2] = i + 2;
        data[i + 3] = i + 3;
    }
    for (; i < count; ++i)
        data[i] = i;

    pmu_dsb();
}

static void workload_add_throughput(uint64_t count)
{
    uint64_t i = 0, a = 0, b = 0, c = 0, d = 0;

    for (; i + 4 <= count; i += 4) {
        a += 1;
        b += 1;
        c += 1;
        d += 1;
    }
    for (; i < count; ++i)
        a += 1;

    result_sink = a + b + c + d;
}

void c_entry(void)
{
    printf_str("AArch64 PMU bandwidth/throughput-oriented benchmark\n");
    pmu_init();
    init_data();
    printf_str("Counter: PMCCNTR_EL0; independent operations; sequential memory\n");
    printf_str("Memory rates use 8 bytes per load/store. Store timing includes DSB.\n");

    sesam_start_bench_simple("pmu_bandwidth");

    benchmark_run_rate_case("load_bandwidth", 1, workload_load_bandwidth, 8);
    benchmark_run_rate_case("load_bandwidth", OP_COUNT_SMALL, workload_load_bandwidth, 8);
    benchmark_run_rate_case("load_bandwidth", OP_COUNT_LARGE, workload_load_bandwidth, 8);
    benchmark_run_rate_case("store_bandwidth", 1, workload_store_bandwidth, 8);
    benchmark_run_rate_case("store_bandwidth", OP_COUNT_SMALL, workload_store_bandwidth, 8);
    benchmark_run_rate_case("store_bandwidth", OP_COUNT_LARGE, workload_store_bandwidth, 8);
    benchmark_run_rate_case("add_throughput", 1, workload_add_throughput, 0);
    benchmark_run_rate_case("add_throughput", OP_COUNT_SMALL, workload_add_throughput, 0);
    benchmark_run_rate_case("add_throughput", OP_COUNT_LARGE, workload_add_throughput, 0);

    sesam_end_bench_simple();
    printf_str("Bandwidth benchmark complete\n");
    sesam_quit();
    qemu_exit(0);
}
