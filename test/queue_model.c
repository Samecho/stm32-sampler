#include "frame.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

enum { QUEUE_LENGTH = 8, BLOCK_INTERVAL_US = 32000, END_US = 10000000 };

static void simulate(unsigned baud) {
    const uint64_t duration = ((uint64_t)FRAME_BYTES * 10000000 + baud - 1) / baud;
    uint64_t produce_at = BLOCK_INTERVAL_US;
    uint64_t finish_at = UINT64_MAX;
    uint16_t samples[BLOCK_SAMPLES] = {0};
    Producer producer = {0};
    SampleBlock queue[QUEUE_LENGTH], pending = {0};
    unsigned head = 0, size = 0, sent = 0, observed = 0, previous_seq = 0;

    for (uint64_t now; (now = produce_at < finish_at ? produce_at : finish_at) <= END_US;) {
        if (now == produce_at) {
            SampleBlock block = collect(&producer, samples);
            bool queued = size < QUEUE_LENGTH;
            if (queued) {
                queue[(head + size) % QUEUE_LENGTH] = block;
                size++;
            }
            queue_result(&producer, queued);
            produce_at += BLOCK_INTERVAL_US;
        }
        if (now == finish_at) {
            observed += sent ? pending.sequence - previous_seq - 1 : pending.sequence;
            assert(observed == pending.queue_drops);
            previous_seq = pending.sequence;
            sent++;
            finish_at = UINT64_MAX;
        }
        if (finish_at == UINT64_MAX && size) {
            pending = queue[head];
            head = (head + 1) % QUEUE_LENGTH;
            size--;
            finish_at = now + duration;
        }
    }
    unsigned outstanding = size + (finish_at != UINT64_MAX);
    assert(producer.next_sequence == sent + producer.drops + outstanding);
    assert((producer.drops > 0) == (duration > BLOCK_INTERVAL_US));
    printf("%u,%u,%u,%u,%u,%u\n", baud, producer.next_sequence, sent, producer.drops, outstanding, observed);
}

int main(void) {
    puts("baud,generated,sent,dropped,pending,observed_drops");
    simulate(115200);
    simulate(9600);
}
