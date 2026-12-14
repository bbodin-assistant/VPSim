/*
 * Bare-metal AArch64 PMU latency-oriented microbenchmark.
 *
 * Measures dependent load latency, dependent integer-add latency, and
 * serialized store-sequence cost for 1, 100, and 1,000,000 operations.
 * The existing tests/CMakeLists.txt glob discovers testcase_qemu_*.c.
 */
#include <stdint.h>
#include <printf.h>
#include <qemu.h>

#define OP_COUNT_SMALL 100ULL
#define OP_COUNT_LARGE 1000000ULL

static uintptr_t load_chain[OP_COUNT_LARGE];
static volatile uint64_t store_target;
static volatile uint64_t result_sink;

static inline void compiler_barrier(void)
{
    __asm__ volatile("" ::: "memory");
}

static inline uint64_t pmu_read_cycles(void)
{
    uint64_t value;
    __asm__ volatile("isb\n\tmrs %0, PMCCNTR_EL0\n\tisb"
                     : "=r"(value) :: "memory");
    return value;
}

static void pmu_init(void)
{
    uint64_t value;
    __asm__ volatile("mrs %0, PMCR_EL0" : "=r"(value));
    value |= (1ULL << 0) | (1ULL << 6) | (1ULL << 2);
    value &= ~(1ULL << 3);
    __asm__ volatile("msr PMCR_EL0, %0\n\tisb" :: "r"(value) : "memory");
    value = 1ULL << 31;
    __asm__ volatile("msr PMCNTENSET_EL0, %0\n\tisb" :: "r"(value) : "memory");
}

static void init_load_chain(void)
{
    for (uint64_t i = 0; i < OP_COUNT_LARGE; ++i)
        load_chain[i] = (uintptr_t)&load_chain[(i + 1) % OP_COUNT_LARGE];
}

/* Each load address depends on the value returned by the previous load. */
static uint64_t measure_load_latency(uint64_t count)
{
    uintptr_t address = (uintptr_t)&load_chain[0];
    uint64_t start, end;
    compiler_barrier();
    start = pmu_read_cycles();
    __asm__ volatile(
        "1: ldr %0, [%0]\n\t"
        "subs %1, %1, #1\n\t"
        "b.ne 1b"
        : "+r"(address), "+r"(count) :: "memory", "cc");
    compiler_barrier();
    end = pmu_read_cycles();
    result_sink = address;
    return end - start;
}

/* Repeated same-address stores, then DSB to include completion/drain cost.
 * This is a serialized store-sequence metric, not isolated store latency.
 */
static uint64_t measure_store_sequence(uint64_t count)
{
    uint64_t value = 0x123456789abcdef0ULL;
    volatile uint64_t *address = &store_target;
    uint64_t start, end;
    compiler_barrier();
    start = pmu_read_cycles();
    __asm__ volatile(
        "1: str %x1, [%2]\n\t"
        "subs %0, %0, #1\n\t"
        "b.ne 1b\n\t"
        "dsb sy"
        : "+r"(count) : "r"(value), "r"(address) : "memory", "cc");
    compiler_barrier();
    end = pmu_read_cycles();
    return end - start;
}

/* Each ADD consumes the preceding ADD result, forming a dependency chain. */
static uint64_t measure_add_latency(uint64_t count)
{
    uint64_t accumulator = 0, start, end;
    compiler_barrier();
    start = pmu_read_cycles();
    __asm__ volatile(
        "1: add %0, %0, #1\n\t"
        "subs %1, %1, #1\n\t"
        "b.ne 1b"
        : "+r"(accumulator), "+r"(count) :: "cc");
    compiler_barrier();
    end = pmu_read_cycles();
    result_sink = accumulator;
    return end - start;
}

static uint64_t measure_empty(uint64_t count)
{
    uint64_t start, end;
    compiler_barrier();
    start = pmu_read_cycles();
    __asm__ volatile("1: subs %0, %0, #1\n\tb.ne 1b"
                     : "+r"(count) :: "cc", "memory");
    compiler_barrier();
    end = pmu_read_cycles();
    return end - start;
}

static void run_case(const char *name, uint64_t count,
                     uint64_t (*measurement)(uint64_t))
{
    uint64_t baseline = measure_empty(count);
    uint64_t cycles = measurement(count);
    printf_str(name);
    printf_str(" count="); print_uint((unsigned long)count);
    printf_str(" cycles="); print_uint((unsigned long)cycles);
    printf_str(" empty_loop_cycles="); print_uint((unsigned long)baseline);
    printf_str(" cycles_per_op_x1000=");
    print_uint((unsigned long)((cycles * 1000ULL) / count));
    printf_char('\n');
}

void c_entry(void)
{
    printf_str("AArch64 PMU latency-oriented benchmark\n");
    pmu_init();
    init_load_chain();
    printf_str("Counter: PMCCNTR_EL0; dependent loads/adds; serialized stores\n");
    printf_str("Totals include loop control; store sequence includes DSB drain.\n");

    run_case("load_latency", 1, measure_load_latency);
    run_case("load_latency", OP_COUNT_SMALL, measure_load_latency);
    run_case("load_latency", OP_COUNT_LARGE, measure_load_latency);
    run_case("store_sequence", 1, measure_store_sequence);
    run_case("store_sequence", OP_COUNT_SMALL, measure_store_sequence);
    run_case("store_sequence", OP_COUNT_LARGE, measure_store_sequence);
    run_case("add_latency", 1, measure_add_latency);
    run_case("add_latency", OP_COUNT_SMALL, measure_add_latency);
    run_case("add_latency", OP_COUNT_LARGE, measure_add_latency);

    printf_str("Latency benchmark complete\n");
    qemu_exit(0);
}
