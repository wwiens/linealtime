/*******************************************************************************
 * Size: 30 px
 * Bpp: 4
 * Opts: --bpp 4 --size 30 --no-compress --format lvgl --lv-include lvgl.h --font node_modules/@fontsource/inter/files/inter-latin-400-normal.woff -r 0x20,0x2B,0x2212 --lv-font-name font_inter_30 -o fonts/font_inter_30.c
 ******************************************************************************/

#ifdef LV_LVGL_H_INCLUDE_SIMPLE
#include "lvgl.h"
#else
#include "lvgl.h"
#endif

#ifndef FONT_INTER_30
#define FONT_INTER_30 1
#endif

#if FONT_INTER_30

/*-----------------
 *    BITMAPS
 *----------------*/

/*Store the image of the glyphs*/
static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {
    /* U+0020 " " */

    /* U+002B "+" */
    0x0, 0x0, 0x0, 0x28, 0x81, 0x0, 0x0, 0x0,
    0x0, 0x0, 0x5, 0xff, 0x20, 0x0, 0x0, 0x0,
    0x0, 0x0, 0x5f, 0xf2, 0x0, 0x0, 0x0, 0x0,
    0x0, 0x5, 0xff, 0x20, 0x0, 0x0, 0x0, 0x0,
    0x0, 0x5f, 0xf2, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x5, 0xff, 0x20, 0x0, 0x0, 0x6, 0x66, 0x66,
    0x9f, 0xf7, 0x66, 0x66, 0x62, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0x2f, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xf0, 0x0, 0x0, 0x5, 0xff,
    0x20, 0x0, 0x0, 0x0, 0x0, 0x0, 0x5f, 0xf2,
    0x0, 0x0, 0x0, 0x0, 0x0, 0x5, 0xff, 0x20,
    0x0, 0x0, 0x0, 0x0, 0x0, 0x5f, 0xf2, 0x0,
    0x0, 0x0, 0x0, 0x0, 0x5, 0xff, 0x20, 0x0,
    0x0, 0x0, 0x0, 0x0, 0x5f, 0xf2, 0x0, 0x0,
    0x0,

    /* U+2212 "−" */
    0xef, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfc, 0xef,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xfc, 0x89, 0x99,
    0x99, 0x99, 0x99, 0x99, 0x97
};


/*---------------------
 *  GLYPH DESCRIPTION
 *--------------------*/

static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {
    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id = 0 reserved */,
    {.bitmap_index = 0, .adv_w = 135, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 0, .adv_w = 318, .box_w = 15, .box_h = 15, .ofs_x = 2, .ofs_y = 2},
    {.bitmap_index = 113, .adv_w = 318, .box_w = 14, .box_h = 3, .ofs_x = 3, .ofs_y = 7}
};

/*---------------------
 *  CHARACTER MAPPING
 *--------------------*/

static const uint16_t unicode_list_0[] = {
    0x0, 0xb, 0x21f2
};

/*Collect the unicode lists and glyph_id offsets*/
static const lv_font_fmt_txt_cmap_t cmaps[] =
{
    {
        .range_start = 32, .range_length = 8691, .glyph_id_start = 1,
        .unicode_list = unicode_list_0, .glyph_id_ofs_list = NULL, .list_length = 3, .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY
    }
};



/*--------------------
 *  ALL CUSTOM DATA
 *--------------------*/

#if LVGL_VERSION_MAJOR == 8
/*Store all the custom data of the font*/
static  lv_font_fmt_txt_glyph_cache_t cache;
#endif

#if LVGL_VERSION_MAJOR >= 8
static const lv_font_fmt_txt_dsc_t font_dsc = {
#else
static lv_font_fmt_txt_dsc_t font_dsc = {
#endif
    .glyph_bitmap = glyph_bitmap,
    .glyph_dsc = glyph_dsc,
    .cmaps = cmaps,
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = 1,
    .bpp = 4,
    .kern_classes = 0,
    .bitmap_format = 0,
#if LVGL_VERSION_MAJOR == 8
    .cache = &cache
#endif
};



/*-----------------
 *  PUBLIC FONT
 *----------------*/

/*Initialize a public general font descriptor*/
#if LVGL_VERSION_MAJOR >= 8
const lv_font_t font_inter_30 = {
#else
lv_font_t font_inter_30 = {
#endif
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,    /*Function pointer to get glyph's data*/
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,    /*Function pointer to get glyph's bitmap*/
    .line_height = 17,          /*The maximum line height required by the font*/
    .base_line = 0,             /*Baseline measured from the bottom of the line*/
#if !(LVGL_VERSION_MAJOR == 6 && LVGL_VERSION_MINOR == 0)
    .subpx = LV_FONT_SUBPX_NONE,
#endif
#if LV_VERSION_CHECK(7, 4, 0) || LVGL_VERSION_MAJOR >= 8
    .underline_position = -5,
    .underline_thickness = 2,
#endif
    .dsc = &font_dsc,          /*The custom font data. Will be accessed by `get_glyph_bitmap/dsc` */
#if LV_VERSION_CHECK(8, 2, 0) || LVGL_VERSION_MAJOR >= 9
    .fallback = NULL,
#endif
    .user_data = NULL,
};



#endif /*#if FONT_INTER_30*/

