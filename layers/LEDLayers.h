/* LEDLayers - Module for controlling, navigating and communicating the LED layers
 * Copyright (C) 2025  DygmaLabs, S. L.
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

#pragma once

#include "kbd_core.h"
#include "keyboard_config.h"
#include "LEDDevice.h"
#include "LEDEffect.h"
#include "LEDPalette.h"
#include "LedModeSerializable-Layer.h"
#include "LedModeCommunication.h"

class LEDLayers : public LEDEffect,
                  public LedModeCommunication {

  public:
    #define COLORMAP_DICOLORS_CNT   ( ( ( APP_LEDS_CNT * APP_LAYERS_CNT ) + 1 ) >> 1 )   /* The +1 solves the situation of odd leds count and allocates the last byte correctly */

    typedef struct
    {
        uint8_t first : 4;
        uint8_t second : 4;
    } PACK colormap_dicolor_t;

    typedef struct
    {
        colormap_dicolor_t dicolors[ COLORMAP_DICOLORS_CNT ];
    } PACK colormap_config_t;

  public:
    typedef struct
    {
        const LEDDevice_list_t * p_LEDDevice_list;  /* List of LED controlled devices */
    } LEDLayers_config_t;

    typedef std::vector<uint8_t> LEDLayers_layer_colormap_t;

  public:
    LEDLayers() : LEDEffect( LED_EFFECT_TYPE_DEFAULT ){}

    LedModeSerializable_Layer &led_mode = ledModeSerializableLayer;

    result_t init( const LEDLayers_config_t & config );
    uint8_t layers_count_get( void );
    uint16_t leds_count_get( void );         /* Returns the sum of all LEDs over all LEDDevices */

    void fade_effect_setup( bool_t enable );
    bool_t fade_effect_is_enabled( void );

    LEDLayers_layer_colormap_t * layer_colormap_get( uint8_t layer_id );

    void update_map_backlight( Packet packet );
    void update_map_underglow( Packet packet );

    /* LED Layers activation */
    void active_layer_id_set( kbdapi_led_layer_id_t layer_id );
    void activate() final;

    /* Command processing (external configuration) */
    kbdapi_event_result_t command_process( const char * p_command );

    /*
     * Live colormap: kept in RAM only and shown on every layer instead of the saved colormap
     * while active. Set from the computer with the led.live.* commands.
     */
    void live_begin( void );
    void live_end( void );
    bool_t live_is_active( void ) { return live_active; }
    void live_led_set( uint16_t led_id, uint8_t color_id );
    uint8_t active_layer_id_get( void ) { return led_mode.layer; }
    void send_layer( uint8_t layer_id );
    void send_all_layers( void );

    /*
     * Effect colormap: palette color of every LED (APP_LEDS_CNT, in LED order), kept in RAM by an LED
     * effect and shown on every layer while set (live mode's colormap still wins). nullptr: back to
     * the saved colormap.
     */
    void effect_colormap_set( const uint8_t * p_colormap ) { p_effect_colormap = p_colormap; }

  private:
    const colormap_config_t * p_colormap_conf = nullptr;

    const LEDDevice_list_t * p_LEDDevice_list;

    LEDLayers_layer_colormap_t layer_colormap;      /* Colormap variable used for providing the layer colors outside of the module */
    bool_t live_active = false;
    uint8_t live_colormap[ APP_LEDS_CNT ];
    const uint8_t * p_effect_colormap = nullptr;

    LEDDevice * led_device_bl_get( Communications_protocol::Devices com_device );
    LEDDevice * led_device_ug_get( Communications_protocol::Devices com_device );

    uint8_t led_color_get( uint8_t layer_id, uint16_t layer_led_id );
    uint8_t led_color_saved_get( uint8_t layer_id, uint16_t layer_led_id );

    void cfgmem_dicolor_save( uint16_t dicolor_id, colormap_dicolor_t * p_dicolor );
};

extern class LEDLayers LEDLayers;
