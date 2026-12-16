// (local) AVX-512 VBMI + BITALG + VNNI + GFNI rows of IQ2_XXS, IQ2_XS and IQ2_S (ggml types 16, 17, 22) for the DeepSeek CPU
// lane: ggml-cpu's vec_dot bit for bit.  Their own TU (/arch:AVX512 /fp:strict on MSVC).  The caller checks CPUID.
#pragma once

#include <cstddef>
#include <cstdint>

namespace strata::ds4::iq2z {

/// True when this build has the rows and they take this ggml type.
bool takes(int type);
/// out[t][r] for rows [r0, r1) of w (rb bytes a row, n values) against nt q8_K activations.
void rows(int type, const uint8_t* w, size_t rb, int n, const void* const* act, int nt, float* const* out, int r0, int r1);
/// gate and up with the SwiGLU product (limit > 0: the clamps before it) into ff[t][r].
void gate_up(int type, const uint8_t* gate, const uint8_t* up, size_t rb, int n, const void* const* act, int nt,
             float* const* ff, int r0, int r1, float limit);

}  // namespace strata::ds4::iq2z
