#include "uid_candidates.h"

#include <limits.h>
#include <string.h>

void uid_candidates_init(UidCandidates* state, UidMode mode, uint32_t seed) {
    memset(state, 0, sizeof(*state));
    state->mode = mode;
    state->current = seed;
    state->random_state = seed ? seed : 0x6D2B79F5U;
    state->attempt = 1;
}

void uid_candidates_start(UidCandidates* state) {
    if(!state->opened && !state->replaying) state->running = true;
}

void uid_candidates_pause(UidCandidates* state) {
    state->running = false;
}

bool uid_candidates_advance(UidCandidates* state) {
    if(!state->running || state->opened || state->replaying || state->attempt == UINT32_MAX)
        return false;
    if(state->mode == UidModeSequential && state->current == UINT32_MAX) return false;

    uint32_t next;
    if(state->mode == UidModeRandom) {
        uint32_t x = state->random_state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state->random_state = x;
        next = x;
    } else {
        next = state->current + 1;
    }
    state->previous = state->current;
    state->has_previous = true;
    state->current = next;
    state->attempt++;
    return true;
}

bool uid_candidates_mark_open(UidCandidates* state) {
    if(!state->running || state->opened || state->replaying) return false;
    state->running = false;
    state->opened = true;
    state->suspect[0] = state->current;
    state->suspect_count = 1;
    if(state->has_previous) {
        state->suspect[1] = state->previous;
        state->suspect_count = 2;
    }
    return true;
}

bool uid_candidates_replay(UidCandidates* state, uint8_t index) {
    if(!state->opened || index >= state->suspect_count) return false;
    state->running = false;
    state->replaying = true;
    state->replay_index = index;
    state->current = state->suspect[index];
    return true;
}

void uid_candidates_record_replay(UidCandidates* state, bool opened) {
    if(!state->replaying) return;
    state->tested[state->replay_index] = true;
    state->confirmed[state->replay_index] = opened;
    state->replaying = false;
}
