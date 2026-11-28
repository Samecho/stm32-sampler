#ifndef SAMPLER_FRAME_H
#define SAMPLER_FRAME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { BLOCK_SAMPLES = 32, FRAME_BYTES = 88 };
enum { FLAG_WATCHDOG = 1, FLAG_POLLING = 2 };

typedef struct {
    uint32_t sequence;
    uint32_t queue_drops;
    uint16_t samples[BLOCK_SAMPLES];
} SampleBlock;

typedef struct {
    uint32_t next_sequence;
    uint32_t drops;
} Producer;

SampleBlock collect(Producer *producer, const volatile uint16_t *samples);
void queue_result(Producer *producer, bool queued);
void encode_frame(uint8_t output[FRAME_BYTES], const SampleBlock *block, uint32_t uart_drops, uint32_t rate, uint8_t flags);
uint16_t crc16(const uint8_t *buffer, size_t length);

#endif
