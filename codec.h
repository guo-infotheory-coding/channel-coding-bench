#ifndef CHANNEL_CODEC_H
#define CHANNEL_CODEC_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* N = codeword length, K = message length, T = N - K (redundancy).
 * Input and output sizes: data[K] -> word[N], received[N] -> out[K].
 * Inputs are read-only. Write every output element. Indices start at 0.
 * Only the parameter pairs below are used for grading. */

/* Binary codes: N = 128 bits, K = 64 bits. Input/output bits are 0 or 1.
 * Decode: SNR is in dB (3, 4, 5). Each received value is a real BPSK
 * sample (0 -> +1, 1 -> -1) plus N(0, 10^(-SNR/10)) noise (variance).
 * The preliminary clean check supplies exact +/-1 with a nominal SNR of 5. */
void rm_encode(int N, int K, const uint16_t data[], uint16_t word[]);
void rm_decode(int N, int K, double SNR, const double received[], uint16_t out[]);
void ebch_encode(int N, int K, const uint16_t data[], uint16_t word[]);
void ebch_decode(int N, int K, double SNR, const double received[], uint16_t out[]);

/* Both RS topics: N = 1024 symbols, T = 128 redundant symbols, K = N - T.
 * erasures[0..count-1] lists the actual erased indices, 1 <= count <= T.
 * Unknown errors: at most floor(T/2) symbols. Their count is not passed. */
void rs_erasure_encode(int N, int T, const uint16_t data[], uint16_t word[]);
void rs_erasure_decode(int N, int T, const uint16_t received[],
                       const uint16_t erasures[], int count, uint16_t out[]);
void rs_error_encode(int N, int T, const uint16_t data[], uint16_t word[]);
void rs_error_decode(int N, int T, const uint16_t received[], uint16_t out[]);

#ifdef __cplusplus
}
#endif
#endif
