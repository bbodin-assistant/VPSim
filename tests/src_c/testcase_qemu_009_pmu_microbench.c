/*
 * Bare-metal AArch64 PMU microbenchmark.
 *
 * Measures dependent load latency, repeated store cost, and dependent
 * integer-add latency for 1, 100, and 1,000,000 operations.
 *
 * This file is intentionally standalone: the existing tests/CMakeLists.txt
 * glob automatically discovers testcase_qemu_*.c. No build, XML, or platform
 * configuration changes are required.
 */
#include <stdint.h>
#include <printf.h>
#include <qemu.h>

#define OP_COUNT_SMALL 100ULL
#define OP_COUNT_LARGE 1000000ULL

/*
 * A pointer-chasing chain ensures each load depends on the preceding load.
 * It occupies about 8 MiB and is initialized before any timed region.
 */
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
    __asm__ volatile(
        "isb\n"
        "mrs %0, PMCCNTR_EL0\n"
        "isb\n"
        : "=r"(value)
        :
        : "memory");
    return value;
}

/*
 * Enable the PMU cycle counter at EL1.
 * PMCR_EL0.E  = enable PMU
 * PMCR_EL0.C  = reset cycle counter
 * PMCR_EL0.LC = use the long (64-bit) cycle counter
 * PMCR_EL0.D  = clear divide-by-64
 * PMCNTENSET_EL0[31] = enable cycle counter
 */
static void pmu_init(void)
{
    uint64_t value;

    __asm__ volatile("mrs %0, PMCR_EL0" : "=r"(value));
    value |= (1ULL << 0) | (1ULL << 6);
    value &= ~(1ULL << 3);
    value |= (1ULL << 2);
    __asm__ volatile("msr PMCR_EL0, %0\n\tisb" :: "r"(value) : "memory");

    value = (1ULL << 31);
    __asm__ volatile("msr PMCNTENSET_EL0, %0\n\tisb" :: "r"(value) : "memory");
}

static void init_load_chain(void)
{
    for (uint64_t i = 0; i < OP_COUNT_LARGE; ++i) {
        load_chain[i] = (uintptr_t)&load_chain[(i + 1) % OP_COUNT_LARGE];
    }
}

/* Exactly count dependent LDR instructions; loop-control instructions count too. */
static uint64_t measure_loads(uint64_t count)
{
    uintptr_t address = (uintptr_t)&load_chain[0];
    uint64_t start, end;

    compiler_barrier();
    start = pmu_read_cycles();
    __asm__ volatile(
        "1:\n\t"
        "ldr %0, [%0]\n\t"
        "subs %1, %1, #1\n\t"
        "b.ne 1b\n\t"
        : "+r"(address), "+r"(count)
        :
        : "memory", "cc");
    compiler_barrier();
    end = pmu_read_cycles();

    result_sink = address;
    return end - start;
}

/* Exactly count STR instructions to one fixed address, followed by a drain barrier. */
static uint64_t measure_stores(uint64_t count)
{
    uint64_t value = 0x123456789abcdef0ULL;
    volatile uint64_t *address = &store_target;
    uint64_t start, end;

    compiler_barrier();
    start = pmu_read_cycles();
    __asm__ volatile(
        "1:\n\t"
        "str %x0, [%1]\n\t"
        "subs %2, %2, #1\n\t"
        "b.ne 1b\n\t"
        "dsb sy\n\t"
        : 
        : "r"(value), "r"(address), "r"(count)
        : "memory", "cc");
    compiler_barrier();
    end = pmu_read_cycles();

    return end - start;
}

/* Exactly count dependent ADD instructions. */
static uint64_t measure_adds(uint64_t count)
{
    uint64_t accumulator = 0;
    uint64_t start, end;

    compiler_barrier();
    start = pmu_read_cycles();
    __asm__ volatile(
        "1:\n\t"
        "add %0, %0, #1\n\t"
        "subs %1, %1, #1\n\t"
        "b.ne 1b\n\t"
        : "+r"(accumulator), "+r"(count)
        :
        : "cc");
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
    __asm__ volatile(
        "1:\n\t"
        "subs %0, %0, #1\n\t"
        "b.ne 1b\n\t"
        : "+r"(count)
        :
        : "cc", "memory");
    compiler_barrier();
    end = pmu_read_cycles();

    return end - start;
}

static void print_result(const char *operation, uint64_t count,
                         uint64_t cycles, uint64_t baseline)
{
    printf_str(operation);
    printf_str(" count=");
    print_uint((unsigned long)count);
    printf_str(" cycles=");
    print_uint((unsigned long)cycles);
    printf_str(" empty_loop_cycles=");
    print_uint((unsigned long)baseline);
    printf_str(" cycles_per_op_x1000=");

    /* Integer-only output: thousandths of a cycle per operation. */
    if (count != 0) {
        print_uint((unsigned long)((cycles * 1000ULL) / count));
    } else {
        print_uint(0);
    }
    printf_char('\n');
}

static void run_case(const char *name, uint64_t count,
                     uint64_t (*measurement)(uint64_t))
{
    uint64_t baseline = measure_empty(count);
    uint64_t cycles = measurement(count);
    print_result(name, count, cycles, baseline);
}

void c_entry(void)
{
    printf_str("AArch64 PMU microbenchmark\n");

    pmu_init();
    init_load_chain();

    printf_str("Counter: PMCCNTR_EL0; dependent loads/adds; repeated stores\n");
    printf_str("Note: totals include loop control; store total includes DSB drain.\n");

    run_case("load", 1, measure_loads);
    run_case("load", OP_COUNT_SMALL, measure_loads);
    run_case("load", OP_COUNT_LARGE, measure_loads);

    run_case("store", 1, measure_stores);
    run_case("store", OP_COUNT_SMALL, measure_stores);
    run_case("store", OP_COUNT_LARGE, measure_stores);

    run_case("add", 1, measure_adds);
    run_case("add", OP_COUNT_SMALL, measure_adds);
    run_case("add", OP_COUNT_LARGE, measure_adds);

    printf_str("Benchmark complete\n");
    qemu_exit(0);
}
