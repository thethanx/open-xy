#pragma once
// Kit 030: one quadrature sine-table pass over a block, two partials at once:
// acc[i] += table[ph]*c + table[ph+quarter]*s, phase and both gains ramping.
// On the Blackfin it is hand pipelined; elsewhere it is the plain loop.
#include <opxy/math/Q31.hpp>
#include <opxy/core/Types.hpp>
#include <opxy/audio.hpp>

namespace opxy {
namespace sine_pass {
static const unsigned shift = 20;     // table index = phase >> shift
static const unsigned quarter = 1024; // entries in a quarter turn
static_assert(shift == 20 && quarter == 1024, "the Blackfin loop hard-codes them");

inline __attribute__((noinline)) void pair(i32* __restrict acc, const i32* table, u32 pa, u32 ia, i32 c, i32 dc,
                                         i32 s, i32 ds) {
#if defined(__bfin__)
    // Kit 030: the same loop by hand, software pipelined. The next table index
    // is moved into its pointer register three instructions before it is used,
    // so the Blackfin's register-to-pointer stall is gone, and the sum stays in
    // data registers. Same operations in the same order: bit-identical.
    pa += ia;
    const i32* p = table + (pa >> shift);
    const i32* q = 0;
    __asm__ volatile(
        "LSETUP (1f, 2f) LC1 = %[n];\n"
        "1: R3 = [%[p]];\n"
        "R0 = [%[p] + 0x1000];\n"  // quarter * 4 bytes
        "%[pa] = %[pa] + %[ia];\n"
        "%[c] = %[c] + %[dc];\n"
        "%[s] = %[s] + %[ds];\n"
        "R3 = R3 * %[c] (T);\n"
        "R0 = R0 * %[s] (T);\n"
        "R3 = R3 + R0;\n"
        "R0 = %[pa] >> 20;\n"  // shift
        "%[q] = R0;\n"
        "R0 = [%[acc]];\n"
        "R0 = R0 + R3;\n"
        "[%[acc]++] = R0;\n"
        "2: %[p] = %[t] + (%[q] << 2);\n"
        : [acc] "+a"(acc), [p] "+a"(p), [q] "+a"(q), [pa] "+d"(pa), [c] "+d"(c), [s] "+d"(s)
        : [ia] "d"(ia), [dc] "d"(dc), [ds] "d"(ds), [t] "a"(table), [n] "a"(block_frames)
        : "R0", "R3", "LC1", "LT1", "LB1", "ASTAT", "CC", "memory");
#else
    for (unsigned i = 0; i < block_frames; ++i) {
        pa += ia;
        c += dc;
        s += ds;
        const i32* const p = table + (pa >> shift);
        acc[i] += q31::multiply(p[0], c) + q31::multiply(p[quarter], s);
    }
#endif
}

}  // namespace sine_pass
}  // namespace opxy
