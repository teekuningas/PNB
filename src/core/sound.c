#define MA_IMPLEMENTATION

#include <stddef.h>
#include <string.h>
#include "sound.h"
#include "log.h"
#include "miniaudio.h"

#define CLIP_VOICE_SLOTS 2

typedef struct {
    ma_sound voices[CLIP_VOICE_SLOTS];
    int voice_count;
    int next_voice;
    int initialized;
} SoundClipBank;

static const char* const CLIP_PATHS[SOUND_CLIP_COUNT] = {
    [SOUND_CLIP_BAT_CRACK] = "data/sounds/swing.wav",
    [SOUND_CLIP_CATCH] = "data/sounds/catch.wav",
    [SOUND_CLIP_SAND_BOUNCE] = "data/sounds/sand_bounce.wav",
    [SOUND_CLIP_BOARD_KNOCK] = "data/sounds/board_knock.wav",
    [SOUND_CLIP_LAKE_SPLASH] = "data/sounds/lake_splash.wav",
    [SOUND_CLIP_APPLAUSE] = "data/sounds/applause.flac",
    [SOUND_CLIP_APPLAUSE_SHORT] = "data/sounds/applause_short.flac",
    [SOUND_CLIP_HUTUNKEITTO_CLACK] = "data/sounds/hutunkeitto_clack.wav",
    [SOUND_CLIP_WHISTLE_PLAY_STOPS_OR_RESUMES] = "data/sounds/whistle_play_stops_or_resumes.wav",
    [SOUND_CLIP_WHISTLE_CATCH] = "data/sounds/whistle_catch.wav",
    [SOUND_CLIP_WHISTLE_BURN] = "data/sounds/whistle_burn.wav",
    [SOUND_CLIP_WHISTLE_ILLEGAL_HIT] = "data/sounds/whistle_illegal_hit.wav",
    [SOUND_CLIP_WHISTLE_SIDE_CHANGE] = "data/sounds/whistle_side_change.wav",
    [SOUND_CLIP_WHISTLE_MATCH_STARTS_OR_ENDS] = "data/sounds/whistle_match_starts_or_ends.wav",
};

static int working;
static ma_engine engine;
static ma_sound menu_music;
static int menu_loaded;
static SoundClipBank clip_banks[SOUND_CLIP_COUNT];

static int clip_is_whistle(SoundClipKind kind)
{
    return kind >= SOUND_CLIP_WHISTLE_PLAY_STOPS_OR_RESUMES && kind <= SOUND_CLIP_WHISTLE_MATCH_STARTS_OR_ENDS;
}

static int voices_for_clip(SoundClipKind kind)
{
    if (clip_is_whistle(kind)) return 1;
    switch (kind) {
    case SOUND_CLIP_LAKE_SPLASH:
    case SOUND_CLIP_APPLAUSE_SHORT:
        return 1;
    default:
        return CLIP_VOICE_SLOTS;
    }
}

static int init_clip_bank(SoundClipKind kind)
{
    SoundClipBank* bank = &clip_banks[kind];
    const char* path = CLIP_PATHS[kind];
    if (path == NULL) return -1;

    bank->voice_count = voices_for_clip(kind);
    bank->next_voice = 0;

    for (int v = 0; v < bank->voice_count; v++) {
        if (ma_sound_init_from_file(&engine, path, MA_SOUND_FLAG_DECODE, NULL, NULL, &bank->voices[v]) != MA_SUCCESS) {
            return -1;
        }
        bank->initialized = v + 1;
    }
    return 0;
}

static void uninit_all_clips(void)
{
    for (int i = 0; i < SOUND_CLIP_COUNT; i++) {
        SoundClipBank* bank = &clip_banks[i];
        for (int v = 0; v < bank->initialized; v++) {
            ma_sound_uninit(&bank->voices[v]);
        }
        memset(bank, 0, sizeof(*bank));
    }
}

int init_sound(int sound_enabled)
{
    working = 0;
    menu_loaded = 0;
    memset(clip_banks, 0, sizeof(clip_banks));

    if (sound_enabled == 0) {
        return 0;
    }

    ma_engine_config cfg = ma_engine_config_init();
#ifndef __EMSCRIPTEN__
    // Miniaudio defaults PulseAudio to 25 ms x 3 (75 ms), making bat cracks and catches feel late.
    // Request 10 ms periods (matching miniaudio's own low-latency default on other native backends).
    cfg.periodSizeInMilliseconds = 10;
#endif

    if (ma_engine_init(&cfg, &engine) != MA_SUCCESS) {
        pnb_log(LOG_WARN, "Audio: ma_engine_init failed.");
        return -2;
    }

    if (ma_engine_start(&engine) != MA_SUCCESS) {
        pnb_log(LOG_WARN, "Audio: ma_engine_start failed.");
        ma_engine_uninit(&engine);
        return -3;
    }

    {
        const ma_device* dev = ma_engine_get_device(&engine);
        if (dev != NULL) {
            const char* backend = (dev->pContext != NULL) ? ma_get_backend_name(dev->pContext->backend) : "unknown";
            pnb_log(
                LOG_INFO, "Audio: backend=%s rate=%u Hz period=%u frames x %u", backend ? backend : "unknown",
                (unsigned int)dev->sampleRate, (unsigned int)dev->playback.internalPeriodSizeInFrames,
                (unsigned int)dev->playback.internalPeriods
            );
        }
    }

    if (ma_sound_init_from_file(&engine, "data/sounds/menu.flac", 0, NULL, NULL, &menu_music) != MA_SUCCESS) {
        pnb_log(LOG_WARN, "Audio: failed to load data/sounds/menu.flac.");
        ma_engine_uninit(&engine);
        return -4;
    }
    ma_sound_set_looping(&menu_music, MA_TRUE);
    menu_loaded = 1;

    for (int i = 0; i < SOUND_CLIP_COUNT; i++) {
        if (init_clip_bank((SoundClipKind)i) != 0) {
            pnb_log(LOG_WARN, "Audio: failed to load clip %s.", CLIP_PATHS[i] ? CLIP_PATHS[i] : "?");
            uninit_all_clips();
            ma_sound_uninit(&menu_music);
            menu_loaded = 0;
            ma_engine_uninit(&engine);
            return -5;
        }
    }

    working = 1;
    return 0;
}

void update_sound(int sound_enabled, int* play_sound_effect, int* stop_sound_effect)
{
    if (sound_enabled == 0) {
        *play_sound_effect = 0;
        *stop_sound_effect = 0;
        return;
    }

    if (*play_sound_effect != 0) {
        if (working == 1 && menu_loaded && *play_sound_effect == SOUND_MENU) {
            ma_sound_seek_to_pcm_frame(&menu_music, 0);
            (void)ma_sound_start(&menu_music);
        }
        *play_sound_effect = 0;
    }

    if (*stop_sound_effect != 0) {
        if (working == 1 && menu_loaded && *stop_sound_effect == SOUND_MENU) {
            ma_sound_stop(&menu_music);
        }
        *stop_sound_effect = 0;
    }
}

static void stop_clip_bank(SoundClipKind kind)
{
    SoundClipBank* bank = &clip_banks[kind];
    for (int v = 0; v < bank->initialized; v++) {
        ma_sound_stop(&bank->voices[v]);
    }
}

void sound_apply_frame(int sound_enabled, const SoundscapeFrame* frame)
{
    if (sound_enabled == 0 || working == 0 || frame == NULL) return;

    if (frame->stop_crowd) {
        stop_clip_bank(SOUND_CLIP_APPLAUSE);
        stop_clip_bank(SOUND_CLIP_APPLAUSE_SHORT);
    }

    for (int i = 0; i < frame->trigger_count; i++) {
        const SoundTrigger trig = frame->triggers[i];
        if ((int)trig.clip < 0 || trig.clip >= SOUND_CLIP_COUNT) continue;
        SoundClipBank* bank = &clip_banks[trig.clip];
        if (bank->initialized <= 0) continue;

        // Full celebration applause supersedes any overlapping short polite applause.
        if (trig.clip == SOUND_CLIP_APPLAUSE) {
            stop_clip_bank(SOUND_CLIP_APPLAUSE_SHORT);
        }
        // One referee, one whistle: a signal begins by ending whichever one is still sounding.
        if (clip_is_whistle(trig.clip)) {
            for (int w = SOUND_CLIP_WHISTLE_PLAY_STOPS_OR_RESUMES; w <= SOUND_CLIP_WHISTLE_MATCH_STARTS_OR_ENDS; w++) {
                stop_clip_bank((SoundClipKind)w);
            }
        }

        const int v = bank->next_voice % bank->initialized;
        bank->next_voice = (v + 1) % bank->initialized;

        ma_sound* voice = &bank->voices[v];
        ma_sound_stop(voice);
        ma_sound_seek_to_pcm_frame(voice, 0);
        ma_sound_set_volume(voice, trig.gain);
        ma_sound_set_pitch(voice, trig.pitch);
        (void)ma_sound_start(voice);
    }
}

int clean_sound(void)
{
    if (!working) {
        return 0;
    }
    uninit_all_clips();
    if (menu_loaded) {
        ma_sound_uninit(&menu_music);
        menu_loaded = 0;
    }
    ma_engine_uninit(&engine);
    working = 0;
    return 0;
}
