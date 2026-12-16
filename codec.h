#ifndef CHANNEL_CODEC_H
#define CHANNEL_CODEC_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* All inputs are read-only. Write every output element. */
void rm_encode(const uint16_t data[64], uint16_t word[128]);
void rm_decode(const uint16_t received[128], uint16_t out[64]);
void ebch_encode(const uint16_t data[64], uint16_t word[128]);
void ebch_decode(const uint16_t received[128], uint16_t out[64]);
void rs_erasure_encode(const uint16_t data[896], uint16_t word[1024]);
void rs_erasure_decode(const uint16_t received[1024], const uint16_t erasures[],
                       int count, uint16_t out[896]);
void rs_error_encode(const uint16_t data[896], uint16_t word[1024]);
void rs_error_decode(const uint16_t received[1024], uint16_t out[896]);

#ifdef __cplusplus
}
#endif
#endif
