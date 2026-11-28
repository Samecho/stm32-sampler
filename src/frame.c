#include "frame.h"

SampleBlock collect(Producer *producer, const volatile uint16_t *samples) {
    SampleBlock block = {.sequence = producer->next_sequence++, .queue_drops = producer->drops};
    for (size_t i = 0; i < BLOCK_SAMPLES; ++i) {
        block.samples[i] = samples[i];
    }
    return block;
}

void queue_result(Producer *producer, bool queued) {
    if (!queued) {
        producer->drops++;
    }
}

static void little_endian(uint8_t *output, uint32_t word, size_t bytes) {
    for (size_t i = 0; i < bytes; ++i) {
        output[i] = (uint8_t)(word >> (8 * i));
    }
}

uint16_t crc16(const uint8_t *buffer, size_t length) {
    uint16_t crc = 0xffff;
    for (size_t i = 0; i < length; ++i) {
        crc ^= (uint16_t)buffer[i] << 8;
        for (unsigned bit = 0; bit < 8; ++bit) {
            crc = (uint16_t)((crc << 1) ^ ((crc & 0x8000) ? 0x1021 : 0));
        }
    }
    return crc;
}

void encode_frame(uint8_t output[FRAME_BYTES], const SampleBlock *block, uint32_t uart_drops, uint32_t rate, uint8_t flags) {
    output[0] = 0xa5;
    output[1] = 0x5a;
    output[2] = 1;
    output[3] = flags;
    little_endian(output + 4, block->sequence, 4);
    little_endian(output + 8, block->queue_drops, 4);
    little_endian(output + 12, uart_drops, 4);
    little_endian(output + 16, rate, 4);
    little_endian(output + 20, BLOCK_SAMPLES, 2);
    for (size_t i = 0; i < BLOCK_SAMPLES; ++i) {
        little_endian(output + 22 + 2 * i, block->samples[i], 2);
    }
    little_endian(output + FRAME_BYTES - 2, crc16(output, FRAME_BYTES - 2), 2);
}
