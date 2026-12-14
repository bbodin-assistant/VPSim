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
 * SESAM-wrapped AArch64 cache hierarchy profile with long measurement windows.
 *
 * The measurement window is deliberately much longer than a +/-1000-cycle
 * counter uncertainty. Adjacent working-set medians are compared; a change
 * is only marked as exceeding the stated uncertainty when its magnitude is
 * greater than 2000 cycles (two independently uncertain measurements).
 *
 * This detects latency transitions; it does not identify cache levels by
 * name or guarantee that every transition corresponds to a separate cache.
 */
#include <stdint.h>
#include <printf.h>
#include <qemu.h>
#include <pmu.h>
#include <sesam.h>

#ifndef CACHE_LINE_BYTES
#define CACHE_LINE_BYTES 64U
#endif

#define MIN_WORKING_SET_BYTES (4U * 1024U)
#define MAX_WORKING_SET_BYTES (8U * 1024U * 1024U)
#define MAX_NODES (MAX_WORKING_SET_BYTES / CACHE_LINE_BYTES)
#define MEASURE_LOADS 1048576ULL
#define SAMPLE_COUNT 7U
#define MEASUREMENT_UNCERTAINTY_CYCLES 1000ULL
#define DIFFERENCE_UNCERTAINTY_CYCLES \
    (2ULL * MEASUREMENT_UNCERTAINTY_CYCLES)

#if (CACHE_LINE_BYTES < 8U) || ((CACHE_LINE_BYTES % 8U) != 0)
#error CACHE_LINE_BYTES must be a multiple of 8 and at least 8
#endif

static uint64_t cache_storage[MAX_WORKING_SET_BYTES / sizeof(uint64_t)];
static uint32_t permutation[MAX_NODES];
static volatile uintptr_t result_sink;
static uint32_t random_state = 0x6d2b79f5U;

static uint32_t next_random(void)
{
    uint32_t x = random_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    random_state = x;
    return x;
}

static uintptr_t *node_address(uint32_t index)
{
    return (uintptr_t *)&cache_storage[
        ((uint64_t)index * CACHE_LINE_BYTES) / sizeof(uint64_t)];
}

static void build_random_ring(uint32_t node_count)
{
    uint32_t i;

    random_state = 0x6d2b79f5U;
    for (i = 0; i < node_count; ++i)
        permutation[i] = i;

    for (i = node_count - 1U; i > 0U; --i) {
        uint32_t j = next_random() % (i + 1U);
        uint32_t temporary = permutation[i];
        permutation[i] = permutation[j];
        permutation[j] = temporary;
    }

    for (i = 0; i < node_count; ++i) {
        uint32_t next = permutation[(i + 1U) % node_count];
        *node_address(permutation[i]) = (uintptr_t)node_address(next);
    }
}

static uint64_t measure_once(uintptr_t start_address)
{
    uint64_t start, end;

    pmu_compiler_barrier();
    start = pmu_read_cycles();
    result_sink = pmu_run_dependent_load(start_address, MEASURE_LOADS);
    pmu_compiler_barrier();
    end = pmu_read_cycles();

    return end - start;
}

static void sort_samples(uint64_t samples[SAMPLE_COUNT])
{
    uint32_t i;

    for (i = 1U; i < SAMPLE_COUNT; ++i) {
        uint64_t value = samples[i];
        uint32_t j = i;

        while (j > 0U && samples[j - 1U] > value) {
            samples[j] = samples[j - 1U];
            --j;
        }
        samples[j] = value;
    }
}

static uint64_t profile_working_set(uint32_t working_set_bytes)
{
    uint32_t node_count = working_set_bytes / CACHE_LINE_BYTES;
    uintptr_t start_address;
    uint64_t samples[SAMPLE_COUNT];
    uint64_t warmup_count = (uint64_t)node_count * 2ULL;
    uint64_t median;
    uint32_t sample;

    build_random_ring(node_count);
    start_address = (uintptr_t)node_address(permutation[0]);
    result_sink = pmu_run_dependent_load(start_address, warmup_count);

    for (sample = 0U; sample < SAMPLE_COUNT; ++sample)
        samples[sample] = measure_once(start_address);

    sort_samples(samples);
    median = samples[SAMPLE_COUNT / 2U];

    printf_str("cache_profile");
    printf_str(" working_set_bytes=");
    print_uint((unsigned long)working_set_bytes);
    printf_str(" nodes=");
    print_uint((unsigned long)node_count);
    printf_str(" median_total_cycles=");
    print_uint((unsigned long)median);
    printf_str(" median_cycles_per_load_x1000=");
    print_uint((unsigned long)((median * 1000ULL) / MEASURE_LOADS));
    printf_str(" min_total_cycles=");
    print_uint((unsigned long)samples[0]);
    printf_char('\n');

    return median;
}

void c_entry(void)
{
    uint32_t working_set_bytes;
    uint64_t previous_median = 0;
    uint32_t first = 1U;

    printf_str("AArch64 cache hierarchy profile (long-window mode)\n");
    pmu_init();
    printf_str("Dependent randomized pointer chasing; median of 7 samples\n");
    printf_str("Loads per sample=");
    print_uint((unsigned long)MEASURE_LOADS);
    printf_str("  Difference uncertainty threshold (cycles)=");
    print_uint((unsigned long)DIFFERENCE_UNCERTAINTY_CYCLES);
    printf_char('\n');
    printf_str("A delta above 2000 cycles exceeds the +/-1000-cycle bound ");
    printf_str("for two measurements.\n");

    sesam_start_bench_simple("cache_hierarchy_robust");

    for (working_set_bytes = MIN_WORKING_SET_BYTES;
         working_set_bytes <= MAX_WORKING_SET_BYTES;
         working_set_bytes *= 2U) {
        uint64_t median = profile_working_set(working_set_bytes);

        if (first == 0U) {
            uint64_t delta = (median >= previous_median)
                           ? median - previous_median
                           : previous_median - median;

            printf_str("adjacent_size_delta_cycles=");
            print_uint((unsigned long)delta);
            printf_str(" status=");
            if (delta > DIFFERENCE_UNCERTAINTY_CYCLES)
                printf_str("above_2000_cycle_uncertainty");
            else
                printf_str("within_2000_cycle_uncertainty");
            printf_char('\n');
        }

        previous_median = median;
        first = 0U;
    }

    sesam_end_bench_simple();
    printf_str("Cache hierarchy profile complete\n");
    sesam_quit();
    qemu_exit(0);
}
