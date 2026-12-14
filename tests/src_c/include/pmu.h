#ifndef VPSIM_TEST_PMU_H
#define VPSIM_TEST_PMU_H

#include <stdint.h>

/* Low-level AArch64 PMU access and benchmark primitives. */

static inline void pmu_compiler_barrier(void)
{
    __asm__ volatile("" ::: "memory");
}

static inline void pmu_isb(void)
{
    __asm__ volatile("isb" ::: "memory");
}

static inline void pmu_dsb(void)
{
    __asm__ volatile("dsb sy" ::: "memory");
}

static inline void pmu_init(void)
{
    uint64_t value;

    __asm__ volatile("mrs %0, PMCR_EL0" : "=r"(value));
    value |= (1ULL << 0) | (1ULL << 6) | (1ULL << 2);
    value &= ~(1ULL << 3);
    __asm__ volatile("msr PMCR_EL0, %0\n\tisb"
                     :: "r"(value) : "memory");

    value = 1ULL << 31;
    __asm__ volatile("msr PMCNTENSET_EL0, %0\n\tisb"
                     :: "r"(value) : "memory");
}

static inline uint64_t pmu_read_cycles(void)
{
    uint64_t value;

    __asm__ volatile("isb\n\tmrs %0, PMCCNTR_EL0\n\tisb"
                     : "=r"(value) :: "memory");
    return value;
}

/* Each load address depends on the value returned by the previous load. */
static inline uintptr_t pmu_run_dependent_load(uintptr_t address,
                                               uint64_t count)
{
    __asm__ volatile(
        "1: ldr %0, [%0]\n\t"
        "subs %1, %1, #1\n\t"
        "b.ne 1b"
        : "+r"(address), "+r"(count) :: "memory", "cc");
    return address;
}

/* Repeated stores to one address, followed by a completion barrier. */
static inline void pmu_run_store_sequence(volatile uint64_t *address,
                                          uint64_t value,
                                          uint64_t count)
{
    __asm__ volatile(
        "1: str %x1, [%2]\n\t"
        "subs %0, %0, #1\n\t"
        "b.ne 1b\n\t"
        "dsb sy"
        : "+r"(count) : "r"(value), "r"(address) : "memory", "cc");
}

/* Each ADD consumes the result of the preceding ADD. */
static inline uint64_t pmu_run_dependent_add(uint64_t count)
{
    uint64_t accumulator = 0;

    __asm__ volatile(
        "1: add %0, %0, #1\n\t"
        "subs %1, %1, #1\n\t"
        "b.ne 1b"
        : "+r"(accumulator), "+r"(count) :: "cc");
    return accumulator;
}

/* Empty decrement/branch loop used to estimate loop-control overhead. */
static inline void pmu_run_empty_loop(uint64_t count)
{
    __asm__ volatile("1: subs %0, %0, #1\n\tb.ne 1b"
                     : "+r"(count) :: "cc", "memory");
}

#endif
