#pragma once

struct ImDrawList;
struct ImFont;

/* Interpreta um HTML e um CSS pequenos e desenha o resultado no HUD.
 * Subconjunto: div/span/button/h1/p, id, class, texto;
 * display flex/block/none, flex-direction, justify-content, align-items,
 * gap, flex, width/height em px ou %, margin, padding, background, color,
 * border, border-radius, font-size, font-weight, text-align, opacity,
 * position fixed, :hover, box-shadow. */

void HudHtml_Init( void );
ImFont *HudHtml_Font( void );

void HudHtml_Set( const char *html, const char *css );
void HudHtml_SetHover( const char *id );
void HudHtml_Layout( float view_w, float view_h, float scale );
void HudHtml_Paint( ImDrawList *draw );
const char *HudHtml_Pick( float x, float y );
