/* LEDPalette - Managing the LED colors in the form of a set of pre-defined color values
 *              assigned to a color id - Palette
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

#pragma once

#include "LEDTypes.h"
#include "kbd_core.h"
#include "Communications.h"

class LEDPalette
{
  public:
    /* Constructor */
    explicit LEDPalette( void ) {}

    virtual result_t init( void );

    /* Command processing (external configuration) */
    kbdapi_event_result_t command_process( const char * p_command );

    /* Updating the palette in the system  */
    void update_palette_piece( Packet &packet, uint8_t color_id, uint8_t color_cnt );
    void update_palette( Packet &packet );

    /* Live palette: kept in RAM only and sent instead of the saved palette while active */
    void live_begin( void );
    void live_end( void );
    void live_color_set( uint8_t color_id, const uint8_t * p_color );
    uint8_t color_size_get( void ) { return color_size; }

  protected:
    static constexpr uint8_t color_size_max = 4;          /* Maximum size of color currently supported */
    static constexpr uint8_t palette_color_cnt = 16;      /* The number of colors in the palette. Currently fixed to 16 due to the 4-bit color id nature */

    const void * p_color_palette = nullptr;

    result_t init( uint8_t color_size );

  public:

    /*
     * Effect palette: colors an LED effect keeps in RAM, sent instead of the saved palette while set
     * (live mode's palette still wins). Each color is color_size_get() bytes: red, green, blue, then
     * white if the device has it. nullptr: back to the saved palette.
     */
    typedef uint8_t effect_colors_t[ palette_color_cnt ][ color_size_max ];
    void effect_colors_set( const effect_colors_t * p_colors ) { p_effect_colors = p_colors; }

  private:

    uint8_t color_size = 0;
    bool_t live_active = false;
    uint8_t live_colors[ palette_color_cnt ][ color_size_max ];
    const effect_colors_t * p_effect_colors = nullptr;

    /* Command processing */
    void command_report_color( uint8_t color_id );
    void command_parse_color( uint8_t color_id );

    /* Memory processing */
    void memory_color_save( uint8_t color_id, uint8_t * p_color );
    void memory_color_load( uint8_t color_id, uint8_t * p_color );

    void cfgmem_color_save( const void * p_color_config, void * p_color );
};
