#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    UidModeSequential,
    UidModeRandom,
} UidMode;

typedef struct {
    UidMode mode;
    uint32_t current;
    uint32_t previous;
    uint32_t random_state;
    uint32_t attempt;
    uint32_t suspect[2];
    uint8_t suspect_count;
    uint8_t replay_index;
    bool has_previous;
    bool running;
    bool opened;
    bool replaying;
    bool tested[2];
    bool confirmed[2];
} UidCandidates;

void uid_candidates_init(UidCandidates* state, UidMode mode, uint32_t seed);
void uid_candidates_start(UidCandidates* state);
void uid_candidates_pause(UidCandidates* state);
bool uid_candidates_advance(UidCandidates* state);
bool uid_candidates_mark_open(UidCandidates* state);
bool uid_candidates_replay(UidCandidates* state, uint8_t index);
void uid_candidates_record_replay(UidCandidates* state, bool opened);
