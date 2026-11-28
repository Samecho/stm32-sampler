#include "frame.h"

#include <assert.h>
#include <stdint.h>

static uint32_t get32(const uint8_t *bytes) {
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
        ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

int main(void) {
    Producer producer = {0};
    uint16_t samples[BLOCK_SAMPLES] = {0x0abc};
    SampleBlock a = collect(&producer, samples);
    queue_result(&producer, true);
    SampleBlock b = collect(&producer, samples);
    queue_result(&producer, false);
    SampleBlock c = collect(&producer, samples);
    assert(a.sequence == 0 && b.sequence == 1 && c.sequence == 2 && c.queue_drops == 1);
    assert(c.samples[0] == 0x0abc);
    assert(crc16((const uint8_t *)"123456789", 9) == 0x29b1);
    uint8_t wire[FRAME_BYTES];
    encode_frame(wire, &c, 3, 1000, FLAG_WATCHDOG);
    assert(wire[0] == 0xa5 && wire[1] == 0x5a && wire[2] == 1 && wire[3] == FLAG_WATCHDOG);
    assert(get32(wire + 4) == 2 && get32(wire + 8) == 1 && get32(wire + 12) == 3);
    assert(get32(wire + 16) == 1000 && wire[20] == BLOCK_SAMPLES);
    assert(wire[22] == 0xbc && wire[23] == 0x0a);
    assert((wire[87] << 8 | wire[86]) == crc16(wire, 86));
}
