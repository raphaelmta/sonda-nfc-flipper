#include "reader_rhythm.h"

#include <string.h>

#define READER_RHYTHM_MIN_MS 250U
#define READER_RHYTHM_MAX_MS 2000U

static void reader_rhythm_add(ReaderRhythm* rhythm, uint32_t required_ms) {
    if(required_ms > READER_RHYTHM_MAX_MS) required_ms = READER_RHYTHM_MAX_MS;
    rhythm->required_ms[rhythm->next] = (uint16_t)required_ms;
    rhythm->next = (rhythm->next + 1) % READER_RHYTHM_WINDOW;
    if(rhythm->count < READER_RHYTHM_WINDOW) rhythm->count++;
}

void reader_rhythm_init(ReaderRhythm* rhythm) {
    memset(rhythm, 0, sizeof(*rhythm));
}

void reader_rhythm_begin_presentation(ReaderRhythm* rhythm) {
    rhythm->has_last_field = false;
}

void reader_rhythm_observe_rx(ReaderRhythm* rhythm, uint32_t latency_ms) {
    if(latency_ms < 10 || latency_ms > 1800) return;
    reader_rhythm_add(rhythm, latency_ms + 100);
    rhythm->rx_samples_total++;
}

void reader_rhythm_observe_field_off(
    ReaderRhythm* rhythm, uint32_t attempt, uint32_t elapsed_ms) {
    if(rhythm->has_last_field && rhythm->last_field_attempt == attempt &&
       elapsed_ms >= rhythm->last_field_elapsed_ms) {
        uint32_t period = elapsed_ms - rhythm->last_field_elapsed_ms;
        if(period >= 20 && period <= 1000) {
            reader_rhythm_add(rhythm, period * 2 + 50);
            rhythm->field_samples_total++;
        }
    }
    rhythm->has_last_field = true;
    rhythm->last_field_attempt = attempt;
    rhythm->last_field_elapsed_ms = elapsed_ms;
}

uint32_t reader_rhythm_target_ms(const ReaderRhythm* rhythm) {
    uint32_t target = READER_RHYTHM_MIN_MS;
    for(uint8_t i = 0; i < rhythm->count; i++)
        if(rhythm->required_ms[i] > target) target = rhythm->required_ms[i];
    return target;
}
