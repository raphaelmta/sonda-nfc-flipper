#pragma once

#include <stdbool.h>
#include <stdint.h>

#define READER_RHYTHM_WINDOW 8

typedef struct {
    uint16_t required_ms[READER_RHYTHM_WINDOW];
    uint8_t count;
    uint8_t next;
    uint32_t rx_samples_total;
    uint32_t field_samples_total;
    uint32_t last_field_attempt;
    uint32_t last_field_elapsed_ms;
    bool has_last_field;
} ReaderRhythm;

void reader_rhythm_init(ReaderRhythm* rhythm);
void reader_rhythm_begin_presentation(ReaderRhythm* rhythm);
void reader_rhythm_observe_rx(ReaderRhythm* rhythm, uint32_t latency_ms);
void reader_rhythm_observe_field_off(
    ReaderRhythm* rhythm, uint32_t attempt, uint32_t elapsed_ms);
uint32_t reader_rhythm_target_ms(const ReaderRhythm* rhythm);
