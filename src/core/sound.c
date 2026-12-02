#define MA_IMPLEMENTATION

#include <stddef.h>
#include "tick_outputs.h"
#include "session.h"
#include "sound.h"
#include "miniaudio.h"

static int working;

static ma_sound swing;
static ma_sound catchBall;
static ma_sound menu;
static ma_result result;
static ma_engine engine;

int init_sound(StateInfo* stateInfo)
{
    if (stateInfo->sound_enabled == 0) {
        working = 0;
        return 0;
    }

    result = ma_engine_init(NULL, &engine);
    if (result != MA_SUCCESS) {
        return -2;
    }

    result = ma_engine_start(&engine);
    if (result != MA_SUCCESS) {
        ma_engine_uninit(&engine);
        return -3;
    }

    result = ma_sound_init_from_file(&engine, "data/sounds/swing.wav", 0, NULL, NULL, &swing);
    if (result != MA_SUCCESS) {
        ma_engine_uninit(&engine);
        return -4;
    }

    result = ma_sound_init_from_file(&engine, "data/sounds/catch.wav", 0, NULL, NULL, &catchBall);
    if (result != MA_SUCCESS) {
        ma_engine_uninit(&engine);
        return -4;
    }

    result = ma_sound_init_from_file(&engine, "data/sounds/menu.flac", 0, NULL, NULL, &menu);
    if (result != MA_SUCCESS) {
        ma_engine_uninit(&engine);
        return -4;
    }

    ma_sound_set_looping(&menu, MA_TRUE);

    stateInfo->play_sound_effect = 0;
    working = 1;

    return 0;
}
void update_sound(StateInfo* stateInfo)
{
    if (stateInfo->sound_enabled == 0) {
        stateInfo->play_sound_effect = 0;
        stateInfo->stop_sound_effect = 0;
        return;
    }

    if (stateInfo->play_sound_effect != 0) {
        if (working == 1) {
            switch (stateInfo->play_sound_effect) {
            case SOUND_MENU:
                ma_sound_seek_to_pcm_frame(&menu, 0);
                result = ma_sound_start(&menu);
                break;
            case SOUND_SWING:
                result = ma_sound_start(&swing);
                break;
            case SOUND_CATCH:
                result = ma_sound_start(&catchBall);
                break;
            }
        }
        stateInfo->play_sound_effect = 0;
    }

    if (stateInfo->stop_sound_effect != 0) {
        if (working == 1) {
            switch (stateInfo->stop_sound_effect) {
            case SOUND_MENU:
                ma_sound_stop(&menu);
                break;
            }
        }
        stateInfo->stop_sound_effect = 0;
    }
}

int clean_sound(StateInfo* stateInfo)
{
    if (stateInfo->sound_enabled == 0) {
        return 0;
    }
    ma_engine_uninit(&engine);
    return 0;
}
