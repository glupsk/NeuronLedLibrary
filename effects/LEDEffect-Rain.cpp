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

#include "LEDEffect-Rain.h"
#include "LEDLayers.h"
#include "LEDManager.h"

#include "Arduino.h"
#include "Kaleidoscope-FocusSerial.h"
#include "app_timer.h"
#include <math.h>

/*
 * Typing fast speeds the rain up in proportion to the typing rate, smoothed over smooth_s seconds:
 * led.rain.tempo times at 1 key a second, up to max times
 */
static constexpr float tempo_smooth_s = 1.5f;
static constexpr float tempo_max = 24.0f;

/* Set by the timer's interrupt; waking from it lets the loop run and draw the frame */
static volatile bool rain_frame_due = false;
static app_timer_t rain_timer_data = {};
static const app_timer_id_t rain_timer = &rain_timer_data;

static void rain_timer_handler( void * p_context )
{
    (void)p_context;
    rain_frame_due = true;
}

void LEDRainEffect::timer_start( void )
{
    if( timer_running == true )
    {
        return;
    }
    if( timer_created == false )
    {
        if( app_timer_create( &rain_timer, APP_TIMER_MODE_REPEATED, rain_timer_handler ) != NRF_SUCCESS )
        {
            return;
        }
        timer_created = true;
    }
    const uint32_t rtc_hz = APP_TIMER_CLOCK_FREQ / ( APP_TIMER_CONFIG_RTC_FREQUENCY + 1 );

    if( app_timer_start( rain_timer, ( rtc_hz + settings.hz / 2 ) / settings.hz, nullptr ) == NRF_SUCCESS )
    {
        timer_running = true;
        frame_last_us = micros();
    }
}

void LEDRainEffect::timer_stop( void )
{
    if( timer_running == true )
    {
        app_timer_stop( rain_timer );
        timer_running = false;
    }
    rain_frame_due = false;
}

/*
 * The palette: background (0), a 14-step ramp from dark to the full rain color (1-14), and the head
 * color (15). The ramp is squared: a trail that stays dark longer looks more like the film.
 */
void LEDRainEffect::palette_build( void )
{
    uint8_t k;
    uint8_t i;

    for( k = 0; k < 16; k++ )
    {
        for( i = 0; i < 3; i++ )
        {
            float f = (float)k / 14.0f;
            int16_t bg = settings.bg[ i ];

            if( k == 0 )
            {
                colors[ k ][ i ] = settings.bg[ i ];
            }
            else if( k == 15 )
            {
                colors[ k ][ i ] = settings.head[ i ];
            }
            else
            {
                colors[ k ][ i ] = (uint8_t)( bg + ( settings.color[ i ] - bg ) * f * f + 0.5f );
            }
        }
        colors[ k ][ 3 ] = 0;   /* White, on devices that have it */
    }
}

/* LED id of a key: row by row, skipping r4c4-r4c7, which have no key */
static uint8_t led_of( uint8_t row, uint8_t col )
{
    if( row < 4 )
    {
        return row * 12 + col;
    }
    return ( col < 4 ) ? 48 + col : 52 + ( col - 8 );
}

/*
 * Rows 0-3 are the finger keys. The thumb keys sit in an arc under the inner columns of each half
 * (r4c0-r4c3 outer to inner under columns 3, 4 and 5, with r4c3 furthest in; the right thumbs
 * mirror that), so they continue those columns.
 */
void LEDRainEffect::columns_build( void )
{
    static const int8_t thumbs[ columns_cnt ][ 2 ] =   /* row 4 columns under each finger column, -1 = none */
    {
        { -1, -1 }, { -1, -1 }, { -1, -1 }, { 0, -1 }, { 1, -1 }, { 2, 3 },
        { 9, 8 },   { 10, -1 }, { 11, -1 }, { -1, -1 }, { -1, -1 }, { -1, -1 },
    };
    uint8_t c;
    uint8_t r;
    uint8_t k;

    for( c = 0; c < columns_cnt; c++ )
    {
        uint8_t n = 0;

        for( r = 0; r < 4; r++ )
        {
            column_keys[ c ][ n++ ] = led_of( r, c );
        }
        for( k = 0; k < 2; k++ )
        {
            if( thumbs[ c ][ k ] >= 0 )
            {
                column_keys[ c ][ n++ ] = led_of( 4, thumbs[ c ][ k ] );
            }
        }
        column_len[ c ] = n;
    }
}

/* Small, fast random numbers in [0, 1): xorshift32 */
float LEDRainEffect::rnd( void )
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return (float)( rng >> 8 ) * ( 1.0f / 16777216.0f );
}

void LEDRainEffect::drop_start( uint8_t col, uint8_t from_key )
{
    if( drops_cnt == drops_max )
    {
        return;
    }
    drops[ drops_cnt ].col = col;
    drops[ drops_cnt ].key = (int8_t)from_key - 1;
    drops[ drops_cnt ].pos = from_key;
    drops[ drops_cnt ].speed = ( 0.5f + rnd() ) * settings.speed;
    drops_cnt++;
}

/* Whether a drop in column col is still on its first key: a new drop at the top would merge with it */
bool_t LEDRainEffect::top_busy( uint8_t col )
{
    uint8_t i;

    for( i = 0; i < drops_cnt; i++ )
    {
        if( drops[ i ].col == col && drops[ i ].pos < 1.0f )
        {
            return true;
        }
    }
    return false;
}

/*
 * Note the keys that went down since the last sample. Runs every loop round while the rain runs, so
 * short taps between frames count too: key reports from the keyscanner wake the loop.
 */
void LEDRainEffect::keys_sample( void )
{
    static_assert( KeyAddr::upper_limit <= 64, "keys_down and keys_new have a bit for each key" );
    uint64_t down = 0;

    for( auto key_addr : KeyAddr::all() )
    {
        if( kaleidoscope::Runtime.device().isKeyswitchPressed( key_addr ) )
        {
            down |= 1ULL << key_addr.toInt();
        }
    }
    keys_new |= down & ~keys_down;
    keys_down = down;
}

/*
 * How much room a new drop at the top of column col has: the squared distance to the nearest falling
 * head, in keys, diagonals included. -1 if a drop in the same column is less than 2 keys down, so the
 * two would run together; drops in the columns beside it may be anywhere.
 */
float LEDRainEffect::column_room( uint8_t col )
{
    static constexpr float spacing_min = 2.0f;
    float nearest = 1e9f;
    uint8_t i;

    for( i = 0; i < drops_cnt; i++ )
    {
        float dc = (float)col - (float)drops[ i ].col;
        float dr = drops[ i ].pos;     /* The new drop starts at the top, key 0 */

        if( drops[ i ].col == col && dr < spacing_min )
        {
            return -1.0f;
        }
        if( dc * dc + dr * dr < nearest )
        {
            nearest = dc * dc + dr * dr;
        }
    }
    return nearest;
}

/* Whether no drop is falling in column col */
bool_t LEDRainEffect::column_empty( uint8_t col )
{
    uint8_t i;

    for( i = 0; i < drops_cnt; i++ )
    {
        if( drops[ i ].col == col )
        {
            return false;
        }
    }
    return true;
}

/*
 * The column for a new automatic drop: half the time a random empty column (always with room: only a
 * drop in the same column blocks one), so drops tend to fill empty columns before doubling up.
 * Otherwise, or when there is none, of 3 random columns the one with the most room (Mitchell's
 * best-candidate sampling), so drops still spread out like blue noise; picking from every column
 * instead would always give the same farthest columns. If none of the 3 has room, the roomiest of
 * all. -1 if no column has room.
 */
int8_t LEDRainEffect::column_pick( void )
{
    static constexpr uint8_t candidates_cnt = 3;
    static constexpr float empty_first = 0.5f;     /* Chance of looking for an empty column first */
    uint8_t empty[ columns_cnt ];
    uint8_t empty_cnt = 0;
    int8_t best = -1;
    float best_room = -1.0f;
    uint8_t n;
    uint8_t c;

    if( rnd() < empty_first )
    {
        for( c = 0; c < columns_cnt; c++ )
        {
            if( column_empty( c ) == true )
            {
                empty[ empty_cnt++ ] = c;
            }
        }
    }
    if( empty_cnt > 0 )
    {
        return (int8_t)empty[ (uint8_t)( rnd() * empty_cnt ) ];
    }

    for( n = 0; n < candidates_cnt; n++ )
    {
        c = (uint8_t)( rnd() * columns_cnt );
        float room = column_room( c );

        if( room >= 0.0f && room > best_room )
        {
            best_room = room;
            best = (int8_t)c;
        }
    }
    if( best >= 0 )
    {
        return best;
    }

    for( c = 0; c < columns_cnt; c++ )
    {
        float room = column_room( c );

        if( room >= 0.0f && room > best_room )
        {
            best_room = room;
            best = (int8_t)c;
        }
    }
    return best;
}

void LEDRainEffect::begin( void )
{
    columns_build();
    rng = micros() | 1;
    drops_cnt = 0;
    spawn_in = 0.2f;
    memset( level, 0, sizeof( level ) );
    memset( flash_left_ms, 0, sizeof( flash_left_ms ) );
    memset( colormap, 0, sizeof( colormap ) );
    typing_rate = 0.0f;
    tempo = 1.0f;
    keys_sample();      /* Keys already down, like the one that switched to the rain, are no presses */
    keys_new = 0;
    paused = false;
    shown = true;
    palette_build();

    /* Every layer shows the rain, so a layer change doesn't flash the saved colors */
    LEDManager.effect_colors_set( &colors, colormap );
    LEDManager.effect_colors_send( true, true );
    skip_activate = true;
}

void LEDRainEffect::end( void )
{
    shown = false;
    timer_stop();
    LEDManager.effect_colors_set( nullptr, nullptr );
    LEDManager.effect_colors_restore();
}

void LEDRainEffect::run( void )
{
    uint32_t now_us;
    float dt;

    /*
     * Nothing to draw while the LEDs are off (the LED off key, or idle on battery), nor while no
     * computer is connected, when the layer effect doesn't redraw: let the Neuron sleep, and don't
     * watch the keys meanwhile
     */
    if( LEDManager.leds_enabled() == false || Communications.is_host_connected() == false )
    {
        timer_stop();
        paused = true;
        return;
    }

    /*
     * Coming back, keys already down are no presses, or the ones pressed meanwhile would all land in
     * the first frame
     */
    keys_sample();
    if( paused == true )
    {
        paused = false;
        keys_new = 0;
    }
    timer_start();

    if( rain_frame_due == false )
    {
        return;
    }
    rain_frame_due = false;

    /*
     * Seconds since the last frame; after a stall (over two frames, and over 0.1 s), carry on instead
     * of jumping ahead
     */
    now_us = micros();
    dt = (float)( now_us - frame_last_us ) * 1e-6f;
    frame_last_us = now_us;
    dt = fminf( dt, fmaxf( 0.1f, 2.0f / settings.hz ) );

    frame( dt );
}

void LEDRainEffect::frame( float dt )
{
    const float spawn_interval = 0.5f / settings.density;     /* Seconds between drops, on average */
    float rain_dt;
    float tempo_target = 1.0f;
    uint64_t presses = keys_new;
    uint8_t finger_presses = 0;
    bool_t changed = false;
    uint8_t led;
    uint8_t i;

    keys_new = 0;

    /*
     * Only the finger keys (rows 0-3) count: the thumb keys (Space, modifiers, layer keys) neither
     * start drops nor speed the rain up. A finger key's column and its place in it are its matrix
     * column and row.
     */
    for( auto key_addr : KeyAddr::all() )
    {
        if( ( presses & ( 1ULL << key_addr.toInt() ) ) == 0 || key_addr.row() >= 4 || key_addr.col() >= columns_cnt )
        {
            continue;
        }
        finger_presses++;

        if( settings.keys == KEYS_AT_KEY )
        {
            drop_start( key_addr.col(), key_addr.row() );
        }
        else if( settings.keys == KEYS_AT_TOP && top_busy( key_addr.col() ) == false )
        {
            drop_start( key_addr.col(), 0 );
        }
    }

    /* Each press adds to a typing rate that decays, and the rain's clock runs that much faster. */
    typing_rate = typing_rate * expf( -dt / tempo_smooth_s ) + finger_presses / tempo_smooth_s;
    tempo_target = fminf( 1.0f + typing_rate * ( settings.tempo - 1.0f ), tempo_max );

    /* Speeding up follows the typing at once; slowing down eases off over led.rain.cooldown */
    if( tempo_target >= tempo )
    {
        tempo = tempo_target;
    }
    else
    {
        tempo = fmaxf( tempo_target, 1.0f + ( tempo - 1.0f ) * expf( -dt * 0.693147f / settings.cooldown ) );
    }
    rain_dt = dt * tempo;

    /* Linear fade over trail_ms of rain time. The palette ramp is squared, so it looks fastest at first. */
    for( led = 0; led < leds_cnt; led++ )
    {
        level[ led ] -= rain_dt * 1000.0f / settings.trail_ms;
        if( level[ led ] < 0.0f )
        {
            level[ led ] = 0.0f;
        }
        if( flash_left_ms[ led ] > 0.0f )
        {
            /* Shorter as the rain falls faster, as much as led.rain.flashtempo says */
            flash_left_ms[ led ] -= dt * ( 1.0f + ( tempo - 1.0f ) * settings.flash_tempo ) * 1000.0f;
        }
    }

    /*
     * Drops start at an even pace with some jitter, each in the free column picked to spread them out.
     * Several in one frame when the pace is faster than the frames; run() already limits dt after a
     * stall, and each round starts a drop or stops, so this ends after drops_max at most.
     */
    spawn_in -= dt * ( 1.0f + ( tempo - 1.0f ) * settings.spawn_tempo );
    while( spawn_in <= 0.0f )
    {
        int8_t c = ( drops_cnt < drops_max ) ? column_pick() : -1;

        if( c < 0 )
        {
            spawn_in = 0.1f;        /* No column has room, or every drop is in use: try again shortly */
            break;
        }
        drop_start( (uint8_t)c, 0 );
        spawn_in += ( 0.6f + 0.8f * rnd() ) * spawn_interval;
    }

    for( i = 0; i < drops_cnt; i++ )
    {
        drop_t * p_drop = &drops[ i ];
        uint8_t len = column_len[ p_drop->col ];
        int16_t to;
        int16_t k;

        p_drop->pos += p_drop->speed * rain_dt;
        to = (int16_t)p_drop->pos;

        /* Every key the head reached this frame flashes in the head color */
        for( k = p_drop->key + 1; k <= to && k < len; k++ )
        {
            led = column_keys[ p_drop->col ][ k ];
            level[ led ] = 1.0f;
            flash_left_ms[ led ] = settings.flash_ms;
        }
        if( to > p_drop->key )
        {
            p_drop->key = (int8_t)( to < len ? to : len );
        }

        if( to < len )
        {
            /* Full color while the drop is on the key; the trail fades behind it */
            level[ column_keys[ p_drop->col ][ to ] ] = 1.0f;
        }
        else
        {
            /* Fell off the bottom: gone */
            drops[ i ] = drops[ drops_cnt - 1 ];
            drops_cnt--;
            i--;
        }
    }

    for( led = 0; led < leds_cnt; led++ )
    {
        uint8_t color = ( flash_left_ms[ led ] > 0.0f ) ? 15 : (uint8_t)( level[ led ] * 14.0f + 0.5f );

        if( colormap[ led ] != color )
        {
            colormap[ led ] = color;
            changed = true;
        }
    }

    /* The active layer's colormap; the palette stays */
    if( changed == true )
    {
        LEDManager.effect_colors_send( false, false );
    }
}

void LEDRainEffect::activate( void )
{
    /*
     * Right after begin() the keyscanner still has the saved colors, and it redraws on this mode
     * message. Wait for the refresh that follows sending the rain's colors.
     */
    if( skip_activate == true )
    {
        skip_activate = false;
        return;
    }

    LEDLayers.activate();
}

class LEDRainEffect LEDRainEffect;
