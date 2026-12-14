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
 * SESAM-wrapped AArch64 cache hierarchy latency profile.
 *
 * Uses a randomized dependent pointer ring and sweeps the working-set size.
 * The reported boundaries are inferred from latency transitions; the test
 * does not assume a particular number or organization of cache levels.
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
#define MEASURE_LOADS 262144ULL
#define SAMPLE_COUNT 5U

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

    for (i = node_count - 1; i > 0; --i) {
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

static uint64_t measure_sample(uintptr_t start_address, uint64_t load_count)
{
    uint64_t start, end;

    pmu_compiler_barrier();
    start = pmu_read_cycles();
    result_sink = pmu_run_dependent_load(start_address, load_count);
    pmu_compiler_barrier();
    end = pmu_read_cycles();

    return end - start;
}

static void sort_samples(uint64_t samples[SAMPLE_COUNT])
{
    uint32_t i;

    for (i = 1; i < SAMPLE_COUNT; ++i) {
        uint64_t value = samples[i];
        uint32_t j = i;

        while (j > 0 && samples[j - 1U] > value) {
            samples[j] = samples[j - 1U];
            --j;
        }
        samples[j] = value;
    }
}

static void profile_working_set(uint32_t working_set_bytes)
{
    uint32_t node_count = working_set_bytes / CACHE_LINE_BYTES;
    uintptr_t start_address;
    uint64_t samples[SAMPLE_COUNT];
    uint64_t load_count = MEASURE_LOADS;
    uint64_t warmup_count = (uint64_t)node_count * 2ULL;
    uint64_t minimum;
    uint32_t sample;

    build_random_ring(node_count);
    start_address = (uintptr_t)node_address(permutation[0]);
    result_sink = pmu_run_dependent_load(start_address, warmup_count);

    for (sample = 0; sample < SAMPLE_COUNT; ++sample)
        samples[sample] = measure_sample(start_address, load_count);

    sort_samples(samples);
    minimum = samples[0];

    printf_str("cache_profile");
    printf_str(" working_set_bytes=");
    print_uint((unsigned long)working_set_bytes);
    printf_str(" nodes=");
    print_uint((unsigned long)node_count);
    printf_str(" stride_bytes=");
    print_uint((unsigned long)CACHE_LINE_BYTES);
    printf_str(" loads=");
    print_uint((unsigned long)load_count);
    printf_str(" median_cycles_per_load_x1000=");
    print_uint((unsigned long)((samples[SAMPLE_COUNT / 2U] * 1000ULL) /
                               load_count));
    printf_str(" min_cycles_per_load_x1000=");
    print_uint((unsigned long)((minimum * 1000ULL) / load_count));
    printf_char('\n');
}

void c_entry(void)
{
    uint32_t working_set_bytes;

    printf_str("AArch64 randomized cache hierarchy latency profile\n");
    pmu_init();
    printf_str("Access pattern: randomized dependent pointer chasing\n");
    printf_str("Results are warm steady-state latency; transitions are inferred.\n");
    printf_str("Configure CACHE_LINE_BYTES at compile time for the target model.\n");

    sesam_start_bench_simple("cache_hierarchy");

    for (working_set_bytes = MIN_WORKING_SET_BYTES;
         working_set_bytes <= MAX_WORKING_SET_BYTES;
         working_set_bytes *= 2U) {
        profile_working_set(working_set_bytes);
    }

    sesam_end_bench_simple();
    printf_str("Cache hierarchy profile complete\n");
    sesam_quit();
    qemu_exit(0);
}
