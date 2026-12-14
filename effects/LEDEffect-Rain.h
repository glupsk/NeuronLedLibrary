/* LEDEffect-Rain - "Matrix" digital rain on the keys, drawn by the Neuron.
 * Copyright (C) 2026  glupsk
 *
 * This program is free software: you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free Software
 * Foundation, version 3.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE. See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with
 * this program. If not, see <http://www.gnu.org/licenses/>.
 */

#pragma once

#include "LEDEffect.h"
#include "LEDPalette.h"
#include "keyboard_config.h"

/*
 * Drops fall down the key columns: a bright head followed by a trail that fades out. The keyscanner
 * has no rain mode, so the rain runs here and shows on the keyscanner's layer effect, with RAM colors
 * that change every frame (see LEDManager::effect_colors_set). Ported from the keyrain.c host script.
 */
class LEDRainEffect : public LEDEffect
{
  public:
    LEDRainEffect( void ) : LEDEffect( LED_EFFECT_TYPE_RAIN ) {}

    void activate() final;
    void begin() final;
    void end() final;
    void run() final;

    /* led.rain.* settings, kept in RAM only */
    kbdapi_event_result_t command_process( const char * p_command );

    /* What a finger key you press does */
    typedef enum : uint8_t
    {
        KEYS_OFF = 0,
        KEYS_AT_KEY = 1,        /* Starts a drop from that key */
        KEYS_AT_TOP = 2,        /* Starts a drop from the top of its column */
    } keys_mode_t;

  private:
    static constexpr uint8_t leds_cnt = APP_LEDS_CNT;
    static_assert( APP_LEDS_CNT == 56, "The rain's key columns are laid out for the Sonsei's 56 LEDs" );

    /* The keys of each falling column, top to bottom, as LED ids (see columns_build) */
    static constexpr uint8_t columns_cnt = 12;
    static constexpr uint8_t column_keys_max = 6;
    uint8_t column_keys[ columns_cnt ][ column_keys_max ] = {};
    uint8_t column_len[ columns_cnt ] = {};

    /* Drops: several can fall in one column */
    typedef struct
    {
        uint8_t col;        /* The column it falls in */
        int8_t key;         /* The last key the head reached, -1 before the first */
        float pos;          /* Head position in keys down the column, from 0 (top) */
        float speed;        /* Keys per second */
    } drop_t;
    static constexpr uint8_t drops_max = 48;
    drop_t drops[ drops_max ];
    uint8_t drops_cnt = 0;

    typedef struct
    {
        uint8_t color[ 3 ];     /* Rain color, red green blue */
        uint8_t head[ 3 ];      /* Color of each drop's head */
        uint8_t bg[ 3 ];        /* Background color */
        uint16_t trail_ms;      /* How long a trail takes to fade out behind a drop */
        uint16_t flash_ms;      /* How long a key shows the head color when a drop reaches it */
        float speed;            /* Average fall speed in keys per second; each drop within 50% of it */
        float density;          /* How often drops start, times normal (normal: 2 a second) */
        uint8_t hz;             /* Frames per second, 1-200; the keys show about 85 at most */
        keys_mode_t keys;
        float tempo;            /* How many times faster the rain falls at 1 key a second, 1-24; 1 = no speed-up */
        float spawn_tempo;      /* How much that speed-up also brings background drops more often, 0-2 times */
        float cooldown;         /* Typing slower or stopping: half-life of the extra speed, in seconds; about 1 at least */
        float flash_tempo;      /* How much the speed-up also shortens the head flash, 0-10 times */
    } settings_t;

    settings_t settings =
    {
        .color = { 0x00, 0xFF, 0x41 },  /* Matrix green */
        .head = { 0xC8, 0xFF, 0xC8 },   /* Pale green */
        .bg = { 0x00, 0x00, 0x00 },     /* Off */
        .trail_ms = 7500,
        .flash_ms = 120,
        .speed = 0.8f,
        .density = 0.5f,
        .hz = 60,
        .keys = KEYS_AT_TOP,
        .tempo = 2.2f,
        .spawn_tempo = 2.0f,
        .cooldown = 2.0f,
        .flash_tempo = 0.17f,
    };

    LEDPalette::effect_colors_t colors = {};    /* 0 background, 1-14 trail from dark to full color, 15 head */
    uint8_t colormap[ leds_cnt ] = {};          /* Palette color of each LED */
    float level[ leds_cnt ] = {};               /* Brightness of each LED's trail, 0-1 */
    float flash_left_ms[ leds_cnt ] = {};       /* Time each LED still shows the head color */
    float spawn_in = 0.0f;                      /* Seconds to the next drop at the idle pace; typing runs it down faster */
    uint32_t rng = 1;

    /* Physical keys, straight from the key matrix: bit = KeyAddr index */
    uint64_t keys_down = 0;
    uint64_t keys_new = 0;          /* Pressed since the last frame */
    float typing_rate = 0.0f;       /* Finger key presses per second, smoothed */
    float tempo = 1.0f;             /* How much faster than normal the rain falls */
    void keys_sample( void );
    bool_t top_busy( uint8_t col );
    bool_t skip_activate = false;               /* The first activate() after begin(), before the colors are sent */
    bool_t shown = false;                       /* Between begin() and end() */
    bool_t paused = false;                      /* LEDs off or no computer: no frames, no key sampling */

    /* Frames: an RTC timer wakes the Neuron for each one, as it sleeps between events */
    bool_t timer_created = false;
    bool_t timer_running = false;
    uint32_t frame_last_us = 0;
    void timer_start( void );
    void timer_stop( void );

    void palette_build( void );
    void columns_build( void );
    float rnd( void );
    void drop_start( uint8_t col, uint8_t from_key );
    float column_room( uint8_t col );
    bool_t column_empty( uint8_t col );
    int8_t column_pick( void );
    void frame( float dt );
};

extern class LEDRainEffect LEDRainEffect;
