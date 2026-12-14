/*
 * Bare-metal AArch64 PMU throughput/bandwidth-oriented microbenchmark.
 *
 * Uses independent operations to expose overlap:
 *   - sequential array loads and stores (report bytes/cycle x1000)
 *   - four independent integer accumulators (report operations/cycle x1000)
 *
 * The existing tests/CMakeLists.txt glob discovers testcase_qemu_*.c.
 */
#include <stdint.h>
#include <printf.h>
#include <qemu.h>

#define OP_COUNT_SMALL 100ULL
#define OP_COUNT_LARGE 1000000ULL

static uint64_t data[OP_COUNT_LARGE];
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

static void init_data(void)
{
    for (uint64_t i = 0; i < OP_COUNT_LARGE; ++i)
        data[i] = i + 1;
}

/* Sequential loads; four independent loads are issued per unrolled group. */
static uint64_t measure_load_bandwidth(uint64_t count)
{
    uint64_t i = 0, sum0 = 0, sum1 = 0, sum2 = 0, sum3 = 0;
    uint64_t start, end;
    compiler_barrier();
    start = pmu_read_cycles();
    for (; i + 4 <= count; i += 4) {
        sum0 += data[i];
        sum1 += data[i + 1];
        sum2 += data[i + 2];
        sum3 += data[i + 3];
    }
    for (; i < count; ++i)
        sum0 += data[i];
    compiler_barrier();
    end = pmu_read_cycles();
    result_sink = sum0 + sum1 + sum2 + sum3;
    return end - start;
}

/* Sequential independent stores to distinct cache-line locations. */
static uint64_t measure_store_bandwidth(uint64_t count)
{
    uint64_t i = 0, start, end;
    compiler_barrier();
    start = pmu_read_cycles();
    for (; i + 4 <= count; i += 4) {
        data[i] = i;
        data[i + 1] = i + 1;
        data[i + 2] = i + 2;
        data[i + 3] = i + 3;
    }
    for (; i < count; ++i)
        data[i] = i;
    __asm__ volatile("dsb sy" ::: "memory");
    compiler_barrier();
    end = pmu_read_cycles();
    return end - start;
}

/* Four independent dependency chains allow instruction-level overlap. */
static uint64_t measure_add_throughput(uint64_t count)
{
    uint64_t i = 0, a = 0, b = 0, c = 0, d = 0, start, end;
    compiler_barrier();
    start = pmu_read_cycles();
    for (; i + 4 <= count; i += 4) {
        a += 1;
        b += 1;
        c += 1;
        d += 1;
    }
    for (; i < count; ++i)
        a += 1;
    compiler_barrier();
    end = pmu_read_cycles();
    result_sink = a + b + c + d;
    return end - start;
}

static void run_case(const char *name, uint64_t count,
                     uint64_t (*measurement)(uint64_t), uint64_t bytes_per_op)
{
    uint64_t cycles = measurement(count);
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

void c_entry(void)
{
    printf_str("AArch64 PMU bandwidth/throughput-oriented benchmark\n");
    pmu_init();
    init_data();
    printf_str("Counter: PMCCNTR_EL0; independent operations; sequential memory\n");
    printf_str("Memory rates use 8 bytes per load/store. Store timing includes DSB.\n");

    run_case("load_bandwidth", 1, measure_load_bandwidth, 8);
    run_case("load_bandwidth", OP_COUNT_SMALL, measure_load_bandwidth, 8);
    run_case("load_bandwidth", OP_COUNT_LARGE, measure_load_bandwidth, 8);
    run_case("store_bandwidth", 1, measure_store_bandwidth, 8);
    run_case("store_bandwidth", OP_COUNT_SMALL, measure_store_bandwidth, 8);
    run_case("store_bandwidth", OP_COUNT_LARGE, measure_store_bandwidth, 8);
    run_case("add_throughput", 1, measure_add_throughput, 0);
    run_case("add_throughput", OP_COUNT_SMALL, measure_add_throughput, 0);
    run_case("add_throughput", OP_COUNT_LARGE, measure_add_throughput, 0);

    printf_str("Bandwidth benchmark complete\n");
    qemu_exit(0);
}
