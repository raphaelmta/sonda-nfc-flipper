#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "uid_candidates.h"

static void test_sequence_and_pause(void) {
    UidCandidates s;
    uid_candidates_init(&s, UidModeSequential, 0x01234567);
    assert(s.current == 0x01234567);
    assert(s.attempt == 1);
    assert(!uid_candidates_advance(&s));
    uid_candidates_start(&s);
    assert(uid_candidates_advance(&s));
    assert(s.previous == 0x01234567);
    assert(s.current == 0x01234568);
    assert(s.attempt == 2);
    uid_candidates_pause(&s);
    assert(!uid_candidates_advance(&s));
}

static void test_wrap_and_random(void) {
    UidCandidates s;
    uid_candidates_init(&s, UidModeSequential, UINT32_MAX);
    uid_candidates_start(&s);
    assert(!uid_candidates_advance(&s));
    assert(s.current == UINT32_MAX);
    assert(s.attempt == 1);
    uid_candidates_init(&s, UidModeRandom, 1);
    uid_candidates_start(&s);
    assert(uid_candidates_advance(&s));
    assert(s.current != 1);
    assert(s.attempt == 2);
}

static void test_mark_and_replay(void) {
    UidCandidates s;
    uid_candidates_init(&s, UidModeSequential, 0x11223344);
    uid_candidates_start(&s);
    assert(uid_candidates_advance(&s));
    assert(uid_candidates_mark_open(&s));
    assert(!uid_candidates_advance(&s));
    assert(s.suspect[0] == 0x11223345);
    assert(s.suspect[1] == 0x11223344);
    assert(s.suspect_count == 2);
    assert(uid_candidates_replay(&s, 0));
    assert(s.current == 0x11223345);
    assert(!s.tested[0]);
    uid_candidates_record_replay(&s, true);
    assert(s.tested[0]);
    assert(s.confirmed[0]);
    assert(uid_candidates_replay(&s, 1));
    uid_candidates_record_replay(&s, false);
    assert(s.tested[1]);
    assert(!s.confirmed[1]);
    assert(!uid_candidates_replay(&s, 2));
}

static void test_first_attempt_has_one_suspect(void) {
    UidCandidates s;
    uid_candidates_init(&s, UidModeSequential, 7);
    uid_candidates_start(&s);
    assert(uid_candidates_mark_open(&s));
    assert(s.suspect_count == 1);
    assert(s.suspect[0] == 7);
}

int main(void) {
    test_sequence_and_pause();
    test_wrap_and_random();
    test_mark_and_replay();
    test_first_attempt_has_one_suspect();
    puts("uid candidates: 4 tests passed");
    return 0;
}
