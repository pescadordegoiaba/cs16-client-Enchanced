#include "hud.h"
#include "cl_util.h"
#include "keydefs.h"
#include "hud_html.h"
#include "skin_model.h"
#include "skin_overlay.h"
#include "imgui_host.h"
#include "imgui.h"

#include <stdio.h>
#include <string.h>

static const int kPage = 8;
static int g_open;
static int g_weapon;
static int g_wpage;
static int g_spage;

static void ClampPages( void )
{
	int weapons = SkinModel_MenuWeaponCount();
	int wpages = weapons > 0 ? ( weapons + kPage - 1 ) / kPage : 1;
	if( g_weapon < 0 )
		g_weapon = 0;
	if( g_weapon >= weapons && weapons > 0 )
		g_weapon = weapons - 1;
	if( g_wpage < 0 )
		g_wpage = 0;
	if( g_wpage >= wpages )
		g_wpage = wpages - 1;

	const char *weapon = SkinModel_MenuWeapon( g_weapon );
	int skins = weapon ? SkinModel_MenuScan( weapon ) : 0;
	int spages = skins > 0 ? ( skins + kPage - 1 ) / kPage : 1;
	if( g_spage < 0 )
		g_spage = 0;
	if( g_spage >= spages )
		g_spage = spages - 1;
}

static void Toggle( void )
{
	g_open = !g_open;
	ImGui_SetOverlay( g_open );
	ImGui_SetCursor( g_open );
	if( g_open )
	{
		ClampPages();
		gEngfuncs.Con_Printf( "[skin_model] menu aberto. F7 ou skin_menu fecha.\n" );
	}
}

static void Cmd_SkinMenu( void )
{
	Toggle();
}

void SkinOverlay_Init( void )
{
	gEngfuncs.pfnAddCommand( "skin_menu", Cmd_SkinMenu );
}

int SkinOverlay_IsOpen( void )
{
	return g_open;
}

static void HtmlText( char *dst, int cap, const char *src )
{
	int n = 0;
	if( !src )
		src = "";
	for( int i = 0; src[i] && n < cap - 1; ++i )
	{
		char c = src[i];
		if( c == '<' || c == '>' || c == '&' || c == '"' || c == '\'' )
			c = ' ';
		if( c < 32 )
			c = ' ';
		dst[n++] = c;
	}
	dst[n] = 0;
}

static void Append( char *html, int cap, int *used, const char *piece )
{
	int n = (int)strlen( piece );
	if( *used + n >= cap )
		return;
	memcpy( html + *used, piece, n );
	*used += n;
	html[*used] = 0;
}

static void Build( char *html, int cap, char *css, int csscap, int vw, int vh )
{
	const char *weapon = SkinModel_MenuWeapon( g_weapon );
	int weapons = SkinModel_MenuWeaponCount();
	int skins = weapon ? SkinModel_MenuScan( weapon ) : 0;
	int selected = weapon ? SkinModel_MenuSelected( weapon ) : -1;
	int left = ( vw - 740 ) / 2;
	int top = ( vh - 480 ) / 2;
	int used = 0;
	char line[256];
	char safe[96];

	ClampPages();
	weapon = SkinModel_MenuWeapon( g_weapon );
	weapons = SkinModel_MenuWeaponCount();
	skins = weapon ? SkinModel_MenuScan( weapon ) : 0;
	selected = weapon ? SkinModel_MenuSelected( weapon ) : -1;

	if( left < 8 )
		left = 8;
	if( top < 8 )
		top = 8;

	snprintf( css, csscap,
		"#panel{position:fixed;left:%dpx;top:%dpx;width:740px;height:470px;display:flex;flex-direction:column;background:#10141ccc;color:#e8e4d8;border:1px solid #e7b04a;border-radius:12px;padding:16px;gap:10px;box-shadow:0 18px 40px #00000088;}"
		"#head{display:flex;justify-content:space-between;align-items:center;}"
		"h1{color:#e7b04a;font-size:22px;font-weight:700;}"
		"#body{display:flex;gap:14px;}"
		"#weapons{display:flex;flex-direction:column;gap:6px;width:190px;}"
		"#skins{display:flex;flex-direction:column;gap:6px;width:490px;}"
		"#pager{display:flex;gap:8px;}"
		"button{background:#1b212c;color:#e8e4d8;border:1px solid #3c4656;border-radius:6px;padding:7px 10px;font-size:15px;text-align:left;}"
		"button:hover{border:1px solid #e7b04a;color:#fff6df;background:#2a2418;}"
		".on{background:#3d2c12;border:1px solid #e7b04a;color:#ffe1a3;}"
		"p{color:#9aa3b2;font-size:13px;}"
		"#x{text-align:center;}",
		left, top );

	html[0] = 0;
	Append( html, cap, &used, "<div id=\"panel\"><div id=\"head\"><h1>Skins</h1><button id=\"x\">Fechar</button></div><div id=\"body\"><div id=\"weapons\">" );

	for( int i = 0; i < kPage; ++i )
	{
		int idx = g_wpage * kPage + i;
		const char *name = SkinModel_MenuWeapon( idx );
		if( !name )
			break;
		HtmlText( safe, sizeof( safe ), name );
		snprintf( line, sizeof( line ), "<button id=\"w%d\" class=\"%s\">%s</button>", i, idx == g_weapon ? "on" : "row", safe );
		Append( html, cap, &used, line );
	}
	snprintf( line, sizeof( line ), "</div><div id=\"skins\"><p>%s: %d skin%s em models/mod</p>",
		weapon ? weapon : "-", skins, skins == 1 ? "" : "s" );
	Append( html, cap, &used, line );
	snprintf( line, sizeof( line ), "<button id=\"leg\" class=\"%s\">Padrao do jogo</button>", selected < 0 ? "on" : "row" );
	Append( html, cap, &used, line );

	if( skins <= 0 )
		Append( html, cap, &used, "<p>Nenhuma pasta com v_arma.mdl. Escaneie de novo depois de colocar a skin.</p>" );

	for( int i = 0; i < kPage; ++i )
	{
		int idx = g_spage * kPage + i;
		const char *name = weapon ? SkinModel_MenuSkin( weapon, idx ) : NULL;
		if( !name )
			break;
		HtmlText( safe, sizeof( safe ), name );
		snprintf( line, sizeof( line ), "<button id=\"s%d\" class=\"%s\">%d. %s</button>", i, idx == selected ? "on" : "row", idx + 1, safe );
		Append( html, cap, &used, line );
	}

	Append( html, cap, &used, "<div id=\"pager\"><button id=\"sp\">Anterior</button><button id=\"sn\">Proxima</button><button id=\"scan\">Escanear</button></div>" );
	Append( html, cap, &used, "</div></div><div id=\"pager\"><button id=\"wp\">Armas anterior</button><button id=\"wn\">Armas proxima</button></div></div>" );
	(void)weapons;
}

static void Click( const char *id )
{
	const char *weapon;

	if( !id || !id[0] )
		return;
	ClampPages();
	weapon = SkinModel_MenuWeapon( g_weapon );
	if( !strcmp( id, "x" ) )
	{
		Toggle();
		return;
	}
	if( !strcmp( id, "wp" ) )
	{
		g_wpage--;
		return;
	}
	if( !strcmp( id, "wn" ) )
	{
		g_wpage++;
		return;
	}
	if( !strcmp( id, "sp" ) )
	{
		g_spage--;
		return;
	}
	if( !strcmp( id, "sn" ) )
	{
		g_spage++;
		return;
	}
	if( !strcmp( id, "scan" ) )
	{
		if( weapon )
			SkinModel_MenuRefresh( weapon );
		g_spage = 0;
		return;
	}
	if( !strcmp( id, "leg" ) )
	{
		if( weapon )
			SkinModel_MenuSelect( weapon, -1 );
		return;
	}
	if( id[0] == 'w' && id[1] >= '0' && id[1] <= '9' && id[2] == 0 )
	{
		g_weapon = g_wpage * kPage + ( id[1] - '0' );
		g_spage = 0;
		weapon = SkinModel_MenuWeapon( g_weapon );
		if( weapon )
			SkinModel_MenuScan( weapon );
		return;
	}
	if( id[0] == 's' && id[1] >= '0' && id[1] <= '9' && id[2] == 0 && weapon )
		SkinModel_MenuSelect( weapon, g_spage * kPage + ( id[1] - '0' ) );
}

int SkinOverlay_Key( int down, int keynum )
{
	if( keynum == K_F7 )
	{
		if( down )
			Toggle();
		return 0;
	}
	if( !g_open )
		return 1;
	if( keynum == K_ESCAPE )
	{
		if( down )
			Toggle();
		return 0;
	}
	if( keynum == K_MOUSE1 && down )
	{
		int mx = 0, my = 0;
		gEngfuncs.GetMousePosition( &mx, &my );
		Click( HudHtml_Pick( (float)mx, (float)my ) );
		return 0;
	}
	if( keynum == K_MWHEELUP && down )
	{
		g_spage--;
		return 0;
	}
	if( keynum == K_MWHEELDOWN && down )
	{
		g_spage++;
		return 0;
	}
	if( keynum >= K_MOUSE1 && keynum <= K_MOUSE5 )
		return 0;
	return 1;
}

void SkinOverlay_Paint( void )
{
	char html[12000];
	char css[4096];
	int mx = 0, my = 0;
	const char *hover;

	if( !g_open )
		return;
	if( ScreenWidth < 64 || ScreenHeight < 64 )
		return;
	Build( html, sizeof( html ), css, sizeof( css ), ScreenWidth, ScreenHeight );
	HudHtml_Set( html, css );
	HudHtml_Layout( (float)ScreenWidth, (float)ScreenHeight, 1.f );
	gEngfuncs.GetMousePosition( &mx, &my );
	hover = HudHtml_Pick( (float)mx, (float)my );
	HudHtml_SetHover( hover );
	HudHtml_Paint( ImGui::GetForegroundDrawList() );
}
