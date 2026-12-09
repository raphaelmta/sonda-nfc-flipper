#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "reader_rhythm.h"

static void test_fallback_without_events(void) {
    ReaderRhythm rhythm;
    reader_rhythm_init(&rhythm);
    assert(reader_rhythm_target_ms(&rhythm) == 250);
    assert(rhythm.rx_samples_total == 0);
    assert(rhythm.field_samples_total == 0);
}

static void test_frame_latency_increases_dwell(void) {
    ReaderRhythm rhythm;
    reader_rhythm_init(&rhythm);
    reader_rhythm_observe_rx(&rhythm, 400);
    assert(reader_rhythm_target_ms(&rhythm) == 500);
    assert(rhythm.rx_samples_total == 1);
}

static void test_field_period_needs_same_attempt(void) {
    ReaderRhythm rhythm;
    reader_rhythm_init(&rhythm);
    reader_rhythm_observe_field_off(&rhythm, 1, 100);
    reader_rhythm_observe_field_off(&rhythm, 2, 400);
    assert(reader_rhythm_target_ms(&rhythm) == 250);
    reader_rhythm_observe_field_off(&rhythm, 2, 700);
    assert(reader_rhythm_target_ms(&rhythm) == 650);
    assert(rhythm.field_samples_total == 1);
}

static void test_new_presentation_does_not_join_field_periods(void) {
    ReaderRhythm rhythm;
    reader_rhythm_init(&rhythm);
    reader_rhythm_observe_field_off(&rhythm, 1, 100);
    reader_rhythm_begin_presentation(&rhythm);
    reader_rhythm_observe_field_off(&rhythm, 1, 400);
    assert(rhythm.field_samples_total == 0);
    reader_rhythm_observe_field_off(&rhythm, 1, 700);
    assert(rhythm.field_samples_total == 1);
}

static void test_invalid_samples_and_clamp(void) {
    ReaderRhythm rhythm;
    reader_rhythm_init(&rhythm);
    reader_rhythm_observe_rx(&rhythm, 0);
    reader_rhythm_observe_rx(&rhythm, 3000);
    reader_rhythm_observe_field_off(&rhythm, 1, 10);
    reader_rhythm_observe_field_off(&rhythm, 1, 15);
    assert(reader_rhythm_target_ms(&rhythm) == 250);
    assert(rhythm.rx_samples_total == 0);
    assert(rhythm.field_samples_total == 0);
    reader_rhythm_observe_rx(&rhythm, 1800);
    assert(reader_rhythm_target_ms(&rhythm) == 1900);
    reader_rhythm_observe_field_off(&rhythm, 3, 10);
    reader_rhythm_observe_field_off(&rhythm, 3, 1010);
    assert(reader_rhythm_target_ms(&rhythm) == 2000);
}

static void test_old_outlier_expires(void) {
    ReaderRhythm rhythm;
    reader_rhythm_init(&rhythm);
    reader_rhythm_observe_rx(&rhythm, 1800);
    for(unsigned i = 0; i < READER_RHYTHM_WINDOW; i++) reader_rhythm_observe_rx(&rhythm, 200);
    assert(reader_rhythm_target_ms(&rhythm) == 300);
}

int main(void) {
    test_fallback_without_events();
    test_frame_latency_increases_dwell();
    test_field_period_needs_same_attempt();
    test_new_presentation_does_not_join_field_periods();
    test_invalid_samples_and_clamp();
    test_old_outlier_expires();
    puts("reader rhythm: 6 tests passed");
}
