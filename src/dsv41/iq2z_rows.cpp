// (local) IQ2_XXS / IQ2_XS / IQ2_S rows for the DeepSeek CPU lane.  A block's 32 grid entries are looked up together: every byte
// of the three grids is 0x08, 0x19 or 0x2b, so an entry is eight 2-bit codes (a word) and the grid a table of words in
// registers' reach (vpermt2w); the codes become bytes by vpmultishiftqb + vpermb.  The signs of a 64-value chunk are one mask
// (vpshufbitqmb over bytes whose parity bit vgf2p8affineqb filled in, or the block's own bytes for IQ2_S).  The fused signs /
// scales preparation and the row stream's prefetch are in the manner of Project Maya's IQ2_XXS rows (maya_iq1v_rows.cpp, MIT).
// The integer sums fold to ggml's eight AVX2 lanes and the float additions are in ggml's order, so a row is ggml-cpu's
// vec_dot bit for bit (ds4_gg_bench --expert mode 4 against mode 0).
// Do not widen an xmm by _mm512_castsi128_si512 here: MSVC stores 16 bytes and loads 64 back from the stack, a failed store
// forward every block (measured: 11 ns a block against 5).
#include "iq2z_rows.hpp"

#if defined(__x86_64__) || defined(_M_X64)
#define GGML_COMMON_DECL_CPP
#define GGML_COMMON_IMPL_CPP
#include "ggml-common.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <immintrin.h>

#if defined(__GNUC__) || defined(__clang__)
#define Z_TARGET __attribute__((target("avx512f,avx512bw,avx512vl,avx512dq,avx512vbmi,avx512bitalg,avx512vnni,gfni,avx2,fma,f16c")))
#define Z_FI Z_TARGET __attribute__((always_inline)) inline
#define Z_NOINLINE Z_TARGET __attribute__((noinline))
#else
#define Z_FI __forceinline
#define Z_NOINLINE __declspec(noinline)
#endif

namespace strata::ds4::iq2z {
namespace {

constexpr int kTile = 64, kMaxTok = 64;

template <int N> struct CodeTab {   // a grid of N entries as N 16-bit code words
    alignas(64) uint16_t c[N];
    bool ok = true;
    explicit CodeTab(const uint64_t* grid) {
        for (int e = 0; e < N; ++e) {
            c[e] = 0;
            for (int k = 0; k < 8; ++k) {
                const int x = (int) ((grid[e] >> (8 * k)) & 255);
                if (x != 0x08 && x != 0x19 && x != 0x2b) ok = false;
                c[e] = (uint16_t) (c[e] | (x == 0x08 ? 0 : x == 0x19 ? 1 : 2) << (2 * k));
            }
        }
    }
};
const CodeTab<256> kXxs(iq2xxs_grid);
const CodeTab<512> kXs(iq2xs_grid);
const CodeTab<1024> kS(iq2s_grid);

struct Tabs {
    alignas(64) uint16_t place[4][32];   // chunk p's eight code words, four times each
    alignas(64) uint64_t perm[4][8];     // chunk p's two qwords of signs, four times each
    alignas(64) uint8_t bit8[64];        // value b's bit in a qword of four sign bytes (IQ2_XXS)
    alignas(64) uint8_t bit16[64];       // ... of four words with the signs in the high bytes (IQ2_XS)
    alignas(64) uint8_t fld[64];         // IQ2_XXS: the four 7-bit sign indices of a qword
    alignas(64) uint8_t grid[64];        // IQ2_XXS: the 32 grid bytes, to words
    alignas(64) uint8_t sc8[4][64];      // chunk p's scales in eight qwords, each for 32 values (IQ2_XXS)
    alignas(64) uint8_t sc1[4][64];      // chunk p's scales in 16 bytes, each for 16 values
    alignas(64) uint8_t hi2[64];         // IQ2_S: entry k's two high bits into bits 8-9 of word k
    constexpr Tabs() : place(), perm(), bit8(), bit16(), fld(), grid(), sc8(), sc1(), hi2() {
        for (int p = 0; p < 4; ++p) {
            for (int k = 0; k < 32; ++k) place[p][k] = (uint16_t) (8 * p + k / 4);
            for (int k = 0; k < 8; ++k) perm[p][k] = (uint64_t) (2 * p + k / 4);
            for (int b = 0; b < 64; ++b) {
                sc8[p][b] = (uint8_t) (8 * (2 * p + b / 32));
                sc1[p][b] = (uint8_t) (4 * p + b / 16);
            }
        }
        for (int b = 0; b < 64; ++b) {
            bit8[b] = (uint8_t) (8 * ((b / 8) % 4) + b % 8);
            bit16[b] = (uint8_t) (16 * ((b / 8) % 4) + 8 + b % 8);
            fld[b] = (uint8_t) (b % 8 < 4 ? 32 + 7 * (b % 8) : 0);
            const int k = b / 2;   // (entry k: byte k % 4 of qword k / 4)
            grid[b] = (uint8_t) (8 * (k / 4) + k % 4);
            hi2[b] = (uint8_t) (b & 1 ? 2 * k : 0);
        }
    }
};
constexpr Tabs kT{};
constexpr __mmask64 kEven = 0x5555555555555555ull, kOdd = 0xAAAAAAAAAAAAAAAAull;

Z_FI __m512i ld(const void* p) { return _mm512_load_si512(p); }

// the code words of 32 indices (the bits of a word above the index are ignored)
template <int N> Z_FI __m512i look(const uint16_t* t, __m512i ix) {
    if constexpr (N == 64) return _mm512_permutex2var_epi16(ld(t), ix, ld(t + 32));
    else
        return _mm512_mask_blend_epi16(_mm512_test_epi16_mask(ix, _mm512_set1_epi16((short) (N / 2))), look<N / 2>(t, ix),
                                       look<N / 2>(t + N / 2, ix));
}
template <int P> Z_FI __m512i code_bytes(__m512i c) {   // chunk P's 64 grid bytes (vpermb reads six bits: the table repeats every four)
    const __m512i w = _mm512_permutexvar_epi16(ld(kT.place[P]), c);
    return _mm512_permutexvar_epi8(_mm512_multishift_epi64_epi8(_mm512_set1_epi64(0x0E0C0A0806040200ll), w),
                                   _mm512_set1_epi32(0x002B1908));
}
Z_FI __m512i scales16(const uint8_t* s) {   // eight bytes of two 4-bit scales -> 2s + 1 in the 16 bytes of every lane
    const __m128i s8 = _mm_loadl_epi64((const __m128i*) s);
    const __m128i s4 = _mm_and_si128(_mm_unpacklo_epi8(s8, _mm_srli_epi16(s8, 4)), _mm_set1_epi8(15));
    return _mm512_broadcast_i32x4(_mm_or_si128(_mm_add_epi8(s4, s4), _mm_set1_epi8(1)));
}

struct Dec { __m512i C, S, SC; };   // a block's codes, signs and scales

template <int TY> struct F;
template <> struct F<16> {   // d, 8 x (4 grid bytes, 4 x 7-bit sign index + 4-bit scale)
    static constexpr int bytes = 66;
    static Z_FI void prep(const uint8_t* b, Dec& d) {
        const __m512i q = _mm512_loadu_si512(b + 2);
        d.C = look<256>(kXxs.c, _mm512_maskz_permutexvar_epi8(kEven, ld(kT.grid), q));
        d.S = _mm512_gf2p8affine_epi64_epi8(_mm512_multishift_epi64_epi8(ld(kT.fld), q), _mm512_set1_epi64(0x010204081020407Fll), 0);
        d.SC = _mm512_or_si512(_mm512_srli_epi64(q, 59), _mm512_set1_epi64(1));
    }
    template <int P> static Z_FI __mmask64 neg(const uint8_t*, const Dec& d) {
        return _mm512_bitshuffle_epi64_mask(_mm512_permutexvar_epi64(ld(kT.perm[P]), d.S), ld(kT.bit8));
    }
    template <int P> static Z_FI __m512i sc(const Dec& d) { return _mm512_maskz_permutexvar_epi8(kEven, ld(kT.sc8[P]), d.SC); }
};
template <> struct F<17> {   // d, 32 words (9-bit grid index | 7-bit sign index << 9), 16 4-bit scales
    static constexpr int bytes = 74;
    static Z_FI void prep(const uint8_t* b, Dec& d) {
        const __m512i q = _mm512_loadu_si512(b + 2);
        d.C = look<512>(kXs.c, q);
        d.S = _mm512_gf2p8affine_epi64_epi8(q, _mm512_set1_epi64(0x02040810204080FEll), 0);   // (bits 1-7 of the high bytes)
        d.SC = scales16(b + 66);
    }
    template <int P> static Z_FI __mmask64 neg(const uint8_t*, const Dec& d) {
        return _mm512_bitshuffle_epi64_mask(_mm512_permutexvar_epi64(ld(kT.perm[P]), d.S), ld(kT.bit16));
    }
    template <int P> static Z_FI __m512i sc(const Dec& d) { return _mm512_maskz_permutexvar_epi8(kEven, ld(kT.sc1[P]), d.SC); }
};
template <> struct F<22> {   // d, 32 grid bytes, 32 sign bytes, 32 x two more index bits, 16 4-bit scales
    static constexpr int bytes = 82;
    static Z_FI void prep(const uint8_t* b, Dec& d) {
        long long h;
        std::memcpy(&h, b + 66, 8);
        const __m512i hi = _mm512_maskz_multishift_epi64_epi8(kOdd, ld(kT.hi2), _mm512_set1_epi64(h));
        d.C = look<1024>(kS.c, _mm512_or_si512(_mm512_cvtepu8_epi16(_mm256_loadu_si256((const __m256i*) (b + 2))), hi));
        d.S = d.C;
        d.SC = scales16(b + 74);
    }
    template <int P> static Z_FI __mmask64 neg(const uint8_t* b, const Dec&) {
        uint64_t m;
        std::memcpy(&m, b + 34 + 8 * P, 8);
        return _cvtu64_mask64(m);
    }
    template <int P> static Z_FI __m512i sc(const Dec& d) { return _mm512_maskz_permutexvar_epi8(kEven, ld(kT.sc1[P]), d.SC); }
};

template <int TY, int NT, int P>
Z_FI void chunk(const uint8_t* b, const Dec& d, const block_q8_K* const* y, int i, __m512i* acc) {
    const __m512i g = code_bytes<P>(d.C), sc = F<TY>::template sc<P>(d);
    const __mmask64 neg = F<TY>::template neg<P>(b, d);
    for (int t = 0; t < NT; ++t) {
        const __m512i yv = _mm512_loadu_si512(y[t][i].qs + 64 * P);
        acc[t] = _mm512_dpwssd_epi32(acc[t], _mm512_maddubs_epi16(g, _mm512_mask_sub_epi8(yv, neg, _mm512_setzero_si512(), yv)), sc);
    }
}

template <int TY, int NT>
Z_NOINLINE void rows_n(const uint8_t* w, size_t rb, int nb, const block_q8_K* const* y, float* const* out, int nr) {
    for (int r = 0; r < nr; ++r) {
        const uint8_t* b = w + (size_t) r * rb;
        __m256 accf[NT];
        for (int t = 0; t < NT; ++t) accf[t] = _mm256_setzero_ps();
        for (int i = 0; i < nb; ++i, b += F<TY>::bytes) {
            _mm_prefetch((const char*) b + 512, _MM_HINT_T0);
            _mm_prefetch((const char*) b + 576, _MM_HINT_T0);
            Dec d;
            F<TY>::prep(b, d);
            __m512i a[NT];
            for (int t = 0; t < NT; ++t) a[t] = _mm512_setzero_si512();
            chunk<TY, NT, 0>(b, d, y, i, a);
            chunk<TY, NT, 1>(b, d, y, i, a);
            chunk<TY, NT, 2>(b, d, y, i, a);
            chunk<TY, NT, 3>(b, d, y, i, a);
            uint16_t dh;
            std::memcpy(&dh, b, 2);
            const float dx = _mm_cvtss_f32(_mm_cvtph_ps(_mm_cvtsi32_si128((int) dh)));
            for (int t = 0; t < NT; ++t) {
                const __m256i s = _mm256_add_epi32(_mm512_castsi512_si256(a[t]), _mm512_extracti64x4_epi64(a[t], 1));
                accf[t] = _mm256_fmadd_ps(_mm256_set1_ps(dx * y[t][i].d), _mm256_cvtepi32_ps(s), accf[t]);
            }
        }
        for (int t = 0; t < NT; ++t) {   // ggml's hsum_float_8
            __m128 h = _mm_add_ps(_mm256_extractf128_ps(accf[t], 1), _mm256_castps256_ps128(accf[t]));
            h = _mm_add_ps(h, _mm_movehl_ps(h, h));
            h = _mm_add_ss(h, _mm_movehdup_ps(h));
            out[t][r] = 0.125f * _mm_cvtss_f32(h);
        }
    }
}

template <int TY>
void rows_t(const uint8_t* w, size_t rb, int nb, const block_q8_K* const* y, int nt, float* const* out, int nr) {
    for (int t = 0; t < nt;) {
        const int left = nt - t, k = left >= 7 || left == 4 ? 4 : left >= 5 ? 3 : left;   // 5 = 3 + 2, 6 = 3 + 3, 7 = 4 + 3
        switch (k) {
            case 4: rows_n<TY, 4>(w, rb, nb, y + t, out + t, nr); break;
            case 3: rows_n<TY, 3>(w, rb, nb, y + t, out + t, nr); break;
            case 2: rows_n<TY, 2>(w, rb, nb, y + t, out + t, nr); break;
            default: rows_n<TY, 1>(w, rb, nb, y + t, out + t, nr); break;
        }
        t += k;
    }
}
void rows_any(int type, const uint8_t* w, size_t rb, int nb, const block_q8_K* const* y, int nt, float* const* out, int nr) {
    if (type == 16) rows_t<16>(w, rb, nb, y, nt, out, nr);
    else if (type == 17) rows_t<17>(w, rb, nb, y, nt, out, nr);
    else rows_t<22>(w, rb, nb, y, nt, out, nr);
}

}  // namespace

bool takes(int type) { return type == 16 ? kXxs.ok : type == 17 ? kXs.ok : type == 22 ? kS.ok : false; }

void rows(int type, const uint8_t* w, size_t rb, int n, const void* const* act, int nt, float* const* out, int r0, int r1) {
    for (int t0 = 0; t0 < nt; t0 += kMaxTok) {
        const int k = std::min(kMaxTok, nt - t0);
        const block_q8_K* y[kMaxTok];
        float* o[kMaxTok];
        for (int t = 0; t < k; ++t) {
            y[t] = (const block_q8_K*) act[t0 + t];
            o[t] = out[t0 + t] + r0;
        }
        rows_any(type, w + (size_t) r0 * rb, rb, n / QK_K, y, k, o, r1 - r0);
    }
}

void gate_up(int type, const uint8_t* gate, const uint8_t* up, size_t rb, int n, const void* const* act, int nt,
             float* const* ff, int r0, int r1, float limit) {
    constexpr int kT4 = 4;
    float g[kT4][kTile], u[kT4][kTile];
    float *gp[kT4], *uo[kT4];
    for (int t = 0; t < kT4; ++t) {
        gp[t] = g[t];
        uo[t] = u[t];
    }
    for (int t0 = 0; t0 < nt;) {
        const int left = nt - t0, k = left >= 7 || left == 4 ? 4 : left >= 5 ? 3 : left;
        const block_q8_K* y[kT4];
        for (int t = 0; t < k; ++t) y[t] = (const block_q8_K*) act[t0 + t];
        for (int b = r0; b < r1; b += kTile) {
            const int nr = std::min(kTile, r1 - b);
            rows_any(type, gate + (size_t) b * rb, rb, n / QK_K, y, k, gp, nr);
            rows_any(type, up + (size_t) b * rb, rb, n / QK_K, y, k, uo, nr);
            for (int t = 0; t < k; ++t)
                for (int r = 0; r < nr; ++r) {
                    float gv = g[t][r], uv = u[t][r];
                    if (limit > 0.0f) {
                        gv = gv < limit ? gv : limit;
                        uv = uv < -limit ? -limit : (uv > limit ? limit : uv);
                    }
                    ff[t0 + t][b + r] = gv / (1.0f + std::exp(-gv)) * uv;
                }
        }
        t0 += k;
    }
}

}  // namespace strata::ds4::iq2z
#else
namespace strata::ds4::iq2z {
bool takes(int) { return false; }
void rows(int, const uint8_t*, size_t, int, const void* const*, int, float* const*, int, int) {}
void gate_up(int, const uint8_t*, const uint8_t*, size_t, int, const void* const*, int, float* const*, int, int, float) {}
}  // namespace strata::ds4::iq2z
#endif
