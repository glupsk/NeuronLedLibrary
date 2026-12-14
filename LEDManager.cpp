/* LEDManager - Managing the LED states and processes like led effects, layers, communication etc.
 * Copyright (C) 2025 DygmaLabs, S. L.
 *
 * The MIT License (MIT)
 * Copyright © 2025 <copyright holders>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the “Software”), to deal in the
 * Software without restriction, including without limitation the rights to use,
 * copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR
 * PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
 * LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 * TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
 * OTHER DEALINGS IN THE SOFTWARE.
 */

#include "Config_manager.h"
#include "kbd_if_manager.h"
#include "LEDManager.h"

#include "LEDEffect-BatteryStatus-Defy.h"
#include "LEDEffect-Bluetooth-Pairing-Defy.h"
#include "LEDEffect-Rain.h"
#include "LEDEffect-Rainbow-Defy.h"
#include "LEDEffect-SolidColor-Defy.h"
#include "LEDEffect-Stalker-Defy.h"
#include "LEDPalette.h"

#include "Kaleidoscope-FocusSerial.h"
#include "Adafruit_TinyUSB.h"
#include "Ble_composite_dev.h"
#include "common.h"

const LEDManager::LEDEffect_list_t LEDManager::LEDEffect_list_regular =
{
    &LEDLayers, &LEDRainbowEffectDefy, &LEDRainbowWaveEffectDefy, &LEDStalkerDefy,
    &solidRedDefy, &solidGreenDefy, &solidBlueDefy, &solidWhiteDefy, &solidBlackDefy,
    &LEDRainEffect,
};

const LEDManager::LEDEffect_list_t LEDManager::LEDEffect_list_specific =
{
    &LEDBatteryStatusDefy, &LEDBluetoothPairingDefy,
};

const LEDManager::idleleds_conf_t LEDManager::idleleds_conf_default =
{
    .true_sleep_enabled = false,
    .true_sleep_time_ms = DEFAULT_TRUE_SLEEP_TIME_MS,       /* 10 minutes */
    .leds_off_wired_time_ms = DEFAULT_LEDS_OFF_WIRED_TIME_MS,   /*  5 minutes */
    .leds_off_wireless_time_ms = DEFAULT_LEDS_OFF_WIRELESS_TIME_MS, /*  1 minute  */
};

const LEDManager::brightness_conf_t LEDManager::brightness_conf_default =
{
    .wired_backlight = 255,
    .wired_underglow = 255,
    .wireless_backlight = 125,
    .wireless_underglow = 125,
    .is_valid = 0x00,                   /* The valid brightness config when is_valid == 0x00 */
};

result_t LEDManager::init( const LEDManager_init_config_t & config )
{
    result_t result = RESULT_ERR;

    /* Load the LEDManager memory-stored configuration */
    result = cfgmem_config_load();
    EXIT_IF_ERR( result, "cfgmem_config_load failed" );

    /* Initialize the keyboard interface */
    result = kbdif_initialize( );
    EXIT_IF_ERR( result, "kbdif_initialize failed" );

    /* Initialize the Idle LEDs */
    result = idleleds_init();
    EXIT_IF_ERR( result, "idleleds_init failed" );

    /* Initialize the LEDs brightness */
    result = brightness_init();
    EXIT_IF_ERR( result, "brightness_init failed" );

    /* Initialize the keyscanner communication interface */
    result = comks_init( );
    EXIT_IF_ERR( result, "com_ks_init failed" );

    /* Initialize the led color palette */
    result = palette_init( config );
    EXIT_IF_ERR( result, "palette_init failed" );

    /* Initialize the led layers */
    result = layers_init( config );
    EXIT_IF_ERR( result, "layers_init failed" );

    /* Initialize the default led effect to be the LEDLayers one */
    p_LEDEffect = &LEDLayers;

_EXIT:
    return result;
}

result_t LEDManager::palette_init( const LEDManager_init_config_t & config )
{
    result_t result = RESULT_ERR;

    ASSERT_DYGMA( config.p_LEDPalette != nullptr, "Missing LEDPalette instance" );

    /* Save the LED Palette instance */
    p_LEDPalette = config.p_LEDPalette;

    result = p_LEDPalette->init();
    EXIT_IF_ERR( result, "p_LEDPalette->init failed" );

_EXIT:
    return result;
}

result_t LEDManager::layers_init( const LEDManager_init_config_t & config )
{
    result_t result = RESULT_ERR;
    LEDLayers::LEDLayers_config_t layers_config;

    /* Prepare the LEDLayers configuration */
    layers_config.p_LEDDevice_list = config.p_LEDDevice_list;

    /* Initialize the led layers */
    result = LEDLayers.init( layers_config );
    EXIT_IF_ERR( result, "LEDLayers.init failed" );

    /* Set up the fade effect mode */
    LEDLayers.fade_effect_setup( p_ledmanager_conf->fade_effect );

_EXIT:
    return result;
}

/****************************************************/
/*                   Config Memory                  */
/****************************************************/

result_t LEDManager::cfgmem_config_load( void )
{
    result_t result = RESULT_ERR;

    /* Get the LEDManager configuration */
    result = ConfigManager.config_item_request( ConfigManager::CFG_ITEM_TYPE_LEDS_LEDMANAGER, (const void **)&p_ledmanager_conf );
    EXIT_IF_ERR( result, "ConfigManager.config_item_request failed" );

    /* Check if the fade effect config is cleared */
    if( p_ledmanager_conf->fade_effect == 0xFF )
    {
        cfgmem_fade_effect_config_save( 0 );
    }

_EXIT:
    return result;
}

void LEDManager::cfgmem_fade_effect_config_save( uint8_t fade_effect )
{
    result_t result = RESULT_ERR;

    result = ConfigManager.config_item_update( &p_ledmanager_conf->fade_effect, &fade_effect, sizeof( p_ledmanager_conf->fade_effect ) );
    ASSERT_DYGMA( result == RESULT_OK, "ConfigManager.config_item_update failed" );

    UNUSED( result );
}

void LEDManager::cfgmem_idleleds_config_save( const idleleds_conf_t * p_new_conf )
{
    result_t result = RESULT_ERR;

    result = ConfigManager.config_item_update( p_idleleds_conf, p_new_conf, sizeof( idleleds_conf_t) );
    ASSERT_DYGMA( result == RESULT_OK, "ConfigManager.config_item_update failed" );

    UNUSED( result );
}

void LEDManager::cfgmem_idleleds_true_sleep_enabled_save( bool_t true_sleep_enabled )
{
    result_t result = RESULT_ERR;

    result = ConfigManager.config_item_update( &p_idleleds_conf->true_sleep_enabled, &true_sleep_enabled, sizeof( p_idleleds_conf->true_sleep_enabled) );
    ASSERT_DYGMA( result == RESULT_OK, "ConfigManager.config_item_update failed" );

    UNUSED( result );
}

void LEDManager::cfgmem_idleleds_true_sleep_time_ms_save( uint32_t true_sleep_time_ms )
{
    result_t result = RESULT_ERR;

    result = ConfigManager.config_item_update( &p_idleleds_conf->true_sleep_time_ms, &true_sleep_time_ms, sizeof( p_idleleds_conf->true_sleep_time_ms) );
    ASSERT_DYGMA( result == RESULT_OK, "ConfigManager.config_item_update failed" );

    UNUSED( result );
}

void LEDManager::cfgmem_idleleds_leds_off_wired_time_ms_save( uint32_t leds_off_wired_time_ms )
{
    result_t result = RESULT_ERR;

    result = ConfigManager.config_item_update( &p_idleleds_conf->leds_off_wired_time_ms, &leds_off_wired_time_ms, sizeof( p_idleleds_conf->leds_off_wired_time_ms) );
    ASSERT_DYGMA( result == RESULT_OK, "ConfigManager.config_item_update failed" );

    UNUSED( result );
}

void LEDManager::cfgmem_idleleds_leds_off_wireless_time_ms_save( uint32_t leds_off_wireless_time_ms )
{
    result_t result = RESULT_ERR;

    result = ConfigManager.config_item_update( &p_idleleds_conf->leds_off_wireless_time_ms, &leds_off_wireless_time_ms, sizeof( p_idleleds_conf->leds_off_wireless_time_ms) );
    ASSERT_DYGMA( result == RESULT_OK, "ConfigManager.config_item_update failed" );

    UNUSED( result );
}

void LEDManager::cfgmem_brightness_config_save( const brightness_conf_t * p_new_conf )
{
    result_t result = RESULT_ERR;

    result = ConfigManager.config_item_update( p_brightness_conf, p_new_conf, sizeof( brightness_conf_t) );
    ASSERT_DYGMA( result == RESULT_OK, "ConfigManager.config_item_update failed" );

    UNUSED( result );
}

void LEDManager::cfgmem_brightness_wired_backlight_save( uint8_t wired_backlight )
{
    result_t result = RESULT_ERR;

    result = ConfigManager.config_item_update( &p_brightness_conf->wired_backlight, &wired_backlight, sizeof( p_brightness_conf->wired_backlight) );
    ASSERT_DYGMA( result == RESULT_OK, "ConfigManager.config_item_update failed" );

    UNUSED( result );
}

void LEDManager::cfgmem_brightness_wired_underglow_save( uint8_t wired_underglow )
{
    result_t result = RESULT_ERR;

    result = ConfigManager.config_item_update( &p_brightness_conf->wired_underglow, &wired_underglow, sizeof( p_brightness_conf->wired_underglow) );
    ASSERT_DYGMA( result == RESULT_OK, "ConfigManager.config_item_update failed" );

    UNUSED( result );
}

void LEDManager::cfgmem_brightness_wireless_backlight_save( uint8_t wireless_backlight )
{
    result_t result = RESULT_ERR;

    result = ConfigManager.config_item_update( &p_brightness_conf->wireless_backlight, &wireless_backlight, sizeof( p_brightness_conf->wireless_backlight) );
    ASSERT_DYGMA( result == RESULT_OK, "ConfigManager.config_item_update failed" );

    UNUSED( result );
}

void LEDManager::cfgmem_brightness_wireless_underglow_save( uint8_t wireless_underglow )
{
    result_t result = RESULT_ERR;

    result = ConfigManager.config_item_update( &p_brightness_conf->wireless_underglow, &wireless_underglow, sizeof( p_brightness_conf->wireless_underglow) );
    ASSERT_DYGMA( result == RESULT_OK, "ConfigManager.config_item_update failed" );

    UNUSED( result );
}

/****************************************************/
/*                    LED Control                   */
/****************************************************/

void LEDManager::leds_enable( void )
{
    leds_enabled_flag = true;

    update_brightness( BRIGHTNESS_LED_EFFECT_NONE, true );
}

void LEDManager::leds_disable( void )
{
    leds_enabled_flag = false;

    update_brightness( BRIGHTNESS_LED_EFFECT_NONE, true );
}

void LEDManager::leds_toggle( void )
{
    if( leds_enabled_flag == true )
    {
        leds_disable();
    }
    else
    {
        leds_enable();
    }
}

bool_t LEDManager::leds_enabled( void )
{
    return leds_enabled_flag;
}

void LEDManager::com_mode_set( bool_t wireless )
{
    bool_t com_mode_changed = ( com_mode_wired_flag != wireless ) ? true : false;

    com_mode_wired_flag = wireless;

    if( com_mode_changed == true )
    {
        idleleds_reset();
    }
}

void LEDManager::com_new_connection_set( void )
{
    idleleds_new_connection = true;
}

void LEDManager::update_brightness( brightness_led_effect_t led_effect, bool_t take_brightness_control )
{
    /*
     * NOTE: Instead of directly sending the brightness message, we set a timeout for which we wait if there come other
     *       brightness requests. This is for preventing possible led flickering due to high-rate brightness changes.
     */

    /* Save the brightness control flags */
    brightness_led_effect = led_effect;
    brightness_take_control = take_brightness_control;

    /* Request the Update of the brightness after the timeout elapses */
    timer_set_ms( &brightness_update_timer, BRIGHTNESS_UPDATE_TIMEOUT_MS );
    brightness_update_flag = true;
}

/****************************************************/
/*         LED Effect control and navigation        */
/****************************************************/

LEDEffect * LEDManager::led_effect_search_type( const LEDEffect_list_t & effect_list, LEDEffect::led_effect_type_t effect_type )
{
    LEDEffect * p_led_effect;
    led_effect_id_t i;

    /* Search the regular LED effect list */
    for( i = 0; i < (led_effect_id_t)effect_list.size(); i++ )
    {
       p_led_effect = effect_list[i];

       if( p_led_effect->type_get() == effect_type )
       {
           return p_led_effect;
       }
    }

    return nullptr;
}

LEDEffect * LEDManager::led_effect_search_type( LEDEffect::led_effect_type_t effect_type )
{
    LEDEffect * p_led_effect;

    /* Search the regular LED effect list */
    p_led_effect = led_effect_search_type( LEDEffect_list_regular, effect_type );
    if( p_led_effect != nullptr )
    {
        return p_led_effect;
    }

    /* Search the specific LED effect list */
    p_led_effect = led_effect_search_type( LEDEffect_list_specific, effect_type );
    if( p_led_effect != nullptr )
    {
        return p_led_effect;
    }

    return nullptr;
}

void LEDManager::led_effect_set_type( LEDEffect::led_effect_type_t effect_type, bool_t prio )
{
    LEDEffect * p_led_effect;

    /* Check if there is a priority LED effect already active */
    if( p_LEDEffect_prio != nullptr )
    {
        return;
    }

    /* Search the led effect by type */
    p_led_effect = led_effect_search_type( effect_type );
    if( p_led_effect == nullptr )
    {
        ASSERT_DYGMA( false, "Invalid LED effect type detected" );
        return;
    }

    if( prio == true )
    {
        p_LEDEffect_prio = p_led_effect;
    }
    else
    {
        p_LEDEffect = p_led_effect;
        led_effect_id_regular_sync();
    }

    led_effect_activate();
}

/*
 * Keep the LED effect key's position in step with the regular effect, so it carries on from there.
 * Unchanged for an effect that isn't in its list.
 */
void LEDManager::led_effect_id_regular_sync( void )
{
    for( led_effect_id_t id = 0; id < (led_effect_id_t)LEDEffect_list_regular.size(); id++ )
    {
        if( LEDEffect_list_regular[ id ] == p_LEDEffect )
        {
            LEDEffect_id_regular = id;
            return;
        }
    }
}

void LEDManager::led_effect_set_id( led_effect_id_t id )
{
//    /* Check if there is a priority LED effect currenty active */
//    if( p_LEDEffect_prio != nullptr )
//    {
//        return;
//    }

    /* Set the LED effect */
    p_LEDEffect = LEDEffect_list_regular[id];

    led_effect_activate( );
}

void LEDManager::led_effect_set_next( void )
{
    /* The LED effect key (or led.mode next/previous) ends live mode and brings the saved colors back */
    if( LEDLayers.live_is_active() == true )
    {
        live_end();
        return;
    }

    if( leds_enabled_flag == false )
    {
        return;
    }

    /* Check if there is a priority LED effect currenty active */
    if( p_LEDEffect_prio != nullptr )
    {
        return;
    }

    LEDEffect_id_regular++;
    if( LEDEffect_id_regular >= (led_effect_id_t)LEDEffect_list_regular.size() )
    {
        LEDEffect_id_regular = 0;
    }

    led_effect_set_id( LEDEffect_id_regular );
}

void LEDManager::led_effect_set_previous( void )
{
    /* The LED effect key (or led.mode next/previous) ends live mode and brings the saved colors back */
    if( LEDLayers.live_is_active() == true )
    {
        live_end();
        return;
    }

    if( leds_enabled_flag == false )
    {
        return;
    }

    /* Check if there is a priority LED effect currenty active */
    if( p_LEDEffect_prio != nullptr )
    {
        return;
    }

    LEDEffect_id_regular--;
    if( LEDEffect_id_regular < 0 )
    {
        LEDEffect_id_regular = LEDEffect_list_regular.size() - 1;
    }

    led_effect_set_id( LEDEffect_id_regular );
}

void LEDManager::led_effect_set( LEDEffect::led_effect_type_t effect_type )
{
    led_effect_set_type( effect_type, false );
}

void LEDManager::led_effect_set_prio( LEDEffect::led_effect_type_t effect_type )
{
    led_effect_set_type( effect_type, true );
}

void LEDManager::led_effect_reset_prio( void )
{
    p_LEDEffect_prio = nullptr;

    led_effect_activate();
}

/*
 * A toggle-effect key: switch to regular effect index (its place in LEDEffect_list_regular, 0 = the
 * layer colors), or back to the effect used before when it is already on. Like the LED effect key,
 * it only ends live mode when live mode is on, and does nothing while the LEDs are off or a priority
 * effect (Bluetooth pairing, battery level) holds them.
 */
void LEDManager::led_effect_toggle( uint8_t index )
{
    if( LEDLayers.live_is_active() == true )
    {
        live_end();
        return;
    }
    if( leds_enabled_flag == false || p_LEDEffect_prio != nullptr || index >= LEDEffect_list_regular.size() )
    {
        return;
    }

    LEDEffect * p_target = LEDEffect_list_regular[ index ];
    if( p_LEDEffect == p_target )
    {
        /*
         * Back to the effect used before, or to the layer colors when there is none or it is the one
         * showing (e.g. the LED effect key went there since)
         */
        p_target = p_toggle_return_effect;
        if( p_target == nullptr || p_target == p_LEDEffect )
        {
            p_target = LEDEffect_list_regular[ 0 ];
        }
    }
    else
    {
        p_toggle_return_effect = p_LEDEffect;
    }

    p_LEDEffect = p_target;
    led_effect_id_regular_sync();
    led_effect_activate();
}

extern "C" void ledmanager_effect_toggle( uint8_t index )
{
    LEDManager.led_effect_toggle( index );
}

/*
 * An LED brightness key: step the backlight brightness that shows up or down one level, whatever
 * effect shows. Kept in RAM only and never saved: it ends when the connection to the computer drops
 * (unplugged, Bluetooth gone) or the keyboard restarts, and the brightness set before comes back.
 * The LEDs' light grows in proportion to the value but the eye sees ratios, so the levels grow by
 * about 26% each (a third of a doubling) and every step looks alike. A value between levels, e.g.
 * set in Bazecor, moves from the level nearest to it. Does nothing while the LEDs are off, like the
 * LED effect key.
 */
void LEDManager::brightness_step( bool_t up )
{
    static const uint8_t levels[] = { 0, 1, 2, 3, 4, 5, 6, 8, 10, 13, 16, 20, 25, 32, 40, 51, 64, 81, 102, 128, 161, 203, 255 };
    static constexpr int8_t levels_cnt = sizeof( levels );
    int8_t i = 0;
    int16_t value;

    if( leds_enabled_flag == false )
    {
        return;
    }

    /* The brightness that shows now (see comks_update_brightness) */
    if( key_brightness >= 0 )
    {
        value = key_brightness;
    }
    else if( LEDLayers.live_is_active() == true && live_brightness >= 0 )
    {
        value = live_brightness;
    }
    else
    {
        value = ( com_mode_wired_flag == true ) ? p_brightness_conf->wired_backlight : p_brightness_conf->wireless_backlight;
    }

    /* The level nearest the value, comparing ratios: past the geometric middle of two levels, the upper one */
    if( value > 0 )
    {
        for( i = 1; i < levels_cnt - 1 && value >= levels[ i + 1 ]; i++ )
        {
        }
        if( i < levels_cnt - 1 && (int32_t)value * value >= (int32_t)levels[ i ] * levels[ i + 1 ] )
        {
            i++;
        }
    }

    i += ( up == true ) ? 1 : -1;
    if( i < 0 )
    {
        i = 0;
    }
    if( i > levels_cnt - 1 )
    {
        i = levels_cnt - 1;
    }

    key_brightness = levels[ i ];
    effect_brightness_update();
}

/*
 * Whether a computer is connected. Over Bluetooth, Communications.is_host_connected() stays true from
 * when Bluetooth starts until the keyboard restarts, connected or not, so ask Bluetooth itself there.
 */
static bool_t host_connected_now( void )
{
    if( ble_innited() == true )
    {
        return ble_connected();
    }
    return Communications.is_host_connected();
}

/* The brightness from the keys ends when the connection to the computer drops */
void LEDManager::key_brightness_watch( void )
{
    bool_t host_connected = host_connected_now();

    if( host_connected == key_brightness_host_connected )
    {
        return;
    }
    key_brightness_host_connected = host_connected;

    if( host_connected == false && key_brightness >= 0 )
    {
        key_brightness = -1;
        effect_brightness_update();
    }
}

extern "C" void ledmanager_brightness_step( bool up )
{
    LEDManager.brightness_step( up );
}

LEDEffect::led_effect_type_t LEDManager::led_effect_get_active_type( void )
{
    return ( p_LEDEffect_prio != nullptr ) ? p_LEDEffect_prio->type_get() : p_LEDEffect->type_get();
}

void LEDManager::led_effect_activate( void )
{
    LEDEffect * p_new = ( p_LEDEffect_prio != nullptr ) ? p_LEDEffect_prio : p_LEDEffect;

    /* Tell the effects when they start and stop showing */
    if( p_new != p_LEDEffect_shown )
    {
        LEDEffect * p_old = p_LEDEffect_shown;

        p_LEDEffect_shown = p_new;
        if( p_old != nullptr )
        {
            p_old->end();
        }
        if( p_new != nullptr )
        {
            p_new->begin();
        }
    }

    if( p_new != nullptr )
    {
        p_new->activate();
    }
}

void LEDManager::led_effect_refresh( void )
{
    /* We call the led_effect_activate to refresh the current setup */
    led_effect_activate();
}

/****************************************************/
/*         LED Layers control and navigation        */
/****************************************************/

void LEDManager::led_layer_set( kbdapi_led_layer_id_t layer_id )
{
    LEDLayers.active_layer_id_set( layer_id );

    /* Live updates only refresh the active layer, so bring the new one up to date */
    if( LEDLayers.live_is_active() == true )
    {
        live_dirty_layer = true;
    }

    /* Attempt to activate new layer only if the "Layers led effect type is active" */
    if( led_effect_get_active_type( ) == LEDLayers.type_get() )
    {
        led_effect_activate( );
    }
}

/****************************************************/
/*                Keyboard interface                */
/****************************************************/

result_t LEDManager::kbdif_initialize()
{
    result_t result = RESULT_ERR;
    kbdif_conf_t config;

    /* Prepare the kbdif configuration */
    config.p_instance = this;
    config.handlers = &kbdif_handlers;

    /* Initialize the kbdif */
    result = kbdif_init( &p_kbdif, &config );
    EXIT_IF_ERR( result, "kbdif_init failed" );

    /* Add the kbdif into the kbdif manager */
    result = kbdifmgr_add( p_kbdif );
    EXIT_IF_ERR( result, "kbdifmgr_add failed" );

_EXIT:
    return result;
}

kbdapi_event_result_t LEDManager::kbdif_key_event_cb( void * p_instance, kbdapi_key_t * p_key )
{
    LEDManager * p_LEDManager = ( LEDManager *)p_instance;

    if ( p_LEDManager->idleleds_state == IDLELEDS_STATE_OFF )
    {
        p_LEDManager->leds_enable();
    }

    p_LEDManager->idleleds_reset_timer();

    return KBDAPI_EVENT_RESULT_IGNORED;
}

kbdapi_event_result_t LEDManager::kbdif_command_event_cb( void * p_instance, const char * p_command )
{
    LEDManager * p_LEDManager = ( LEDManager *)p_instance;
    kbdapi_event_result_t result = KBDAPI_EVENT_RESULT_IGNORED;

    result = p_LEDManager->command_live_process( p_command );
    EXIT_IF_KBDAPI_NOT_IGNORED( result );

    result = p_LEDManager->command_led_process( p_command );
    EXIT_IF_KBDAPI_NOT_IGNORED( result );

    result = p_LEDManager->command_idleleds_process( p_command );
    EXIT_IF_KBDAPI_NOT_IGNORED( result );

    result = LEDRainEffect.command_process( p_command );
    EXIT_IF_KBDAPI_NOT_IGNORED( result );

    result = p_LEDManager->p_LEDPalette->command_process( p_command );
    EXIT_IF_KBDAPI_NOT_IGNORED( result );

    result = LEDLayers.command_process( p_command );
    EXIT_IF_KBDAPI_NOT_IGNORED( result );

_EXIT:
    return result;
}

kbdapi_event_result_t LEDManager::kbdif_led_layer_change_event_cb( void * p_instance, kbdapi_led_layer_id_t layer_id )
{
    LEDManager * p_LEDManager = ( LEDManager *)p_instance;

    p_LEDManager->led_layer_set( layer_id );

    return KBDAPI_EVENT_RESULT_CONSUMED;
}

kbdapi_event_result_t LEDManager::kbdif_led_effect_change_event_cb( void * p_instance, kbdapi_led_effect_action_t action )
{
    LEDManager * p_LEDManager = ( LEDManager *)p_instance;

    switch( action )
    {
        case KBDAPI_LED_EFFECT_ACTION_NONE:
            break;

        case KBDAPI_LED_EFFECT_ACTION_DISABLE:

            p_LEDManager->leds_disable();

            break;

        case KBDAPI_LED_EFFECT_ACTION_ENABLE:

            p_LEDManager->leds_enable();

            break;

        case KBDAPI_LED_EFFECT_ACTION_TOGGLE:

            p_LEDManager->leds_toggle();

            break;

        case KBDAPI_LED_EFFECT_ACTION_NEXT:

            p_LEDManager->led_effect_set_next();

            break;

        case KBDAPI_LED_EFFECT_ACTION_PREVIOUS:

            p_LEDManager->led_effect_set_previous();

            break;

        default:
            ASSERT_DYGMA( false, "Unhandled kbdapi led effect action detected" );
            break;
    }

    return KBDAPI_EVENT_RESULT_CONSUMED;
}

const kbdif_handlers_t LEDManager::kbdif_handlers =
{
    .key_event_cb = kbdif_key_event_cb,
    .command_event_cb = kbdif_command_event_cb,
    .led_layer_change_event_cb = kbdif_led_layer_change_event_cb,
    .led_effect_change_event_cb = kbdif_led_effect_change_event_cb,
};

/****************************************************/
/*             Keyscanner Communication             */
/****************************************************/

void LEDManager::comks_connected( Packet packet )
{
    p_LEDPalette->update_palette( packet );
    LEDLayers.update_map_backlight( packet );
    LEDLayers.update_map_underglow( packet );
    comks_update_brightness();  // Send BRIGHTNESS before MODE_LED
    led_effect_refresh();       // This sends MODE_LED - must be last
}

void LEDManager::comks_retry_layers( Packet packet )
{
    p_LEDPalette->update_palette( packet );
    LEDLayers.update_map_backlight( packet );
    LEDLayers.update_map_underglow( packet );
    comks_update_brightness();  // Send BRIGHTNESS before MODE_LED
    led_effect_refresh();       // This sends MODE_LED - must be last
}

void LEDManager::comks_update_brightness( void )
{
    Packet packet;
    packet.header.command = BRIGHTNESS;
    packet.header.size = 4;
    brightness_message_t * p_message = (brightness_message_t *)packet.data;

    if ( leds_enabled_flag == false )
    {
        p_message->backlight_brightness = 0;
        p_message->underglow_brightness = 0;
    }
    else if ( com_mode_wired_flag == true )
    {
        p_message->backlight_brightness = p_brightness_conf->wired_backlight;
        p_message->underglow_brightness = p_brightness_conf->wired_underglow;
    }
    else
    {
        p_message->backlight_brightness = p_brightness_conf->wireless_backlight;
        p_message->underglow_brightness = p_brightness_conf->wireless_underglow;
    }

    /* A brightness set for live mode only, never saved */
    if ( leds_enabled_flag == true && LEDLayers.live_is_active() == true && live_brightness >= 0 )
    {
        p_message->backlight_brightness = (uint8_t)live_brightness;
    }

    /* The brightness keys win over all of these, until the connection drops */
    if ( leds_enabled_flag == true && key_brightness >= 0 )
    {
        p_message->backlight_brightness = (uint8_t)key_brightness;
    }
    p_message->brightness_led_effect = brightness_led_effect;
    p_message->take_control = brightness_take_control;
    packet.header.device = UNKNOWN;
    Communications.sendPacket( packet );
}

void LEDManager::comks_sleep_send( void )
{
    Packet packet;

    packet.header.command = SLEEP;
    packet.header.device = UNKNOWN;
    packet.header.size = 0;

    Communications.sendPacket( packet );
}


result_t LEDManager::comks_init( void )
{
    Communications.callbacks.bind(CONNECTED,
                                  ([this](Packet packet) {
                                    comks_connected( packet );
                                    idleleds_connected_handle();
                                  }));

    Communications.callbacks.bind(RETRY_LAYERS,
                                  ([this](Packet packet) {
                                    comks_retry_layers( packet );
                                  }));

    return RESULT_OK;
}

/****************************************************/
/*             Command Event Processes              */
/****************************************************/

kbdapi_event_result_t LEDManager::command_led_process( const char * p_command )
{
    enum
    {
        MODE,
        BRIGHTNESS_WIRED,
        BRIGHTNESS_UG_WIRED,
        BRIGHTNESS_WIRELESS,
        BRIGHTNESS_UG_WIRELESS,
        FADE_EFFECT
    } subCommand;

    if ( LEDLayers.leds_count_get() == 0 ) return KBDAPI_EVENT_RESULT_IGNORED;

    if (::Focus.handleHelp(p_command, "led.mode\n"
                                    "led.brightness\n"
                                    "led.brightnessUG\n"
                                    "led.brightness.wireless\n"
                                    "led.brightnessUG.wireless\n"
                                    "led.fade\n"))
        return KBDAPI_EVENT_RESULT_IGNORED;

    if (strncmp(p_command, "led.", 4) != 0) return KBDAPI_EVENT_RESULT_IGNORED;
    if (strcmp(p_command + 4, "mode") == 0)
        subCommand = MODE;
    else if (strcmp(p_command + 4, "brightness") == 0)
        subCommand = BRIGHTNESS_WIRED;
    else if (strcmp(p_command + 4, "brightnessUG") == 0)
        subCommand = BRIGHTNESS_UG_WIRED;
    else if (strcmp(p_command + 4, "brightness.wireless") == 0)
        subCommand = BRIGHTNESS_WIRELESS;
    else if (strcmp(p_command + 4, "brightnessUG.wireless") == 0)
        subCommand = BRIGHTNESS_UG_WIRELESS;
    else if (strcmp(p_command + 4, "fade") == 0)
        subCommand = FADE_EFFECT;
    else
        return KBDAPI_EVENT_RESULT_IGNORED;

    switch (subCommand)
    {
        case BRIGHTNESS_WIRED:
        {
            if (::Focus.isEOL())
            {
                ::Focus.send( p_brightness_conf->wired_backlight );
            }
            else
            {
                uint8_t brightness;

                ::Focus.read(brightness);
                cfgmem_brightness_wired_backlight_save( brightness );

                update_brightness( LEDManager::BRIGHTNESS_LED_EFFECT_NONE, true );
            }
            break;
        }
        case BRIGHTNESS_UG_WIRED:
        {
            if (::Focus.isEOL())
            {
                ::Focus.send( p_brightness_conf->wired_underglow );
            }
            else
            {
                uint8_t brightness;

                ::Focus.read(brightness);
                cfgmem_brightness_wired_underglow_save( brightness );

                update_brightness( LEDManager::BRIGHTNESS_LED_EFFECT_NONE, true );
            }
            break;
        }
        case BRIGHTNESS_WIRELESS:
        {
            if (::Focus.isEOL())
            {
                ::Focus.send( p_brightness_conf->wireless_backlight );
            }
            else
            {
                uint8_t brightness;

                ::Focus.read(brightness);
                cfgmem_brightness_wireless_backlight_save( brightness );

                update_brightness( LEDManager::BRIGHTNESS_LED_EFFECT_NONE, true );
            }
            break;
        }
        case BRIGHTNESS_UG_WIRELESS:
        {
            if (::Focus.isEOL())
            {
                ::Focus.send( p_brightness_conf->wireless_underglow );
            }
            else
            {
                uint8_t brightness;

                ::Focus.read(brightness);
                cfgmem_brightness_wireless_underglow_save( brightness );

                update_brightness( LEDManager::BRIGHTNESS_LED_EFFECT_NONE, true );
            }
            break;
        }
        case FADE_EFFECT:
        {
            if (::Focus.isEOL())
            {
                uint8_t fade_effect_enable = LEDLayers.fade_effect_is_enabled();

                ::Focus.send( fade_effect_enable );
            }
            else
            {
                uint8_t fade_effect_enable;

                ::Focus.read(fade_effect_enable);

                cfgmem_fade_effect_config_save( fade_effect_enable );

                LEDLayers.fade_effect_setup( fade_effect_enable );
            }
        }
        case MODE:
        {
            char peek = ::Focus.peek();
            if (peek == '\n')
            {
                ::Focus.send( p_LEDEffect->type_get() );
            }
            else if (peek == 'n')
            {
                led_effect_set_next();
            }
            else if (peek == 'p')
            {
                led_effect_set_previous();
            }
            else
            {
                uint8_t mode_id;

                ::Focus.read(mode_id);
                led_effect_set( (LEDEffect::led_effect_type_t)mode_id );
            }
            break;
        }
    }

    return KBDAPI_EVENT_RESULT_CONSUMED;
}

/****************************************************/
/*                    Live LEDs                     */
/****************************************************/
/*
 * led.live.palette <id> <r> <g> <b> [<id> <r> <g> <b> ...]   set palette colors 0-15
 * led.live.keys <led> <id> [<led> <id> ...]                  point LEDs 0-55 at palette colors
 * led.live.map <id0> <id1> ... <id55>                        palette color of every LED, in LED order
 * led.live.off                                               back to the saved palette and colormap
 * led.live.brightness [0-255]                                backlight brightness while live, not saved;
 *                                                            no value: report the one in use
 * led.live.keep [0|1]                                        keep live mode after the serial port closes,
 *                                                            until it ends another way; no value: report it
 * led.live.stats                                             <commands> <updates sent> <packets queued> <live on>
 * led.live.pressed                                           <row> <col> of each key pressed since last asked
 *
 * The first live command copies the saved palette and the active layer's colormap into RAM, so
 * whatever it doesn't change keeps its color. Nothing is written to flash. While live, the layer
 * LED effect is the regular effect and the live colormap shows on every layer. Priority effects
 * (Bluetooth pairing, battery level) still show over it.
 *
 * Live mode ends with led.live.off, when the host goes away, when the program that started it over
 * USB closes the serial port (also when it is killed or crashes; led.live.keep 1 turns this off),
 * when the LED effect key is pressed, and when palette, colormap.map or led.mode is written (e.g.
 * by Bazecor), so a host program that crashed can't leave the keyboard stuck in it.
 *
 * Commands only change RAM. live_flush(), run from the main loop, sends the result once the
 * keyscanner has taken every packet queued before. The SPI tx FIFO drops packets when full, so
 * sending at the rate commands arrive would lose colors; this way updates that come too fast are
 * merged and the latest state always arrives.
 */
extern "C" uint16_t spiport_tx_pending( void );

/*
 * Reading one command line stops here, however the input keeps coming, so a stream without a
 * newline can't keep the keyboard from scanning keys. Set when a live command starts parsing.
 */
#define LIVE_LINE_TIME_MAX_MS   500
static uint32_t live_line_start_ms;

/*
 * peek() that waits up to 50 ms for more input. Input only moves into the receive FIFO when yield()
 * runs TinyUSB (USB serial: available() calls it when the FIFO is empty) or the Bluetooth event
 * handler (Bluetooth: available() doesn't), so a line longer than one packet is still arriving while
 * the command is parsed. Returns -1 (end of line) once the line has taken LIVE_LINE_TIME_MAX_MS.
 */
static int live_peek( Stream & serial )
{
    int c;
    uint32_t start;

    if( millis() - live_line_start_ms >= LIVE_LINE_TIME_MAX_MS )
    {
        return -1;
    }

    c = serial.peek();
    if( c >= 0 )
    {
        return c;
    }

    start = millis();
    while( millis() - start < 50 )
    {
        if( serial.available() > 0 )
        {
            return serial.peek();
        }
        yield();
    }
    return -1;
}

/*
 * Reads the next argument of a command line: an unsigned decimal number. Unlike Focus.read()
 * (Stream::parseInt, which skips newlines and returns 0 on timeout), it never reads past the end
 * of the line and waits at most 50 ms for input that isn't there. A trailing space or CR, a wrong
 * argument count or a missing newline therefore can't make a command loop or block the keyboard.
 * Returns false at the end of the line. With decimals > 0 it takes a decimal point and up to that
 * many digits after it, and returns the number times 10^decimals ("0.5" with 2 decimals: 50). A
 * token that is not a number from 0 to max is consumed and reported with *p_valid = false, and so is
 * one that input stopped in the middle of: "1.5" cut off after "1" must not count as 1.
 */
static bool_t arg_next( uint16_t * p_value, bool_t * p_valid, uint16_t max, uint8_t decimals = 0 )
{
    Stream & serial = kaleidoscope::Runtime.serialPort();
    uint32_t value = 0;
    bool_t valid = true;
    bool_t digits = false;
    bool_t point = false;
    uint8_t fraction = 0;
    int c;

    for( c = live_peek( serial ); c == ' ' || c == '\t' || c == '\r'; c = live_peek( serial ) )
    {
        serial.read();
    }
    if( c < 0 || c == '\n' )
    {
        return false;
    }

    for( c = live_peek( serial ); c >= 0 && c != ' ' && c != '\t' && c != '\r' && c != '\n'; c = live_peek( serial ) )
    {
        serial.read();
        if( c >= '0' && c <= '9' && value <= max && ( point == false || fraction < decimals ) )
        {
            value = value * 10 + ( c - '0' );
            digits = true;
            if( point == true )
            {
                fraction++;
            }
        }
        else if( c == '.' && point == false && decimals > 0 )
        {
            point = true;
        }
        else
        {
            valid = false;
        }
    }
    if( c < 0 )
    {
        valid = false;
    }
    for( ; fraction < decimals; fraction++ )
    {
        value *= 10;
    }

    *p_valid = ( valid == true && digits == true && value <= max ) ? true : false;
    *p_value = (uint16_t)value;
    return true;
}

/* An argument of a live command, 0-255 */
static bool_t live_arg_next( uint8_t * p_value, bool_t * p_valid )
{
    uint16_t value;

    if( arg_next( &value, p_valid, 255 ) == false )
    {
        return false;
    }
    *p_value = (uint8_t)value;
    return true;
}

void LEDManager::command_line_begin( void )
{
    live_line_start_ms = millis();
}

bool_t LEDManager::command_arg_next( uint16_t * p_value, bool_t * p_valid, uint16_t max )
{
    return arg_next( p_value, p_valid, max );
}

bool_t LEDManager::command_arg_next_hundredths( uint16_t * p_value, bool_t * p_valid, uint16_t max )
{
    return arg_next( p_value, p_valid, max, 2 );
}

void LEDManager::live_begin( void )
{
    if( LEDLayers.live_is_active() == true )
    {
        return;
    }

    p_LEDPalette->live_begin();
    LEDLayers.live_begin();

    /*
     * Show the layer effect. Kept as the regular effect, not a priority one, so Bluetooth pairing
     * and battery level can still take the LEDs and give them back.
     */
    p_live_saved_effect = p_LEDEffect;
    p_LEDEffect = &LEDLayers;

    /* Remember the way the commands came, for live_watch() */
    live_over_usb = ( &kaleidoscope::Runtime.serialPort() == (Stream *)&Serial ) ? true : false;

    /* Every layer shows the live colormap from now on. Also covers a restore that was still waiting. */
    live_dirty_restore = false;
    live_dirty_palette = true;
    live_dirty_all_layers = true;
}

void LEDManager::live_end( void )
{
    if( LEDLayers.live_is_active() == false )
    {
        return;
    }

    p_LEDPalette->live_end();
    LEDLayers.live_end();
    live_keep = false;
    live_keys_down = 0;
    live_keys_new = 0;

    /* Back to the saved brightness */
    if( live_brightness >= 0 )
    {
        live_brightness = -1;
        update_brightness( LEDManager::BRIGHTNESS_LED_EFFECT_NONE, true );
    }

    if( p_live_saved_effect != nullptr )
    {
        p_LEDEffect = p_live_saved_effect;
        p_live_saved_effect = nullptr;
    }

    live_dirty_palette = false;
    live_dirty_layer = false;
    live_dirty_all_layers = false;
    live_dirty_restore = true;
}

void LEDManager::live_watch( void )
{
    if( LEDLayers.live_is_active() == false )
    {
        return;
    }

    /* The host that drove live mode is gone (unplugged, asleep, Bluetooth dropped) */
    if( host_connected_now() == false )
    {
        live_end();
        return;
    }

    /*
     * The program that started live mode over USB closed the serial port. The host drops DTR when
     * the port's last handle closes, also when the program is killed or crashes.
     */
    if( live_over_usb == true && live_keep == false && tud_cdc_n_connected( 0 ) == false )
    {
        live_end();
    }
}

/*
 * While live mode is on, note the physical keys that went down since the last sample, straight from
 * the key matrix: before Superkeys, Qukeys or layers change what the key does, so the host can light
 * up the key that was pressed. Runs every loop round; key reports from the keyscanner wake the loop.
 */
void LEDManager::live_keys_sample( void )
{
    static_assert( KeyAddr::upper_limit <= 64, "live_keys_down and live_keys_new have a bit for each key" );
    uint64_t down = 0;

    if( LEDLayers.live_is_active() == false )
    {
        return;
    }

    for( auto key_addr : KeyAddr::all() )
    {
        if( kaleidoscope::Runtime.device().isKeyswitchPressed( key_addr ) )
        {
            down |= 1ULL << key_addr.toInt();
        }
    }

    live_keys_new |= down & ~live_keys_down;
    live_keys_down = down;
}

void LEDManager::live_flush( void )
{
    Packet packet{};

    if( live_dirty_palette == false && live_dirty_layer == false && live_dirty_all_layers == false && live_dirty_restore == false &&
        effect_dirty_restore == false )
    {
        return;
    }

    /* Wait until the keyscanner has taken everything queued before */
    if( spiport_tx_pending() != 0 )
    {
        return;
    }

    if( live_dirty_restore == true || effect_dirty_restore == true )
    {
        /*
         * After live mode, the saved effect still has to be shown. After an effect's RAM colors, the
         * effect that took over already was: only the layer effect, which draws with these colors,
         * needs to redraw. Another mode message could restart an animation, or repeat a one-shot
         * mode message (Bluetooth pairing's). A priority effect redraws the regular one when it ends.
         */
        bool_t refresh = ( live_dirty_restore == true || led_effect_get_active_type() == LEDLayers.type_get() ) ? true : false;

        live_dirty_restore = false;
        effect_dirty_restore = false;

        packet.header.device = UNKNOWN;
        p_LEDPalette->update_palette( packet );
        LEDLayers.send_all_layers();
        if( refresh == true && p_LEDEffect_prio == nullptr )
        {
            led_effect_refresh();
        }
        return;
    }

    if( live_dirty_palette == true )
    {
        packet.header.device = UNKNOWN;
        p_LEDPalette->update_palette( packet );
    }

    if( live_dirty_all_layers == true )
    {
        LEDLayers.send_all_layers();
    }
    else if( live_dirty_layer == true )
    {
        LEDLayers.send_layer( LEDLayers.active_layer_id_get() );
    }

    live_dirty_palette = false;
    live_dirty_layer = false;
    live_dirty_all_layers = false;
    live_frames++;

    /*
     * The keyscanner only redraws on MODE_LED: palette and colormap packets alone change nothing
     * on the keys (tried in ledlive7). Not over a priority effect (Bluetooth pairing, battery level):
     * its mode message would restart it every frame. It redraws the new colors when it ends.
     */
    if( p_LEDEffect_prio == nullptr )
    {
        led_effect_refresh();
    }
}

/*
 * Point the palette and the layers at an effect's RAM colors, nullptr for the saved ones. Only takes
 * effect on the keyscanner after effect_colors_send() or effect_colors_restore().
 */
void LEDManager::effect_colors_set( const LEDPalette::effect_colors_t * p_colors, const uint8_t * p_colormap )
{
    p_LEDPalette->effect_colors_set( p_colors );
    LEDLayers.effect_colormap_set( p_colormap );
}

void LEDManager::effect_colors_send( bool_t palette, bool_t all_layers )
{
    if( palette == true )
    {
        live_dirty_palette = true;
    }
    if( all_layers == true )
    {
        live_dirty_all_layers = true;
    }
    else
    {
        live_dirty_layer = true;
    }
}

void LEDManager::effect_colors_restore( void )
{
    effect_dirty_restore = true;
}

void LEDManager::effect_brightness_update( void )
{
    /*
     * While a priority effect shows, keep the flags it set (the battery level's, Bluetooth pairing's).
     * After it ended they still say it gives the brightness back, so send the normal ones then.
     */
    if( p_LEDEffect_prio != nullptr )
    {
        update_brightness( brightness_led_effect, brightness_take_control );
    }
    else
    {
        update_brightness( BRIGHTNESS_LED_EFFECT_NONE, true );
    }
}

kbdapi_event_result_t LEDManager::command_live_process( const char * p_command )
{
    const char * p_sub;
    uint8_t value;
    bool_t valid;

    if ( ::Focus.handleHelp( p_command, "led.live.palette\nled.live.keys\nled.live.map\nled.live.off\nled.live.brightness\nled.live.keep\nled.live.stats\nled.live.pressed" ) )
        return KBDAPI_EVENT_RESULT_IGNORED;

    /*
     * A write of the saved colors or the LED effect (e.g. from Bazecor) ends live mode first, so it shows.
     * led.mode next/previous is left to led_effect_set_next/previous, which only end live mode, like
     * the LED effect key.
     */
    if ( LEDLayers.live_is_active() == true && ::Focus.isEOL() == false &&
         ( strcmp( p_command, "palette" ) == 0 || strcmp( p_command, "colormap.map" ) == 0 ||
           ( strcmp( p_command, "led.mode" ) == 0 && ::Focus.peek() != 'n' && ::Focus.peek() != 'p' ) ) )
    {
        live_end();
        return KBDAPI_EVENT_RESULT_IGNORED;
    }

    if ( strncmp( p_command, "led.live.", 9 ) != 0 )
        return KBDAPI_EVENT_RESULT_IGNORED;

    p_sub = p_command + 9;

    if ( strcmp( p_sub, "off" ) == 0 )
    {
        live_end();
        return KBDAPI_EVENT_RESULT_CONSUMED;
    }

    if ( strcmp( p_sub, "pressed" ) == 0 )
    {
        /* Physical keys that went down since the last led.live.pressed, while live mode was on */
        live_keys_sample();
        for( auto key_addr : KeyAddr::all() )
        {
            if( live_keys_new & ( 1ULL << key_addr.toInt() ) )
            {
                ::Focus.send( (unsigned int)key_addr.row(), (unsigned int)key_addr.col() );
            }
        }
        live_keys_new = 0;
        return KBDAPI_EVENT_RESULT_CONSUMED;
    }

    if ( strcmp( p_sub, "stats" ) == 0 )
    {
        ::Focus.send( (unsigned long)live_updates, (unsigned long)live_frames, (unsigned int)spiport_tx_pending(),
                      (unsigned int)( LEDLayers.live_is_active() == true ? 1 : 0 ) );
        return KBDAPI_EVENT_RESULT_CONSUMED;
    }

    /*
     * Parse the whole line first and only enter live mode when it holds something valid. Groups with
     * a bad value and a trailing incomplete group are skipped.
     */
    live_line_start_ms = millis();

    if ( strcmp( p_sub, "brightness" ) == 0 )
    {
        if ( live_arg_next( &value, &valid ) == false )
        {
            uint8_t saved = ( com_mode_wired_flag == true ) ? p_brightness_conf->wired_backlight : p_brightness_conf->wireless_backlight;
            ::Focus.send( (unsigned int)( ( LEDLayers.live_is_active() == true && live_brightness >= 0 ) ? live_brightness : saved ) );
        }
        else if ( valid == true )
        {
            live_begin();
            live_brightness = value;
            update_brightness( LEDManager::BRIGHTNESS_LED_EFFECT_NONE, true );

            /* Count as activity, like the other live commands */
            if ( idleleds_state == IDLELEDS_STATE_OFF )
            {
                leds_enable();
            }
            idleleds_reset_timer();
        }
        while ( live_arg_next( &value, &valid ) == true )
        {
            /* Drop anything after the value */
        }
        return KBDAPI_EVENT_RESULT_CONSUMED;
    }

    if ( strcmp( p_sub, "keep" ) == 0 )
    {
        if ( live_arg_next( &value, &valid ) == false )
        {
            ::Focus.send( (unsigned int)( live_keep == true ? 1 : 0 ) );
        }
        else if ( valid == true && value <= 1 )
        {
            live_keep = ( value == 1 ) ? true : false;
        }
        while ( live_arg_next( &value, &valid ) == true )
        {
            /* Drop anything after the value */
        }
        return KBDAPI_EVENT_RESULT_CONSUMED;
    }
    if ( strcmp( p_sub, "palette" ) == 0 )
    {
        const uint8_t group_size = 1 + p_LEDPalette->color_size_get();
        uint8_t entries[ 16 ][ 5 ];
        uint8_t entry_cnt = 0;
        uint8_t group[ 5 ];
        uint8_t n = 0;
        bool_t group_valid = true;

        while ( live_arg_next( &value, &valid ) == true )
        {
            group[ n++ ] = value;
            group_valid = ( group_valid == true && valid == true ) ? true : false;
            if ( n == group_size )
            {
                if ( group_valid == true && group[0] < 16 && entry_cnt < 16 )
                {
                    memcpy( entries[ entry_cnt++ ], group, group_size );
                }
                n = 0;
                group_valid = true;
            }
        }
        if ( entry_cnt == 0 )
        {
            return KBDAPI_EVENT_RESULT_CONSUMED;
        }

        live_begin();
        for ( uint8_t i = 0; i < entry_cnt; i++ )
        {
            p_LEDPalette->live_color_set( entries[i][0], &entries[i][1] );
        }
        live_dirty_palette = true;
    }
    else if ( strcmp( p_sub, "keys" ) == 0 )
    {
        uint8_t pairs[ APP_LEDS_CNT ][ 2 ];
        uint8_t pair_cnt = 0;
        uint8_t pair[ 2 ];
        uint8_t n = 0;
        bool_t pair_valid = true;

        while ( live_arg_next( &value, &valid ) == true )
        {
            pair[ n++ ] = value;
            pair_valid = ( pair_valid == true && valid == true ) ? true : false;
            if ( n == 2 )
            {
                if ( pair_valid == true && pair[0] < APP_LEDS_CNT && pair[1] < 16 && pair_cnt < APP_LEDS_CNT )
                {
                    pairs[ pair_cnt ][0] = pair[0];
                    pairs[ pair_cnt ][1] = pair[1];
                    pair_cnt++;
                }
                n = 0;
                pair_valid = true;
            }
        }
        if ( pair_cnt == 0 )
        {
            return KBDAPI_EVENT_RESULT_CONSUMED;
        }

        live_begin();
        for ( uint8_t i = 0; i < pair_cnt; i++ )
        {
            LEDLayers.live_led_set( pairs[i][0], pairs[i][1] );
        }
        live_dirty_layer = true;
    }
    else if ( strcmp( p_sub, "map" ) == 0 )
    {
        uint8_t map[ APP_LEDS_CNT ];
        uint16_t led_cnt = 0;
        bool_t any_valid = false;

        while ( live_arg_next( &value, &valid ) == true )
        {
            if ( led_cnt < APP_LEDS_CNT )
            {
                /* 0xFF marks an LED to leave as it is */
                map[ led_cnt++ ] = ( valid == true && value < 16 ) ? value : 0xFF;
                any_valid = ( any_valid == true || ( valid == true && value < 16 ) ) ? true : false;
            }
        }
        if ( any_valid == false )
        {
            return KBDAPI_EVENT_RESULT_CONSUMED;
        }

        live_begin();
        for ( uint16_t led_id = 0; led_id < led_cnt; led_id++ )
        {
            if ( map[ led_id ] != 0xFF )
            {
                LEDLayers.live_led_set( led_id, map[ led_id ] );
            }
        }
        live_dirty_layer = true;
    }
    else
    {
        return KBDAPI_EVENT_RESULT_IGNORED;
    }

    live_updates++;

    /* Count as activity, like a key press: wake idle LEDs and restart their timeout */
    if ( idleleds_state == IDLELEDS_STATE_OFF )
    {
        leds_enable();
    }
    idleleds_reset_timer();

    return KBDAPI_EVENT_RESULT_CONSUMED;
}

kbdapi_event_result_t LEDManager::command_idleleds_process( const char * p_command )
{
    result_t result = RESULT_ERR;

    /*
        idleleds.time_limit         --> Set power off time for LEDs, when the n2 is in USB mode [seconds].
        idleleds.wireless           --> Set power off time for LEDs, when the n2 is in BLE mode [seconds].
        idleleds.true_sleep         --> Activate/Deactivate put to sleep the keyboard sides [bool].
        idleleds.true_sleep_time    --> Set the time to put sleep the keyboard sides [seconds].
     */

    if (::Focus.handleHelp(p_command, "idleleds.true_sleep\nidleleds.true_sleep_time\nidleleds.time_limit\nidleleds.wireless"))
    {
        return KBDAPI_EVENT_RESULT_IGNORED;
    }

    if (strncmp(p_command, "idleleds.", 9) != 0)
    {
        return KBDAPI_EVENT_RESULT_IGNORED;
    }

    if (strcmp(p_command + 9, "true_sleep") == 0)
    {
        if (::Focus.isEOL())
        {
            uint8_t enabled = ( p_idleleds_conf->true_sleep_enabled == true ) ? 1 : 0;
            ::Focus.send( enabled );
        }
        else
        {
            uint8_t enabled;
            bool_t true_sleep_enabled;
            ::Focus.read(enabled);

            true_sleep_enabled = ( enabled == 0 ) ? false : true;
            cfgmem_idleleds_true_sleep_enabled_save( true_sleep_enabled );
        }
    }

    if (strcmp(p_command + 9, "true_sleep_time") == 0)
    {
        if (::Focus.isEOL())
        {
            uint16_t true_sleep_time_sec = p_idleleds_conf->true_sleep_time_ms / 1000;   /* Convert from ms to seconds. */
            ::Focus.send( true_sleep_time_sec );
        }
        else
        {
            uint16_t true_sleep_time_sec;
            uint32_t true_sleep_time_ms;
            ::Focus.read(true_sleep_time_sec);

            true_sleep_time_ms = true_sleep_time_sec * 1000;  /* Convert from seconds to ms. */
            cfgmem_idleleds_true_sleep_time_ms_save( true_sleep_time_ms );
        }
    }

    if (strcmp(p_command + 9, "time_limit") == 0)
    {
        if (::Focus.isEOL())
        {
            uint16_t leds_off_wired_time_sec = p_idleleds_conf->leds_off_wired_time_ms / 1000;    /* Convert from ms to seconds. */
            ::Focus.send( leds_off_wired_time_sec );
        }
        else
        {
            uint16_t leds_off_wired_time_sec;
            uint32_t leds_off_wired_time_ms;
            ::Focus.read(leds_off_wired_time_sec);

            leds_off_wired_time_ms = leds_off_wired_time_sec * 1000;  /* Convert from seconds to ms. */
            cfgmem_idleleds_leds_off_wired_time_ms_save( leds_off_wired_time_ms );

            idleleds_state_refresh = true;
        }
    }

    if (strcmp(p_command + 9, "wireless") == 0)
    {
        if (::Focus.isEOL())
        {
            uint16_t leds_off_wireless_time_sec = p_idleleds_conf->leds_off_wireless_time_ms / 1000;    /* Convert from ms to seconds. */
            ::Focus.send( leds_off_wireless_time_sec );
        }
        else
        {
            uint16_t leds_off_wireless_time_sec;
            uint32_t leds_off_wireless_time_ms;
            ::Focus.read(leds_off_wireless_time_sec);

            leds_off_wireless_time_ms = leds_off_wireless_time_sec * 1000; /* Convert from seconds to ms. */
            cfgmem_idleleds_leds_off_wireless_time_ms_save( leds_off_wireless_time_ms );

            idleleds_state_refresh = true;
        }
        return KBDAPI_EVENT_RESULT_CONSUMED;
    }

    return KBDAPI_EVENT_RESULT_CONSUMED;

    UNUSED(result);
}

/****************************************************/
/*                    Idle Leds                     */
/****************************************************/

INLINE result_t LEDManager::idleleds_init( void )
{
    p_idleleds_conf = &p_ledmanager_conf->idleleds;

    /* Check if the config is cleared */
    if( (uint8_t)p_idleleds_conf->true_sleep_enabled == 0xFF )
    {
        cfgmem_idleleds_config_save( &idleleds_conf_default );
    }

    /* After startup, we are in OFF state, waiting for an external event */
    idleleds_state_set_off( false );

    return RESULT_OK;
}

INLINE void LEDManager::idleleds_reset( void )
{
    /* After reset, we set the OFF state. */
    idleleds_state_set_off( false );
}

INLINE void LEDManager::idleleds_reset_timer( void )
{
    timer_set_ms( &idleleds_timer, idleleds_timeout_ms );
}

INLINE void LEDManager::idleleds_connected_handle( void )
{
    /* Handle the new connection situation */
    if( idleleds_new_connection == true )
    {
        idleleds_new_connection = false;
        idleleds_reset_timer();
    }
}

INLINE void LEDManager::idleleds_state_set( idleleds_state_t state )
{
    idleleds_state = state;

    mcu_sleep_postpone();
}

void LEDManager::idleleds_state_set_on( void )
{
    idleleds_leds_off_enabled = false;
    idleleds_timeout_ms = 0;

    if( com_mode_wired_flag == true && p_idleleds_conf->leds_off_wired_time_ms != 0 )
    {
        idleleds_leds_off_enabled = true;
        idleleds_timeout_ms = p_idleleds_conf->leds_off_wired_time_ms;
    }
    else if( com_mode_wired_flag == false && p_idleleds_conf->leds_off_wireless_time_ms != 0 )
    {
        idleleds_leds_off_enabled = true;
        idleleds_timeout_ms = p_idleleds_conf->leds_off_wireless_time_ms;
    }

    /* Set the idle leds timeout and move to the ON state */
    timer_set_ms( &idleleds_timer, idleleds_timeout_ms );
    idleleds_state_set( IDLELEDS_STATE_ON );

    idleleds_state_refresh = false;
}

void LEDManager::idleleds_state_set_off( bool_t forced )
{
    idleleds_state_t state_off_type = ( forced == true ) ? IDLELEDS_STATE_OFF_FORCED : IDLELEDS_STATE_OFF;

    /* In wired mode, the true sleep is not set */
    idleleds_true_sleep_enabled = ( com_mode_wired_flag == false ) ? p_idleleds_conf->true_sleep_enabled : false;
    idleleds_timeout_ms = p_idleleds_conf->true_sleep_time_ms;

    /* Set the true sleep timeout and move to the OFF state */
    timer_set_ms( &idleleds_timer, idleleds_timeout_ms );
    idleleds_state_set( state_off_type );

    idleleds_state_refresh = false;
}

INLINE void LEDManager::idleleds_state_on( void )
{
    if( idleleds_state_refresh == true )
    {
        /* Refresh the ON state */
        idleleds_state_set_on();
        return;
    }
    else if( leds_enabled_flag == false )
    {
        /* The LEDs were disabled externally to this state machine - immediately move to the forced OFF state */
        idleleds_state_set_off( true );
        return;
    }
    else if( idleleds_leds_off_enabled == false || timer_check( &idleleds_timer ) == false )
    {
        return;
    }

    /* Disable the leds */
    leds_disable();

    /* Move to the OFF state */
    idleleds_state_set_off( false );
}

INLINE void LEDManager::idleleds_state_off( void )
{
    if( idleleds_state_refresh == true )
    {
        /* Refresh the OFF state */
        bool_t forced = ( idleleds_state == IDLELEDS_STATE_OFF_FORCED ) ? true : false;
        idleleds_state_set_off( forced );
        return;
    }
    else if( leds_enabled_flag == true )
    {
        /* Move to the ON state */
        idleleds_state_set_on();
        return;
    }
    else if( idleleds_true_sleep_enabled == false || timer_check( &idleleds_timer ) == false )
    {
        return;
    }

    /* Send the True Sleep command */
    comks_sleep_send();

    idleleds_state_set( IDLELEDS_STATE_TRUE_SLEEP );
}

INLINE void LEDManager::idleleds_state_true_sleep( void )
{
    if( leds_enabled_flag == false )
    {
        return;
    }

    /* Move to the ON state */
    idleleds_state_set_on();
}

INLINE void LEDManager::idleleds_machine( void )
{
    switch( idleleds_state )
    {

        case IDLELEDS_STATE_ON:

            idleleds_state_on();

            break;

        case IDLELEDS_STATE_OFF:
        case IDLELEDS_STATE_OFF_FORCED:

            idleleds_state_off();

            break;

        case IDLELEDS_STATE_TRUE_SLEEP:

            idleleds_state_true_sleep();

            break;

        default:

            ASSERT_DYGMA( false, "Unhandled Idle LEDs state" );

            break;
    }
}

/****************************************************/
/*               LED Brightness Leds                */
/****************************************************/

INLINE result_t LEDManager::brightness_init( void )
{
    p_brightness_conf = &p_ledmanager_conf->brightness;

    /* Check if the config is cleared */
    if( p_brightness_conf->is_valid != 0xFF )
    {
        cfgmem_brightness_config_save( &brightness_conf_default );
    }

    return RESULT_OK;
}

/****************************************************/
/*                     Machine                      */
/****************************************************/

INLINE void LEDManager::machine_state_set( led_manager_state_t state )
{
    machine_state = state;

    mcu_sleep_postpone();
}

INLINE void LEDManager::machine_state_idle( void )
{
    if( brightness_update_flag == true && timer_check( &brightness_update_timer ) == true )
    {
        brightness_update_flag = false;
        machine_state_set( LED_MANAGER_STATE_BRIGHTNESS_UPDATE );
    }
}

INLINE void LEDManager::machine_state_brightness_update( void )
{
    /* Update the brightness and return to the IDLE state */
    comks_update_brightness();
    machine_state_set( LED_MANAGER_STATE_IDLE );
}

INLINE void LEDManager::machine( void )
{
    switch( machine_state )
    {
        case LED_MANAGER_STATE_IDLE:

            machine_state_idle();

            break;

        case LED_MANAGER_STATE_BRIGHTNESS_UPDATE:

            machine_state_brightness_update();

            break;

        default:

            ASSERT_DYGMA( false, "Unhandled led_manager_state_t state" );

            break;
    }
}

void LEDManager::run( void )
{
    idleleds_machine();
    machine();
    live_watch();
    live_keys_sample();

    if( p_LEDEffect_shown != nullptr )
    {
        p_LEDEffect_shown->run();
    }

    key_brightness_watch();

    live_flush();
}

class LEDManager LEDManager;
