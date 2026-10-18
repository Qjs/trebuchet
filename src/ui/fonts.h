#ifndef TREB_UI_FONTS_H
#define TREB_UI_FONTS_H

/* TTF data embedded at build time from external/cimgui/imgui/misc/fonts (see cmake/TrebEmbed.cmake). */
#ifdef __cplusplus
extern "C" {
#endif

extern const unsigned char treb_font_roboto[];  /* Roboto Medium: body text */
extern const unsigned int treb_font_roboto_size;
extern const unsigned char treb_font_karla[];   /* Karla Regular: card titles */
extern const unsigned int treb_font_karla_size;
extern const unsigned char treb_font_cousine[]; /* Cousine Regular (monospace): numeric readouts */
extern const unsigned int treb_font_cousine_size;

#ifdef __cplusplus
}
#endif

#endif
