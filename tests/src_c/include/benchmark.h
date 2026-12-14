#ifndef VPSIM_TEST_BENCHMARK_H
#define VPSIM_TEST_BENCHMARK_H

#include <stdint.h>
#include <printf.h>
#include <pmu.h>

typedef void (*benchmark_workload_t)(uint64_t count);

static inline uint64_t benchmark_measure(benchmark_workload_t workload,
                                         uint64_t count)
{
    uint64_t start, end;

    pmu_compiler_barrier();
    start = pmu_read_cycles();
    workload(count);
    pmu_compiler_barrier();
    end = pmu_read_cycles();
    return end - start;
}

static inline uint64_t benchmark_measure_overhead(uint64_t count)
{
    uint64_t start, end;

    pmu_compiler_barrier();
    start = pmu_read_cycles();
    pmu_run_empty_loop(count);
    pmu_compiler_barrier();
    end = pmu_read_cycles();
    return end - start;
}

static inline void benchmark_print_result(const char *name,
                                          uint64_t count,
                                          uint64_t cycles,
                                          uint64_t overhead)
{
    printf_str(name);
    printf_str(" count="); print_uint((unsigned long)count);
    printf_str(" cycles="); print_uint((unsigned long)cycles);
    printf_str(" empty_loop_cycles="); print_uint((unsigned long)overhead);
    printf_str(" cycles_per_op_x1000=");
    print_uint((unsigned long)((cycles * 1000ULL) / count));
    printf_char('\n');
}

static inline void benchmark_run_case(const char *name,
                                      uint64_t count,
                                      benchmark_workload_t workload)
{
    uint64_t overhead = benchmark_measure_overhead(count);
    uint64_t cycles = benchmark_measure(workload, count);

    benchmark_print_result(name, count, cycles, overhead);
}

static inline void benchmark_run_rate_case(const char *name,
                                           uint64_t count,
                                           benchmark_workload_t workload,
                                           uint64_t bytes_per_op)
{
    uint64_t cycles = benchmark_measure(workload, count);

    printf_str(name);
    printf_str(" count="); print_uint((unsigned long)count);
    printf_str(" cycles="); print_uint((unsigned long)cycles);
    printf_str(" cycles_per_op_x1000=");
    print_uint((unsigned long)((cycles * 1000ULL) / count));

    if (bytes_per_op != 0) {
        printf_str(" bytes_per_cycle_x1000=");
        print_uint((unsigned long)((count * bytes_per_op * 1000ULL) / cycles));
    } else {
        printf_str(" ops_per_cycle_x1000=");
        print_uint((unsigned long)((count * 1000ULL) / cycles));
    }
    printf_char('\n');
}

#endif
