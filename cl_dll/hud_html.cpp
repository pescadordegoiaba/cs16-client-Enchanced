#include "hud.h"
#include "cl_util.h"
#include "hud_html.h"
#include "imgui.h"
#include "imgui_impl_opengl2.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
	MAX_NODES = 96,
	MAX_RULES = 80,
	MAX_DECLS = 18,
	MAX_PARTS = 4,
	MAX_CLS = 3,
	CSS_CAP = 12288,
	HTML_CAP = 16384
};

enum
{
	DISP_BLOCK = 0,
	DISP_FLEX = 1,
	DISP_NONE = 2
};

enum
{
	M_WIDTH = 1 << 0,
	M_HEIGHT = 1 << 1,
	M_MINH = 1 << 2,
	M_GAP = 1 << 3,
	M_PAD = 1 << 4,
	M_MAR = 1 << 5,
	M_RADIUS = 1 << 6,
	M_BORDER = 1 << 7,
	M_BG = 1 << 8,
	M_FG = 1 << 9,
	M_FONT = 1 << 10,
	M_TOP = 1 << 11,
	M_LEFT = 1 << 12,
	M_RIGHT = 1 << 13,
	M_BOTTOM = 1 << 14,
	M_OPACITY = 1 << 15,
	M_GROW = 1 << 16,
	M_SHADOW = 1 << 17
};

struct Decl
{
	char prop[24];
	char value[48];
};

struct Part
{
	char tag[16];
	char id[32];
	char classes[MAX_CLS][24];
	int nclass;
	int hover;
};

struct Rule
{
	Part part[MAX_PARTS];
	int nparts;
	int spec;
	Decl decl[MAX_DECLS];
	int ndecl;
};

struct Style
{
	unsigned mask;
	int display;
	int flex_dir;
	int justify;
	int align;
	int grow;
	int bold;
	int text_align;
	int position;
	int shadow;
	int width_pct;
	int height_pct;
	float width, height, min_h, gap;
	float pad[4], mar[4];
	float radius, border_w, font_size, opacity;
	float top, left, right, bottom;
	unsigned bg, fg, border_c;
};

struct Node
{
	char tag[16];
	char id[32];
	char cls[80];
	char text[128];
	int parent;
	int first;
	int next;
	int hovered;
	int hidden;
	Style style;
	float x, y, w, h;
};

struct Doc
{
	Node node[MAX_NODES];
	int count;
	Rule rule[MAX_RULES];
	int nrules;
	char css[CSS_CAP];
	float view_w, view_h, scale;
	ImFont *font;
};

static Doc g_doc;
static ImFont *g_font = NULL;
static ImFontAtlas *g_atlas = NULL;

static void ZeroStyle( Style &s )
{
	memset( &s, 0, sizeof( s ) );
	s.display = DISP_BLOCK;
	s.font_size = 16.f;
	s.opacity = 1.f;
	s.fg = IM_COL32( 232, 228, 220, 255 );
	s.width = -1.f;
	s.height = -1.f;
}

ImFont *HudHtml_Font( void )
{
	return g_font ? g_font : ImGui::GetFont();
}

void HudHtml_Init( void )
{
	ImGuiIO &io = ImGui::GetIO();
	if( io.Fonts->Locked )
		return;
	if( g_atlas == io.Fonts && g_font )
		return;

	g_atlas = io.Fonts;
	g_font = NULL;
	if( io.Fonts->Fonts.Size == 0 )
		io.Fonts->AddFontDefault();

	const char *paths[] = {
		"/usr/share/fonts/TTF/DejaVuSans.ttf",
		"/usr/share/fonts/noto/NotoSans-Regular.ttf",
		NULL
	};
	for( int i = 0; paths[i]; ++i )
	{
		FILE *fp = fopen( paths[i], "rb" );
		if( !fp )
			continue;
		fclose( fp );
		g_font = io.Fonts->AddFontFromFileTTF( paths[i], 18.0f, NULL, io.Fonts->GetGlyphRangesDefault() );
		if( g_font )
			break;
	}
	if( !g_font && io.Fonts->Fonts.Size > 0 )
		g_font = io.Fonts->Fonts[0];
	if( io.Fonts->TexIsBuilt )
	{
		io.Fonts->TexIsBuilt = false;
		ImGui_ImplOpenGL2_DestroyDeviceObjects();
	}
}

static const char *Skip( const char *s )
{
	while( *s == ' ' || *s == '\t' || *s == '\n' || *s == '\r' )
		++s;
	return s;
}

static int HasClass( const Node &n, const char *c )
{
	const char *p = n.cls;
	int len = (int)strlen( c );
	while( *p )
	{
		while( *p == ' ' ) ++p;
		if( !strncmp( p, c, len ) && ( p[len] == 0 || p[len] == ' ' ) )
			return 1;
		while( *p && *p != ' ' ) ++p;
	}
	return 0;
}

static int MatchPart( const Node &n, const Part &p )
{
	if( p.tag[0] && strcmp( n.tag, p.tag ) )
		return 0;
	if( p.id[0] && strcmp( n.id, p.id ) )
		return 0;
	for( int i = 0; i < p.nclass; ++i )
		if( !HasClass( n, p.classes[i] ) )
			return 0;
	if( p.hover && !n.hovered )
		return 0;
	return 1;
}

static int MatchRule( const Doc &d, int node, const Rule &r )
{
	if( r.nparts <= 0 )
		return 0;
	if( !MatchPart( d.node[node], r.part[r.nparts - 1] ) )
		return 0;
	int anc = d.node[node].parent;
	for( int p = r.nparts - 2; p >= 0; --p )
	{
		int found = 0;
		while( anc >= 0 )
		{
			if( MatchPart( d.node[anc], r.part[p] ) )
			{
				found = 1;
				anc = d.node[anc].parent;
				break;
			}
			anc = d.node[anc].parent;
		}
		if( !found )
			return 0;
	}
	return 1;
}

static int Hex( char c )
{
	if( c >= '0' && c <= '9' ) return c - '0';
	if( c >= 'a' && c <= 'f' ) return c - 'a' + 10;
	if( c >= 'A' && c <= 'F' ) return c - 'A' + 10;
	return -1;
}

static unsigned ParseColor( const char *s, unsigned fb )
{
	s = Skip( s );
	if( !strncmp( s, "transparent", 11 ) )
		return IM_COL32( 0, 0, 0, 0 );
	if( s[0] == '#' )
	{
		const char *h = s + 1;
		int n = 0;
		while( Hex( h[n] ) >= 0 ) ++n;
		int r = 0, g = 0, b = 0, a = 255;
		if( n == 3 || n == 4 )
		{
			r = Hex( h[0] ) * 17;
			g = Hex( h[1] ) * 17;
			b = Hex( h[2] ) * 17;
			if( n == 4 ) a = Hex( h[3] ) * 17;
		}
		else if( n == 6 || n == 8 )
		{
			r = Hex( h[0] ) * 16 + Hex( h[1] );
			g = Hex( h[2] ) * 16 + Hex( h[3] );
			b = Hex( h[4] ) * 16 + Hex( h[5] );
			if( n == 8 ) a = Hex( h[6] ) * 16 + Hex( h[7] );
		}
		else
			return fb;
		return IM_COL32( r, g, b, a );
	}
	if( !strncmp( s, "rgb", 3 ) )
	{
		const char *p = strchr( s, '(' );
		if( !p ) return fb;
		float r = 0, g = 0, b = 0, a = 1.f;
		sscanf( p + 1, "%f , %f , %f , %f", &r, &g, &b, &a );
		if( a > 1.f ) a = 1.f;
		if( a < 0.f ) a = 0.f;
		return IM_COL32( (int)r, (int)g, (int)b, (int)( a * 255.f ) );
	}
	return fb;
}

static float Px( const char *s, float scale, int *pct )
{
	s = Skip( s );
	float v = (float)atof( s );
	if( pct ) *pct = 0;
	if( strchr( s, '%' ) )
	{
		if( pct ) *pct = 1;
		return v / 100.f;
	}
	return v * scale;
}

static void FourSides( const char *s, float scale, float out[4] )
{
	float v[4];
	int n = 0;
	const char *p = s;
	while( *p && n < 4 )
	{
		p = Skip( p );
		if( !*p )
			break;
		v[n++] = (float)atof( p ) * scale;
		while( *p && *p != ' ' && *p != '	' )
			++p;
	}
	if( n <= 0 )
		out[0] = out[1] = out[2] = out[3] = 0.f;
	else if( n == 1 )
		out[0] = out[1] = out[2] = out[3] = v[0];
	else if( n == 2 )
	{
		out[0] = out[2] = v[0];
		out[1] = out[3] = v[1];
	}
	else if( n == 3 )
	{
		out[0] = v[0];
		out[1] = out[3] = v[1];
		out[2] = v[2];
	}
	else
	{
		out[0] = v[0];
		out[1] = v[1];
		out[2] = v[2];
		out[3] = v[3];
	}
}

static void ApplyDecl( Style &s, const char *prop, const char *val, float scale )
{
	if( !strcmp( prop, "display" ) )
	{
		if( !strcmp( val, "flex" ) ) s.display = DISP_FLEX;
		else if( !strcmp( val, "none" ) ) s.display = DISP_NONE;
		else s.display = DISP_BLOCK;
	}
	else if( !strcmp( prop, "flex-direction" ) )
		s.flex_dir = !strcmp( val, "column" ) ? 1 : 0;
	else if( !strcmp( prop, "justify-content" ) )
	{
		if( !strcmp( val, "center" ) ) s.justify = 1;
		else if( !strcmp( val, "flex-end" ) ) s.justify = 2;
		else if( !strcmp( val, "space-between" ) ) s.justify = 3;
		else s.justify = 0;
	}
	else if( !strcmp( prop, "align-items" ) )
	{
		if( !strcmp( val, "center" ) ) s.align = 1;
		else if( !strcmp( val, "flex-end" ) ) s.align = 2;
		else if( !strcmp( val, "stretch" ) ) s.align = 3;
		else s.align = 0;
	}
	else if( !strcmp( prop, "flex" ) )
	{
		s.grow = atoi( val ) > 0 ? 1 : 0;
		s.mask |= M_GROW;
	}
	else if( !strcmp( prop, "gap" ) )
	{
		s.gap = Px( val, scale, NULL );
		s.mask |= M_GAP;
	}
	else if( !strcmp( prop, "width" ) )
	{
		int pct = 0;
		float v = Px( val, scale, &pct );
		s.width = v;
		s.width_pct = pct;
		s.mask |= M_WIDTH;
	}
	else if( !strcmp( prop, "height" ) )
	{
		int pct = 0;
		float v = Px( val, scale, &pct );
		s.height = v;
		s.height_pct = pct;
		s.mask |= M_HEIGHT;
	}
	else if( !strcmp( prop, "min-height" ) )
	{
		s.min_h = Px( val, scale, NULL );
		s.mask |= M_MINH;
	}
	else if( !strcmp( prop, "padding" ) )
	{
		FourSides( val, scale, s.pad );
		s.mask |= M_PAD;
	}
	else if( !strcmp( prop, "margin" ) )
	{
		FourSides( val, scale, s.mar );
		s.mask |= M_MAR;
	}
	else if( !strcmp( prop, "border-radius" ) )
	{
		s.radius = Px( val, scale, NULL );
		s.mask |= M_RADIUS;
	}
	else if( !strcmp( prop, "border" ) )
	{
		s.border_w = Px( val, scale, NULL );
		const char *hash = strchr( val, '#' );
		const char *rgb = strstr( val, "rgb" );
		if( hash ) s.border_c = ParseColor( hash, s.border_c );
		else if( rgb ) s.border_c = ParseColor( rgb, s.border_c );
		s.mask |= M_BORDER;
	}
	else if( !strcmp( prop, "background" ) || !strcmp( prop, "background-color" ) )
	{
		s.bg = ParseColor( val, s.bg );
		s.mask |= M_BG;
	}
	else if( !strcmp( prop, "color" ) )
	{
		s.fg = ParseColor( val, s.fg );
		s.mask |= M_FG;
	}
	else if( !strcmp( prop, "font-size" ) )
	{
		s.font_size = Px( val, scale, NULL );
		s.mask |= M_FONT;
	}
	else if( !strcmp( prop, "font-weight" ) )
		s.bold = ( !strcmp( val, "bold" ) || atoi( val ) >= 600 ) ? 1 : 0;
	else if( !strcmp( prop, "text-align" ) )
	{
		if( !strcmp( val, "center" ) ) s.text_align = 1;
		else if( !strcmp( val, "right" ) ) s.text_align = 2;
		else s.text_align = 0;
	}
	else if( !strcmp( prop, "position" ) )
		s.position = !strcmp( val, "fixed" ) ? 1 : 0;
	else if( !strcmp( prop, "top" ) )
	{
		s.top = Px( val, scale, NULL );
		s.mask |= M_TOP;
	}
	else if( !strcmp( prop, "left" ) )
	{
		s.left = Px( val, scale, NULL );
		s.mask |= M_LEFT;
	}
	else if( !strcmp( prop, "right" ) )
	{
		s.right = Px( val, scale, NULL );
		s.mask |= M_RIGHT;
	}
	else if( !strcmp( prop, "bottom" ) )
	{
		s.bottom = Px( val, scale, NULL );
		s.mask |= M_BOTTOM;
	}
	else if( !strcmp( prop, "opacity" ) )
	{
		s.opacity = (float)atof( val );
		s.mask |= M_OPACITY;
	}
	else if( !strcmp( prop, "box-shadow" ) )
	{
		s.shadow = strcmp( val, "none" ) ? 1 : 0;
		s.mask |= M_SHADOW;
	}
}

static void Cascade( Doc &d, int idx, const Style &parent )
{
	Style s;
	ZeroStyle( s );
	s.fg = parent.fg;
	s.font_size = parent.font_size;
	s.opacity = parent.opacity;
	int best[MAX_DECLS * 4];
	int order[MAX_DECLS * 4];
	char props[MAX_DECLS * 4][24];
	char vals[MAX_DECLS * 4][48];
	int n = 0;
	for( int r = 0; r < d.nrules; ++r )
	{
		if( !MatchRule( d, idx, d.rule[r] ) )
			continue;
		for( int k = 0; k < d.rule[r].ndecl; ++k )
		{
			const char *prop = d.rule[r].decl[k].prop;
			int slot = -1;
			for( int i = 0; i < n; ++i )
				if( !strcmp( props[i], prop ) )
					slot = i;
			if( slot < 0 )
			{
				if( n >= MAX_DECLS * 4 ) continue;
				slot = n++;
				snprintf( props[slot], sizeof( props[slot] ), "%s", prop );
				best[slot] = -1;
				order[slot] = -1;
			}
			if( d.rule[r].spec > best[slot] || ( d.rule[r].spec == best[slot] && r >= order[slot] ) )
			{
				best[slot] = d.rule[r].spec;
				order[slot] = r;
				snprintf( vals[slot], sizeof( vals[slot] ), "%s", d.rule[r].decl[k].value );
			}
		}
	}
	for( int i = 0; i < n; ++i )
		ApplyDecl( s, props[i], vals[i], d.scale );
	if( s.opacity > 1.f ) s.opacity = 1.f;
	if( s.opacity < 0.f ) s.opacity = 0.f;
	d.node[idx].style = s;
	d.node[idx].hidden = s.display == DISP_NONE;
	for( int c = d.node[idx].first; c >= 0; c = d.node[c].next )
		Cascade( d, c, s );
}

static unsigned MulAlpha( unsigned col, float a )
{
	int r = ( col >> IM_COL32_R_SHIFT ) & 0xFF;
	int g = ( col >> IM_COL32_G_SHIFT ) & 0xFF;
	int b = ( col >> IM_COL32_B_SHIFT ) & 0xFF;
	int al = ( col >> IM_COL32_A_SHIFT ) & 0xFF;
	al = (int)( al * a );
	if( al < 0 ) al = 0;
	if( al > 255 ) al = 255;
	return IM_COL32( r, g, b, al );
}

static float TextW( const Doc &d, const char *t, float size )
{
	ImFont *f = d.font ? d.font : ImGui::GetFont();
	if( !f || !t || !t[0] ) return 0.f;
	ImVec2 v = f->CalcTextSizeA( size, FLT_MAX, 0.f, t );
	return v.x;
}

static float TextH( float size )
{
	return size * 1.25f;
}

static int CountFlow( const Doc &d, int idx )
{
	int n = 0;
	for( int c = d.node[idx].first; c >= 0; c = d.node[c].next )
		if( !d.node[c].hidden && d.node[c].style.position != 1 )
			++n;
	return n;
}

static void Measure( Doc &d, int idx, float avail, int stretch );

static void MeasureFlex( Doc &d, int idx, float inner_w )
{
	Node &n = d.node[idx];
	int col = n.style.flex_dir == 1;
	float gap = n.style.gap;
	float cross = 0.f;
	float used = 0.f;
	int grows = 0;
	int seen = 0;
	for( int c = n.first; c >= 0; c = d.node[c].next )
	{
		if( d.node[c].hidden || d.node[c].style.position == 1 )
			continue;
		++seen;
		if( !col && d.node[c].style.grow && !( d.node[c].style.mask & M_WIDTH ) )
		{
			++grows;
			continue;
		}
		Measure( d, c, inner_w, col ? 1 : 0 );
		if( col )
		{
			if( d.node[c].w > cross ) cross = d.node[c].w;
			used += d.node[c].h + d.node[c].style.mar[0] + d.node[c].style.mar[2];
		}
		else
		{
			if( d.node[c].h > cross ) cross = d.node[c].h;
			used += d.node[c].w + d.node[c].style.mar[1] + d.node[c].style.mar[3];
		}
	}
	if( seen > 1 )
		used += gap * (float)( seen - 1 );
	float extra = inner_w - used;
	if( extra < 0.f ) extra = 0.f;
	if( !col && grows > 0 )
	{
		float each = extra / (float)grows;
		for( int c = n.first; c >= 0; c = d.node[c].next )
		{
			if( d.node[c].hidden || d.node[c].style.position == 1 || !d.node[c].style.grow )
				continue;
			if( d.node[c].style.mask & M_WIDTH )
				continue;
			float box = each - d.node[c].style.mar[1] - d.node[c].style.mar[3];
			if( box < 1.f ) box = 1.f;
			d.node[c].style.mask |= M_WIDTH;
			d.node[c].style.width_pct = 0;
			d.node[c].style.width = box;
			Measure( d, c, box, 1 );
			if( d.node[c].h > cross ) cross = d.node[c].h;
		}
	}
	if( n.style.align == 3 && !col )
	{
		for( int c = n.first; c >= 0; c = d.node[c].next )
			if( !d.node[c].hidden && d.node[c].style.position != 1 && d.node[c].h < cross )
				d.node[c].h = cross;
	}
	float main = used;
	if( !col && ( grows > 0 || ( n.style.mask & M_WIDTH ) ) )
		main = inner_w;
	float pad_x = n.style.pad[1] + n.style.pad[3] + n.style.border_w * 2.f;
	float pad_y = n.style.pad[0] + n.style.pad[2] + n.style.border_w * 2.f;
	if( !( n.style.mask & M_WIDTH ) )
		n.w = ( col ? cross : main ) + pad_x;
	n.h = ( col ? main : cross ) + pad_y;
	if( ( n.style.mask & M_HEIGHT ) && !n.style.height_pct )
		n.h = n.style.height;
	if( ( n.style.mask & M_MINH ) && n.h < n.style.min_h )
		n.h = n.style.min_h;
}

static void Measure( Doc &d, int idx, float avail, int stretch )
{
	Node &n = d.node[idx];
	if( n.hidden )
	{
		n.w = n.h = 0.f;
		return;
	}
	Style &s = n.style;
	float bw = s.border_w;
	if( s.position == 1 )
	{
		float w = 0.f;
		if( ( s.mask & M_WIDTH ) && s.width_pct ) w = d.view_w * s.width;
		else if( s.mask & M_WIDTH ) w = s.width;
		else if( ( s.mask & M_LEFT ) && ( s.mask & M_RIGHT ) ) w = d.view_w - s.left - s.right;
		else w = avail;
		n.w = w;
		float inner = w - s.pad[1] - s.pad[3] - bw * 2.f;
		if( inner < 0.f ) inner = 0.f;
		if( n.first < 0 )
		{
			float h = 0.f;
			if( ( s.mask & M_HEIGHT ) && s.height_pct ) h = d.view_h * s.height;
			else if( s.mask & M_HEIGHT ) h = s.height;
			else if( ( s.mask & M_TOP ) && ( s.mask & M_BOTTOM ) ) h = d.view_h - s.top - s.bottom;
			else h = TextH( s.font_size ) + s.pad[0] + s.pad[2] + bw * 2.f;
			n.h = h;
		}
		else if( s.display == DISP_FLEX )
		{
			float keep = n.w;
			MeasureFlex( d, idx, inner );
			n.w = keep;
			if( ( s.mask & M_HEIGHT ) && !s.height_pct )
				n.h = s.height;
			else if( ( s.mask & M_HEIGHT ) && s.height_pct )
				n.h = d.view_h * s.height;
		}
		else
		{
			float y = 0.f;
			int seen = 0;
			for( int c = n.first; c >= 0; c = d.node[c].next )
			{
				if( d.node[c].hidden || d.node[c].style.position == 1 ) continue;
				Measure( d, c, inner, 1 );
				if( seen ) y += s.gap;
				y += d.node[c].style.mar[0] + d.node[c].h + d.node[c].style.mar[2];
				++seen;
			}
			n.h = y + s.pad[0] + s.pad[2] + bw * 2.f;
			if( ( s.mask & M_HEIGHT ) && !s.height_pct )
				n.h = s.height;
			else if( ( s.mask & M_HEIGHT ) && s.height_pct )
				n.h = d.view_h * s.height;
		}
		for( int c = n.first; c >= 0; c = d.node[c].next )
			if( d.node[c].style.position == 1 && !d.node[c].hidden )
				Measure( d, c, d.view_w, 1 );
		return;
	}

	float w;
	if( ( s.mask & M_WIDTH ) && s.width_pct ) w = avail * s.width;
	else if( s.mask & M_WIDTH ) w = s.width;
	else if( stretch ) w = avail;
	else w = 0.f;
	n.w = w;
	float inner = w - s.pad[1] - s.pad[3] - bw * 2.f;
	if( inner < 0.f ) inner = 0.f;

	if( n.first < 0 )
	{
		float tw = TextW( d, n.text, s.font_size );
		float th = n.text[0] ? TextH( s.font_size ) : 0.f;
		if( n.text[0] && !( s.mask & M_WIDTH ) )
			n.w = tw + s.pad[1] + s.pad[3] + bw * 2.f;
		n.h = th + s.pad[0] + s.pad[2] + bw * 2.f;
		if( ( s.mask & M_HEIGHT ) && !s.height_pct )
			n.h = s.height;
		if( ( s.mask & M_MINH ) && n.h < s.min_h )
			n.h = s.min_h;
		return;
	}

	if( s.display == DISP_FLEX )
		MeasureFlex( d, idx, inner );
	else
	{
		float y = 0.f;
		int seen = 0;
		for( int c = n.first; c >= 0; c = d.node[c].next )
		{
			if( d.node[c].hidden || d.node[c].style.position == 1 ) continue;
			Measure( d, c, inner, 1 );
			if( seen ) y += s.gap;
			y += d.node[c].style.mar[0] + d.node[c].h + d.node[c].style.mar[2];
			++seen;
		}
		n.h = y + s.pad[0] + s.pad[2] + bw * 2.f;
		if( ( s.mask & M_HEIGHT ) && !s.height_pct )
			n.h = s.height;
		if( ( s.mask & M_MINH ) && n.h < s.min_h )
			n.h = s.min_h;
	}
	for( int c = n.first; c >= 0; c = d.node[c].next )
		if( d.node[c].style.position == 1 && !d.node[c].hidden )
			Measure( d, c, d.view_w, 1 );
}

static void Place( Doc &d, int idx, float x, float y )
{
	Node &n = d.node[idx];
	if( n.hidden )
		return;
	if( n.style.position == 1 )
	{
		n.x = ( n.style.mask & M_LEFT ) ? n.style.left : x;
		n.y = ( n.style.mask & M_TOP ) ? n.style.top : y;
	}
	else
	{
		n.x = x;
		n.y = y;
	}
	float bw = n.style.border_w;
	float cx = n.x + bw + n.style.pad[3];
	float cy = n.y + bw + n.style.pad[0];
	float inner_w = n.w - n.style.pad[1] - n.style.pad[3] - bw * 2.f;
	float inner_h = n.h - n.style.pad[0] - n.style.pad[2] - bw * 2.f;
	if( inner_w < 0.f ) inner_w = 0.f;
	if( inner_h < 0.f ) inner_h = 0.f;

	if( n.style.display == DISP_FLEX && n.style.flex_dir == 0 )
	{
		float used = 0.f;
		int seen = 0;
		int flow = 0;
		for( int c = n.first; c >= 0; c = d.node[c].next )
		{
			if( d.node[c].hidden || d.node[c].style.position == 1 ) continue;
			used += d.node[c].w + d.node[c].style.mar[1] + d.node[c].style.mar[3];
			if( seen ) used += n.style.gap;
			++seen;
			++flow;
		}
		float slack = inner_w - used;
		if( slack < 0.f ) slack = 0.f;
		float cursor = cx;
		float between = 0.f;
		if( n.style.justify == 1 ) cursor += slack * 0.5f;
		else if( n.style.justify == 2 ) cursor += slack;
		else if( n.style.justify == 3 && flow > 1 ) between = slack / (float)( flow - 1 );
		seen = 0;
		for( int c = n.first; c >= 0; c = d.node[c].next )
		{
			if( d.node[c].style.position == 1 && !d.node[c].hidden )
			{
				Place( d, c, 0, 0 );
				continue;
			}
			if( d.node[c].hidden ) continue;
			if( seen ) cursor += n.style.gap + between;
			cursor += d.node[c].style.mar[3];
			float cy2 = cy + d.node[c].style.mar[0];
			if( n.style.align == 1 )
				cy2 = cy + ( inner_h - d.node[c].h ) * 0.5f;
			else if( n.style.align == 2 )
				cy2 = cy + inner_h - d.node[c].h;
			Place( d, c, cursor, cy2 );
			cursor += d.node[c].w + d.node[c].style.mar[1];
			++seen;
		}
	}
	else
	{
		float cursor = cy;
		int seen = 0;
		for( int c = n.first; c >= 0; c = d.node[c].next )
		{
			if( d.node[c].style.position == 1 && !d.node[c].hidden )
			{
				Place( d, c, 0, 0 );
				continue;
			}
			if( d.node[c].hidden ) continue;
			if( seen ) cursor += n.style.gap;
			cursor += d.node[c].style.mar[0];
			float cx2 = cx + d.node[c].style.mar[3];
			if( n.style.display == DISP_FLEX && n.style.flex_dir == 1 )
			{
				if( n.style.align == 1 )
					cx2 = cx + ( inner_w - d.node[c].w ) * 0.5f;
				else if( n.style.align == 2 )
					cx2 = cx + inner_w - d.node[c].w;
			}
			Place( d, c, cx2, cursor );
			cursor += d.node[c].h + d.node[c].style.mar[2];
			++seen;
		}
	}
}

static void PaintNode( const Doc &d, ImDrawList *dl, int idx, float alpha )
{
	const Node &n = d.node[idx];
	if( n.hidden )
		return;
	float a = alpha * n.style.opacity;
	if( ( n.style.mask & M_SHADOW ) && n.style.shadow && n.w > 1.f )
	{
		dl->AddRectFilled( ImVec2( n.x - 6.f, n.y + 10.f ), ImVec2( n.x + n.w + 10.f, n.y + n.h + 18.f ),
			MulAlpha( IM_COL32( 0, 0, 0, 70 ), a ), n.style.radius + 8.f );
		dl->AddRectFilled( ImVec2( n.x - 2.f, n.y + 4.f ), ImVec2( n.x + n.w + 4.f, n.y + n.h + 8.f ),
			MulAlpha( IM_COL32( 0, 0, 0, 50 ), a ), n.style.radius + 4.f );
	}
	if( ( n.style.mask & M_BG ) && n.w > 0.f && n.h > 0.f )
		dl->AddRectFilled( ImVec2( n.x, n.y ), ImVec2( n.x + n.w, n.y + n.h ), MulAlpha( n.style.bg, a ), n.style.radius );
	if( ( n.style.mask & M_BORDER ) && n.style.border_w > 0.f )
		dl->AddRect( ImVec2( n.x, n.y ), ImVec2( n.x + n.w, n.y + n.h ), MulAlpha( n.style.border_c, a ), n.style.radius, 0, n.style.border_w );

	if( n.first < 0 && n.text[0] )
	{
		ImFont *f = d.font ? d.font : ImGui::GetFont();
		float size = n.style.font_size;
		float tw = TextW( d, n.text, size );
		float th = TextH( size );
		float bw = n.style.border_w;
		float x = n.x + bw + n.style.pad[3];
		float y = n.y + ( n.h - th ) * 0.5f;
		float inner = n.w - n.style.pad[1] - n.style.pad[3] - bw * 2.f;
		if( n.style.text_align == 1 ) x += ( inner - tw ) * 0.5f;
		else if( n.style.text_align == 2 ) x += inner - tw;
		if( x < n.x + bw ) x = n.x + bw;
		unsigned col = MulAlpha( n.style.fg, a );
		if( n.style.bold )
		{
			dl->AddText( f, size, ImVec2( x + 0.6f, y ), col, n.text );
		}
		dl->AddText( f, size, ImVec2( x, y ), col, n.text );
	}
	for( int c = n.first; c >= 0; c = d.node[c].next )
		PaintNode( d, dl, c, a );
}

static int PickNode( const Doc &d, int idx, float x, float y, const char **id )
{
	const Node &n = d.node[idx];
	if( n.hidden || n.w <= 0.f || n.h <= 0.f )
		return 0;
	if( x < n.x || y < n.y || x > n.x + n.w || y > n.y + n.h )
		return 0;
	for( int c = n.first; c >= 0; c = d.node[c].next ) {}
	int child = n.first;
	int stack[MAX_NODES];
	int ns = 0;
	while( child >= 0 && ns < MAX_NODES )
	{
		stack[ns++] = child;
		child = d.node[child].next;
	}
	for( int i = ns - 1; i >= 0; --i )
	{
		if( !PickNode( d, stack[i], x, y, id ) )
			continue;
		if( ( !*id || !( *id )[0] ) && n.id[0] )
			*id = n.id;
		return 1;
	}
	if( n.id[0] )
		*id = n.id;
	return 1;
}

static void ParseSelector( Part *parts, int *nparts, int *spec, const char *sel )
{
	*nparts = 0;
	*spec = 0;
	const char *s = Skip( sel );
	while( *s && *nparts < MAX_PARTS )
	{
		while( *s == ' ' || *s == '	' )
			++s;
		if( !*s )
			break;
		const char *e = s;
		while( *e && *e != ' ' && *e != '	' )
			++e;
		Part p;
		memset( &p, 0, sizeof( p ) );
		const char *t = s;
		while( t < e )
		{
			if( *t == '.' )
			{
				++t;
				char name[24];
				int n = 0;
				while( t < e && *t != '.' && *t != '#' && *t != ':' && n < 23 )
					name[n++] = *t++;
				name[n] = 0;
				if( p.nclass < MAX_CLS && name[0] )
				{
					snprintf( p.classes[p.nclass], 24, "%s", name );
					++p.nclass;
					*spec += 10;
				}
			}
			else if( *t == '#' )
			{
				++t;
				int n = 0;
				while( t < e && *t != '.' && *t != '#' && *t != ':' && n < 31 )
					p.id[n++] = *t++;
				p.id[n] = 0;
				*spec += 100;
			}
			else if( *t == ':' )
			{
				if( e - t >= 6 && !strncmp( t, ":hover", 6 ) )
				{
					p.hover = 1;
					*spec += 10;
					t += 6;
				}
				else
					++t;
			}
			else
			{
				int n = 0;
				while( t < e && *t != '.' && *t != '#' && *t != ':' && n < 15 )
					p.tag[n++] = *t++;
				p.tag[n] = 0;
				if( p.tag[0] )
					*spec += 1;
			}
		}
		parts[*nparts] = p;
		++( *nparts );
		s = e;
	}
}

static void ParseCss( Doc &d, const char *css )
{
	d.nrules = 0;
	const char *s = css;
	while( *s && d.nrules < MAX_RULES )
	{
		s = Skip( s );
		if( !strncmp( s, "/*", 2 ) )
		{
			s += 2;
			while( *s && strncmp( s, "*/", 2 ) ) ++s;
			if( *s ) s += 2;
			continue;
		}
		const char *brace = strchr( s, '{' );
		if( !brace ) break;
		char sel[160];
		int sl = (int)( brace - s );
		if( sl > 159 ) sl = 159;
		memcpy( sel, s, sl );
		sel[sl] = 0;
		const char *end = strchr( brace + 1, '}' );
		if( !end ) break;
		char body[512];
		int bl = (int)( end - brace - 1 );
		if( bl > 511 ) bl = 511;
		memcpy( body, brace + 1, bl );
		body[bl] = 0;

		char *comma = sel;
		char chunk[160];
		while( *comma && d.nrules < MAX_RULES )
		{
			char *next = strchr( comma, ',' );
			int cl = next ? (int)( next - comma ) : (int)strlen( comma );
			if( cl > 159 ) cl = 159;
			memcpy( chunk, comma, cl );
			chunk[cl] = 0;
			Rule &r = d.rule[d.nrules];
			memset( &r, 0, sizeof( r ) );
			ParseSelector( r.part, &r.nparts, &r.spec, Skip( chunk ) );
			char *ds = body;
			char *semi;
			while( ( semi = strchr( ds, ';' ) ) != NULL && r.ndecl < MAX_DECLS )
			{
				*semi = 0;
				char *colon = strchr( ds, ':' );
				if( colon )
				{
					*colon = 0;
					snprintf( r.decl[r.ndecl].prop, 24, "%s", Skip( ds ) );
					char *pe = r.decl[r.ndecl].prop + strlen( r.decl[r.ndecl].prop );
					while( pe > r.decl[r.ndecl].prop && ( pe[-1] == ' ' || pe[-1] == '\t' ) ) *--pe = 0;
					snprintf( r.decl[r.ndecl].value, 48, "%s", Skip( colon + 1 ) );
					char *ve = r.decl[r.ndecl].value + strlen( r.decl[r.ndecl].value );
					while( ve > r.decl[r.ndecl].value && ( ve[-1] == ' ' || ve[-1] == '\n' || ve[-1] == '\r' || ve[-1] == '\t' ) )
						*--ve = 0;
					if( r.decl[r.ndecl].prop[0] )
						++r.ndecl;
				}
				ds = semi + 1;
			}
			if( r.nparts > 0 && r.ndecl > 0 )
				++d.nrules;
			if( !next ) break;
			comma = next + 1;
		}
		s = end + 1;
	}
}

static int AddNode( Doc &d, int parent, const char *tag )
{
	if( d.count >= MAX_NODES )
		return -1;
	int i = d.count++;
	Node &n = d.node[i];
	memset( &n, 0, sizeof( n ) );
	n.parent = parent;
	n.first = -1;
	n.next = -1;
	snprintf( n.tag, sizeof( n.tag ), "%s", tag ? tag : "div" );
	if( parent >= 0 )
	{
		if( d.node[parent].first < 0 )
			d.node[parent].first = i;
		else
		{
			int c = d.node[parent].first;
			while( d.node[c].next >= 0 ) c = d.node[c].next;
			d.node[c].next = i;
		}
	}
	return i;
}

static void ParseHtml( Doc &d, const char *html )
{
	d.count = 0;
	int stack[32];
	int sp = 0;
	int root = AddNode( d, -1, "div" );
	stack[sp++] = root;
	const char *s = html;
	while( *s && sp > 0 )
	{
		if( !strncmp( s, "<!--", 4 ) )
		{
			s += 4;
			while( *s && strncmp( s, "-->", 3 ) ) ++s;
			if( *s ) s += 3;
			continue;
		}
		if( *s != '<' )
		{
			char text[128];
			int n = 0;
			while( *s && *s != '<' && n < 127 )
				text[n++] = *s++;
			text[n] = 0;
			char *a = text;
			while( *a == ' ' || *a == '\n' || *a == '\t' || *a == '\r' ) ++a;
			char *b = a + strlen( a );
			while( b > a && ( b[-1] == ' ' || b[-1] == '\n' || b[-1] == '\t' || b[-1] == '\r' ) ) *--b = 0;
			if( *a && sp > 0 )
				snprintf( d.node[stack[sp - 1]].text, 128, "%s", a );
			continue;
		}
		++s;
		int closing = 0;
		if( *s == '/' )
		{
			closing = 1;
			++s;
		}
		char tag[16];
		int tn = 0;
		while( *s && *s != '>' && *s != ' ' && *s != '/' && tn < 15 )
			tag[tn++] = *s++;
		tag[tn] = 0;
		for( int i = 0; tag[i]; ++i )
			if( tag[i] >= 'A' && tag[i] <= 'Z' )
				tag[i] = (char)( tag[i] - 'A' + 'a' );
		char id[32];
		char cls[80];
		id[0] = cls[0] = 0;
		while( *s && *s != '>' )
		{
			s = Skip( s );
			if( *s == '/' || *s == '>' ) break;
			char key[16];
			int kn = 0;
			while( *s && *s != '=' && *s != ' ' && *s != '>' && kn < 15 )
				key[kn++] = *s++;
			key[kn] = 0;
			s = Skip( s );
			if( *s != '=' )
				continue;
			++s;
			s = Skip( s );
			char quote = 0;
			if( *s == '"' || *s == '\'' )
				quote = *s++;
			char val[80];
			int vn = 0;
			while( *s && vn < 79 && ( quote ? *s != quote : ( *s != ' ' && *s != '>' && *s != '/' ) ) )
				val[vn++] = *s++;
			val[vn] = 0;
			if( quote && *s == quote ) ++s;
			if( !strcmp( key, "id" ) ) snprintf( id, sizeof( id ), "%s", val );
			else if( !strcmp( key, "class" ) ) snprintf( cls, sizeof( cls ), "%s", val );
		}
		int self = 0;
		if( *( s - 1 ) == '/' || ( *s == '/' ) )
			self = 1;
		while( *s && *s != '>' ) ++s;
		if( *s == '>' ) ++s;
		if( closing )
		{
			if( sp > 1 ) --sp;
			continue;
		}
		int node = AddNode( d, stack[sp - 1], tag );
		if( node < 0 )
			return;
		snprintf( d.node[node].id, 32, "%s", id );
		snprintf( d.node[node].cls, 80, "%s", cls );
		if( !self && sp < 32 )
			stack[sp++] = node;
	}
}

void HudHtml_Set( const char *html, const char *css )
{
	memset( &g_doc, 0, sizeof( g_doc ) );
	g_doc.scale = 1.f;
	g_doc.font = HudHtml_Font();
	ParseHtml( g_doc, html ? html : "" );
	ParseCss( g_doc, css ? css : "" );
}

void HudHtml_SetHover( const char *id )
{
	for( int i = 0; i < g_doc.count; ++i )
		g_doc.node[i].hovered = 0;
	if( !id || !id[0] )
		return;
	int found = -1;
	for( int i = 0; i < g_doc.count; ++i )
		if( !strcmp( g_doc.node[i].id, id ) )
			found = i;
	while( found >= 0 )
	{
		g_doc.node[found].hovered = 1;
		found = g_doc.node[found].parent;
	}
}

void HudHtml_Layout( float view_w, float view_h, float scale )
{
	if( g_doc.count <= 0 )
		return;
	if( scale < 0.75f ) scale = 0.75f;
	if( scale > 1.6f ) scale = 1.6f;
	g_doc.view_w = view_w;
	g_doc.view_h = view_h;
	g_doc.scale = scale;
	g_doc.font = HudHtml_Font();
	Style base;
	ZeroStyle( base );
	Cascade( g_doc, 0, base );
	for( int c = g_doc.node[0].first; c >= 0; c = g_doc.node[c].next )
		Measure( g_doc, c, view_w, 1 );
	for( int c = g_doc.node[0].first; c >= 0; c = g_doc.node[c].next )
		Place( g_doc, c, 0.f, 0.f );
}

void HudHtml_Paint( ImDrawList *draw )
{
	if( !draw || g_doc.count <= 0 )
		return;
	for( int c = g_doc.node[0].first; c >= 0; c = g_doc.node[c].next )
		PaintNode( g_doc, draw, c, 1.f );
}

const char *HudHtml_Pick( float x, float y )
{
	const char *best = NULL;
	float best_area = 1.0e30f;
	for( int i = 1; i < g_doc.count; ++i )
	{
		const Node &n = g_doc.node[i];
		if( n.hidden || !n.id[0] || n.w < 1.f || n.h < 1.f )
			continue;
		if( x < n.x || y < n.y || x > n.x + n.w || y > n.y + n.h )
			continue;
		float area = n.w * n.h;
		if( area < best_area )
		{
			best_area = area;
			best = n.id;
		}
	}
	return best;
}
