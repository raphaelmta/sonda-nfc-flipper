#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <input/input.h>
#include <storage/storage.h>
#include <nfc/nfc.h>
#include <nfc/nfc_listener.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_listener.h>

#include "uid_candidates.h"
#include "reader_rhythm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UID_TEST_DIR "/ext/apps_data/uid_tester"
#define UID_TEST_MAX_ATTEMPTS 256U
static const uint32_t UID_TEST_INTERVALS_MS[] = {0, 250, 500, 1000, 2000};

typedef enum {
    ScreenMode,
    ScreenSeed,
    ScreenRunning,
    ScreenPaused,
    ScreenSuspects,
    ScreenReplay,
    ScreenDone,
    ScreenError,
} Screen;

typedef enum { EventInput, EventTick, EventNfc } EventType;
typedef enum { NfcFieldOff, NfcHalted, NfcFrame } NfcKind;
typedef struct {
    EventType type;
    InputEvent input;
    uint32_t tick;
    uint32_t start_tick;
    uint32_t attempt;
    NfcKind nfc_kind;
    bool replay;
} AppEvent;

typedef struct {
    Gui* gui;
    ViewPort* viewport;
    FuriMessageQueue* queue;
    FuriMessageQueue* nfc_queue;
    FuriTimer* timer;
    Storage* storage;
    Nfc* nfc;
    NfcListener* listener;
    Iso14443_3aData* card;
    UidCandidates candidates;
    ReaderRhythm rhythm;
    Screen screen;
    UidMode mode;
    uint32_t seed;
    uint8_t interval_index;
    uint32_t started_tick;
    DateTime started_at;
    uint32_t attempt_tick[UID_TEST_MAX_ATTEMPTS];
    uint16_t attempt_target_ms[UID_TEST_MAX_ATTEMPTS];
    uint16_t attempt_last_target_ms[UID_TEST_MAX_ATTEMPTS];
    uint16_t attempt_exposures[UID_TEST_MAX_ATTEMPTS];
    uint32_t attempt_active_ms[UID_TEST_MAX_ATTEMPTS];
    bool frame_seen[UID_TEST_MAX_ATTEMPTS];
    bool field_off_seen[UID_TEST_MAX_ATTEMPTS];
    bool halt_seen[UID_TEST_MAX_ATTEMPTS];
    uint32_t open_tick;
    uint32_t replay_start_tick[2];
    uint32_t replay_result_tick[2];
    uint32_t switched_at;
    uint32_t reaction_count;
    bool reactions[UID_TEST_MAX_ATTEMPTS];
    volatile bool listener_stopping;
    volatile uint8_t callback_frames_sent;
    volatile uint8_t callback_fields_sent;
    volatile uint8_t callback_halts_sent;
    volatile uint32_t nfc_events_dropped;
    bool calibration_active;
    uint8_t cursor;
    uint8_t selected_suspect;
    bool saved;
    bool viewport_added;
    char report_path[112];
} UidTester;

static void drain_nfc_events(UidTester* app);
static uint32_t ticks_to_ms(uint32_t ticks);

static void uid_to_bytes(uint32_t value, uint8_t out[4]) {
    out[0] = value >> 24;
    out[1] = value >> 16;
    out[2] = value >> 8;
    out[3] = value;
}

static NfcCommand listener_callback(NfcGenericEvent event, void* context) {
    UidTester* app = context;
    if(app->listener_stopping || event.protocol != NfcProtocolIso14443_3a ||
       !event.event_data) return NfcCommandContinue;
    const Iso14443_3aListenerEvent* nfc_event = event.event_data;
    NfcKind kind;
    volatile uint8_t* sent;
    uint8_t limit;
    switch(nfc_event->type) {
    case Iso14443_3aListenerEventTypeFieldOff:
        kind = NfcFieldOff;
        sent = &app->callback_fields_sent;
        limit = 4;
        break;
    case Iso14443_3aListenerEventTypeHalted:
        kind = NfcHalted;
        sent = &app->callback_halts_sent;
        limit = 1;
        break;
    case Iso14443_3aListenerEventTypeReceivedStandardFrame:
    case Iso14443_3aListenerEventTypeReceivedData:
        kind = NfcFrame;
        sent = &app->callback_frames_sent;
        limit = 8;
        break;
    default:
        return NfcCommandContinue;
    }
    if(*sent >= limit) return NfcCommandContinue;
    AppEvent app_event = {
        .type = EventNfc,
        .tick = furi_get_tick(),
        .start_tick = app->switched_at,
        .attempt = app->candidates.attempt,
        .nfc_kind = kind,
        .replay = app->candidates.replaying,
    };
    if(furi_message_queue_put(app->nfc_queue, &app_event, 0) == FuriStatusOk) (*sent)++;
    else app->nfc_events_dropped++;
    return NfcCommandContinue;
}

static void listener_stop(UidTester* app) {
    if(app->listener) {
        app->listener_stopping = true;
        nfc_listener_stop(app->listener);
        if(app->screen == ScreenRunning && !app->candidates.replaying &&
           app->candidates.attempt > 0 && app->candidates.attempt <= UID_TEST_MAX_ATTEMPTS)
            app->attempt_active_ms[app->candidates.attempt - 1] +=
                ticks_to_ms(furi_get_tick() - app->switched_at);
        nfc_listener_free(app->listener);
        app->listener = NULL;
    }
    if(app->card) {
        iso14443_3a_free(app->card);
        app->card = NULL;
    }
    app->listener_stopping = false;
    drain_nfc_events(app);
}

static bool listener_start(UidTester* app, uint32_t value) {
    listener_stop(app);
    app->card = iso14443_3a_alloc();
    if(!app->card) return false;
    iso14443_3a_reset(app->card);
    uint8_t uid[4];
    uid_to_bytes(value, uid);
    if(!iso14443_3a_set_uid(app->card, uid, sizeof(uid))) goto fail;
    const uint8_t atqa[2] = {0x04, 0x00};
    iso14443_3a_set_atqa(app->card, atqa);
    iso14443_3a_set_sak(app->card, 0x08);
    app->listener = nfc_listener_alloc(app->nfc, NfcProtocolIso14443_3a, app->card);
    if(!app->listener) goto fail;
    app->callback_frames_sent = 0;
    app->callback_fields_sent = 0;
    app->callback_halts_sent = 0;
    reader_rhythm_begin_presentation(&app->rhythm);
    app->switched_at = furi_get_tick();
    nfc_listener_start(app->listener, listener_callback, app);
    return true;
fail:
    listener_stop(app);
    return false;
}

static void draw_line(Canvas* canvas, int y, const char* line) {
    canvas_draw_str(canvas, 2, y, line);
}

static bool exhausted(const UidTester* app) {
    return app->candidates.attempt >= UID_TEST_MAX_ATTEMPTS ||
           (app->mode == UidModeSequential && app->candidates.current == UINT32_MAX);
}

static uint32_t interval_ms(const UidTester* app) {
    if(app->interval_index == 0)
        return app->calibration_active ? 2000 : reader_rhythm_target_ms(&app->rhythm);
    return UID_TEST_INTERVALS_MS[app->interval_index];
}

static uint32_t ticks_to_ms(uint32_t ticks) {
    return (uint32_t)(((uint64_t)ticks * 1000U) / furi_kernel_get_tick_frequency());
}

static unsigned long elapsed_ms(const UidTester* app, uint32_t tick) {
    return (unsigned long)ticks_to_ms(tick - app->started_tick);
}

static void handle_nfc_event(UidTester* app, const AppEvent* event) {
    if(event->replay || event->attempt == 0 || event->attempt > UID_TEST_MAX_ATTEMPTS) return;
    uint32_t index = event->attempt - 1;
    uint32_t since_start_ms = ticks_to_ms(event->tick - event->start_tick);
    switch(event->nfc_kind) {
    case NfcFieldOff:
        app->field_off_seen[index] = true;
        reader_rhythm_observe_field_off(&app->rhythm, event->attempt, since_start_ms);
        break;
    case NfcHalted:
        app->halt_seen[index] = true;
        break;
    case NfcFrame:
        app->frame_seen[index] = true;
        reader_rhythm_observe_rx(&app->rhythm, since_start_ms);
        break;
    }
}

static void drain_nfc_events(UidTester* app) {
    if(!app->nfc_queue) return;
    AppEvent event;
    while(furi_message_queue_get(app->nfc_queue, &event, 0) == FuriStatusOk)
        if(event.type == EventNfc) handle_nfc_event(app, &event);
}

static void draw_callback(Canvas* canvas, void* context) {
    UidTester* app = context;
    char line[64];
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    draw_line(canvas, 11, "Teste Leitor NFC");
    canvas_set_font(canvas, FontSecondary);
    switch(app->screen) {
    case ScreenMode:
        draw_line(canvas, 25, "Classic 1K UID / 256");
        snprintf(line, sizeof(line), "Modo: %s", app->mode == UidModeSequential ? "Sequencia" : "Aleatorio");
        draw_line(canvas, 37, line);
        if(app->interval_index == 0)
            snprintf(line, sizeof(line), "Tempo: Auto (2s inicio)");
        else if(interval_ms(app) < 1000)
            snprintf(line, sizeof(line), "Tempo: %lums  ^/v altera", (unsigned long)interval_ms(app));
        else
            snprintf(line, sizeof(line), "Tempo: %lus  ^/v altera", (unsigned long)(interval_ms(app) / 1000));
        draw_line(canvas, 50, line);
        draw_line(canvas, 62, "</> modo  OK continuar");
        break;
    case ScreenSeed:
        draw_line(canvas, 25, "UID inicial (8 digitos hex)");
        snprintf(line, sizeof(line), "%08lX", (unsigned long)app->seed);
        draw_line(canvas, 39, line);
        snprintf(line, sizeof(line), "Cursor: %u  ^/v altera", (unsigned)(app->cursor + 1));
        draw_line(canvas, 51, line);
        draw_line(canvas, 63, "</> digito  OK iniciar");
        break;
    case ScreenRunning:
    case ScreenPaused:
        snprintf(line, sizeof(line), "UID %08lX", (unsigned long)app->candidates.current);
        draw_line(canvas, 25, line);
        snprintf(line, sizeof(line), "Tent. %lu/%u  %lums", (unsigned long)app->candidates.attempt,
                 UID_TEST_MAX_ATTEMPTS, (unsigned long)interval_ms(app));
        draw_line(canvas, 37, line);
        if(app->screen == ScreenRunning) {
            draw_line(canvas, 50, "OK abriu  v reagiu");
            draw_line(canvas, 62, "< pausa  > proximo");
        } else {
            draw_line(canvas, 50, exhausted(app) ?
                      "Limite da sessao" : "Pausado  OK retomar");
            draw_line(canvas, 62, "Back salvar e sair");
        }
        break;
    case ScreenSuspects:
        draw_line(canvas, 24, "Abertura marcada; repetir:");
        snprintf(line, sizeof(line), "%u/%u UID %08lX", (unsigned)(app->selected_suspect + 1),
                 app->candidates.suspect_count,
                 (unsigned long)app->candidates.suspect[app->selected_suspect]);
        draw_line(canvas, 38, line);
        draw_line(canvas, 50, "</> escolher  OK testar");
        draw_line(canvas, 62, "Back salvar");
        break;
    case ScreenReplay:
        snprintf(line, sizeof(line), "Repetir %08lX", (unsigned long)app->candidates.current);
        draw_line(canvas, 27, line);
        draw_line(canvas, 44, "OK abriu novamente");
        draw_line(canvas, 57, "> negou  Back cancelar");
        break;
    case ScreenDone:
        draw_line(canvas, 25, app->saved ? "Relatorio salvo" : "Erro ao salvar");
        draw_line(canvas, 43, "Back sair");
        break;
    case ScreenError:
        draw_line(canvas, 27, "Erro na emulacao NFC");
        draw_line(canvas, 45, "Back: encerrar");
        break;
    }
}

static void input_callback(InputEvent* input, void* context) {
    UidTester* app = context;
    AppEvent event = {.type = EventInput, .input = *input};
    furi_message_queue_put(app->queue, &event, 0);
}

static void timer_callback(void* context) {
    UidTester* app = context;
    AppEvent event = {.type = EventTick};
    furi_message_queue_put(app->queue, &event, 0);
}

static bool write_text(File* file, const char* text) {
    size_t length = strlen(text);
    return storage_file_write(file, text, length) == length;
}

static bool save_report(UidTester* app) {
    storage_common_mkdir(app->storage, UID_TEST_DIR);
    DateTime now;
    furi_hal_rtc_get_datetime(&now);
    snprintf(app->report_path, sizeof(app->report_path),
             UID_TEST_DIR "/%04u%02u%02u-%02u%02u%02u-%08lX.txt",
             now.year, now.month, now.day, now.hour, now.minute, now.second,
             (unsigned long)furi_get_tick());
    File* file = storage_file_alloc(app->storage);
    if(!file) return false;
    if(!storage_file_open(file, app->report_path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_free(file);
        return false;
    }
    char line[224];
    bool ok = write_text(file, "Teste manual de leitor MIFARE Classic 1K\n"
                               "Origem: UIDs gerados, sem credencial importada\n"
                               "Marcacoes: declaradas pelo operador\n");
    snprintf(line, sizeof(line), "inicio=%04u-%02u-%02uT%02u:%02u:%02u\n",
             app->started_at.year, app->started_at.month, app->started_at.day,
             app->started_at.hour, app->started_at.minute, app->started_at.second);
    ok = write_text(file, line) && ok;
    snprintf(line, sizeof(line), "modo=%s seed=%08lX tentativas=%lu tempo_modo=%s intervalo_final_ms=%lu\n",
             app->mode == UidModeSequential ? "sequencia" : "aleatorio",
             (unsigned long)app->seed, (unsigned long)app->candidates.attempt,
             app->interval_index == 0 ? "auto" : "fixo",
             (unsigned long)interval_ms(app));
    ok = write_text(file, line) && ok;
    snprintf(line, sizeof(line),
             "amostras_quadro=%lu amostras_campo=%lu eventos_perdidos=%lu\n",
             (unsigned long)app->rhythm.rx_samples_total,
             (unsigned long)app->rhythm.field_samples_total,
             (unsigned long)app->nfc_events_dropped);
    ok = write_text(file, line) && ok;
    snprintf(line, sizeof(line), "reacoes_marcadas=%lu\n", (unsigned long)app->reaction_count);
    ok = write_text(file, line) && ok;
    snprintf(line, sizeof(line), "abertura_marcada=%s momento_ms=%lu\n",
             app->candidates.opened ? "sim" : "nao",
             app->candidates.opened ? elapsed_ms(app, app->open_tick) : 0UL);
    ok = write_text(file, line) && ok;
    UidCandidates trace;
    uid_candidates_init(&trace, app->mode, app->seed);
    uid_candidates_start(&trace);
    for(uint32_t i = 0; i < app->candidates.attempt && i < UID_TEST_MAX_ATTEMPTS; i++) {
        snprintf(line, sizeof(line),
                 "tentativa=%lu uid=%08lX inicio_ms=%lu alvo_inicial_ms=%u alvo_ultimo_ms=%u exposicoes=%u ativo_ms=%lu quadro=%s campo_off=%s halt=%s reacao_marcada=%s\n",
                 (unsigned long)(i + 1), (unsigned long)trace.current,
                 elapsed_ms(app, app->attempt_tick[i]),
                 app->attempt_target_ms[i],
                 app->attempt_last_target_ms[i],
                 app->attempt_exposures[i],
                 (unsigned long)app->attempt_active_ms[i],
                 app->frame_seen[i] ? "sim" : "nao",
                 app->field_off_seen[i] ? "sim" : "nao",
                 app->halt_seen[i] ? "sim" : "nao",
                 app->reactions[i] ? "sim" : "nao");
        ok = write_text(file, line) && ok;
        if(i + 1 < app->candidates.attempt) uid_candidates_advance(&trace);
    }
    for(uint8_t i = 0; i < app->candidates.suspect_count; i++) {
        const char* outcome = !app->candidates.tested[i] ? "nao_testada" :
            app->candidates.confirmed[i] ? "sim" : "negou";
        snprintf(line, sizeof(line),
                 "hipotese_%u=%08lX abertura_repetida=%s repeticao_inicio_ms=%lu resultado_ms=%lu\n",
                 (unsigned)(i + 1), (unsigned long)app->candidates.suspect[i],
                 outcome,
                 app->candidates.tested[i] ? elapsed_ms(app, app->replay_start_tick[i]) : 0UL,
                 app->candidates.tested[i] ? elapsed_ms(app, app->replay_result_tick[i]) : 0UL);
        ok = write_text(file, line) && ok;
    }
    ok = write_text(file, "Sem abertura nao prova protecao; bip nao prova abertura.\n") && ok;
    storage_file_close(file);
    storage_file_free(file);
    return ok;
}

static void finish(UidTester* app) {
    listener_stop(app);
    app->saved = save_report(app);
    app->screen = ScreenDone;
}

static void begin(UidTester* app) {
    uint32_t seed = app->mode == UidModeRandom ? furi_hal_random_get() : app->seed;
    app->seed = seed;
    app->started_tick = furi_get_tick();
    furi_hal_rtc_get_datetime(&app->started_at);
    reader_rhythm_init(&app->rhythm);
    uid_candidates_init(&app->candidates, app->mode, seed);
    uid_candidates_start(&app->candidates);
    app->calibration_active = app->interval_index == 0;
    if(!listener_start(app, app->candidates.current)) {
        app->screen = ScreenError;
        return;
    }
    app->attempt_tick[0] = app->switched_at;
    app->attempt_target_ms[0] = interval_ms(app);
    app->attempt_last_target_ms[0] = app->attempt_target_ms[0];
    app->attempt_exposures[0] = 1;
    app->screen = ScreenRunning;
}

static void advance_candidate(UidTester* app) {
    listener_stop(app);
    app->calibration_active = false;
    if(exhausted(app) || !uid_candidates_advance(&app->candidates)) {
        uid_candidates_pause(&app->candidates);
        app->screen = ScreenPaused;
    } else if(!listener_start(app, app->candidates.current)) {
        app->screen = ScreenError;
    } else {
        app->attempt_tick[app->candidates.attempt - 1] = app->switched_at;
        app->attempt_target_ms[app->candidates.attempt - 1] = interval_ms(app);
        app->attempt_last_target_ms[app->candidates.attempt - 1] =
            app->attempt_target_ms[app->candidates.attempt - 1];
        app->attempt_exposures[app->candidates.attempt - 1] = 1;
    }
}

static void adjust_nibble(UidTester* app, int direction) {
    uint8_t shift = (7 - app->cursor) * 4;
    uint32_t mask = 0xFU << shift;
    uint32_t nibble = (app->seed >> shift) & 0xFU;
    nibble = (nibble + direction) & 0xFU;
    app->seed = (app->seed & ~mask) | (nibble << shift);
}

static bool handle_input(UidTester* app, InputKey key) {
    switch(app->screen) {
    case ScreenMode:
        if(key == InputKeyLeft || key == InputKeyRight) app->mode = app->mode == UidModeSequential ? UidModeRandom : UidModeSequential;
        else if(key == InputKeyUp) app->interval_index =
            (app->interval_index + 1) % COUNT_OF(UID_TEST_INTERVALS_MS);
        else if(key == InputKeyDown) app->interval_index =
            (app->interval_index + COUNT_OF(UID_TEST_INTERVALS_MS) - 1) % COUNT_OF(UID_TEST_INTERVALS_MS);
        else if(key == InputKeyOk) {
            if(app->mode == UidModeSequential) app->screen = ScreenSeed;
            else begin(app);
        } else if(key == InputKeyBack) return false;
        break;
    case ScreenSeed:
        if(key == InputKeyLeft && app->cursor) app->cursor--;
        else if(key == InputKeyRight && app->cursor < 7) app->cursor++;
        else if(key == InputKeyUp) adjust_nibble(app, 1);
        else if(key == InputKeyDown) adjust_nibble(app, -1);
        else if(key == InputKeyOk) begin(app);
        else if(key == InputKeyBack) app->screen = ScreenMode;
        break;
    case ScreenRunning:
        if(key == InputKeyOk) {
            if(uid_candidates_mark_open(&app->candidates)) {
                app->open_tick = furi_get_tick();
                listener_stop(app);
                app->selected_suspect = 0;
                app->screen = ScreenSuspects;
            }
        } else if(key == InputKeyDown) {
            if(!app->reactions[app->candidates.attempt - 1]) {
                app->reaction_count++;
                app->reactions[app->candidates.attempt - 1] = true;
            }
        } else if(key == InputKeyRight) {
            advance_candidate(app);
        } else if(key == InputKeyBack || key == InputKeyLeft) {
            listener_stop(app);
            uid_candidates_pause(&app->candidates);
            app->screen = ScreenPaused;
        }
        break;
    case ScreenPaused:
        if(key == InputKeyOk && !exhausted(app)) {
            uid_candidates_start(&app->candidates);
            if(listener_start(app, app->candidates.current)) {
                uint32_t index = app->candidates.attempt - 1;
                app->attempt_exposures[index]++;
                app->attempt_last_target_ms[index] = interval_ms(app);
                app->screen = ScreenRunning;
            }
            else app->screen = ScreenError;
        } else if(key == InputKeyBack) finish(app);
        break;
    case ScreenSuspects:
        if((key == InputKeyLeft || key == InputKeyRight) && app->candidates.suspect_count > 1)
            app->selected_suspect ^= 1;
        else if(key == InputKeyOk) {
            if(uid_candidates_replay(&app->candidates, app->selected_suspect)) {
                if(listener_start(app, app->candidates.current)) {
                    app->replay_start_tick[app->selected_suspect] = app->switched_at;
                    app->screen = ScreenReplay;
                }
                else app->screen = ScreenError;
            }
        } else if(key == InputKeyBack) finish(app);
        break;
    case ScreenReplay:
        if(key == InputKeyOk || key == InputKeyRight) {
            app->replay_result_tick[app->selected_suspect] = furi_get_tick();
            listener_stop(app);
            uid_candidates_record_replay(&app->candidates, key == InputKeyOk);
            app->screen = ScreenSuspects;
        } else if(key == InputKeyBack) {
            listener_stop(app);
            app->candidates.replaying = false;
            app->screen = ScreenSuspects;
        }
        break;
    case ScreenDone:
    case ScreenError:
        if(key == InputKeyBack) return false;
        break;
    }
    return true;
}

int32_t uid_tester_app(void* context) {
    UNUSED(context);
    UidTester* app = malloc(sizeof(*app));
    if(!app) return -1;
    memset(app, 0, sizeof(*app));
    app->screen = ScreenMode;
    app->mode = UidModeSequential;
    app->interval_index = 0;
    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->nfc = nfc_alloc();
    app->queue = furi_message_queue_alloc(16, sizeof(AppEvent));
    app->nfc_queue = furi_message_queue_alloc(32, sizeof(AppEvent));
    app->viewport = view_port_alloc();
    app->timer = furi_timer_alloc(timer_callback, FuriTimerTypePeriodic, app);
    if(!app->nfc || !app->queue || !app->nfc_queue || !app->viewport || !app->timer) goto cleanup;
    view_port_draw_callback_set(app->viewport, draw_callback, app);
    view_port_input_callback_set(app->viewport, input_callback, app);
    gui_add_view_port(app->gui, app->viewport, GuiLayerFullscreen);
    app->viewport_added = true;
    furi_timer_start(app->timer, furi_ms_to_ticks(25));

    bool active = true;
    while(active) {
        AppEvent event;
        if(furi_message_queue_get(app->queue, &event, FuriWaitForever) != FuriStatusOk) continue;
        drain_nfc_events(app);
        if(event.type == EventTick) {
            if(app->screen == ScreenRunning &&
               furi_get_tick() - app->switched_at >= furi_ms_to_ticks(interval_ms(app))) {
                advance_candidate(app);
            }
        } else if(event.input.type == InputTypeShort ||
                  (event.input.type == InputTypeRepeat && app->screen == ScreenSeed &&
                   (event.input.key == InputKeyUp || event.input.key == InputKeyDown))) {
            active = handle_input(app, event.input.key);
        }
        view_port_update(app->viewport);
    }

cleanup:
    listener_stop(app);
    if(app->timer) {
        furi_timer_stop(app->timer);
        furi_timer_free(app->timer);
    }
    if(app->viewport) {
        if(app->viewport_added) gui_remove_view_port(app->gui, app->viewport);
        view_port_free(app->viewport);
    }
    if(app->queue) furi_message_queue_free(app->queue);
    if(app->nfc_queue) furi_message_queue_free(app->nfc_queue);
    if(app->nfc) nfc_free(app->nfc);
    if(app->storage) furi_record_close(RECORD_STORAGE);
    if(app->gui) furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
