#include "hud.h"
#include "cl_util.h"
#include "triangleapi.h"
#include "r_efx.h"
#include "dlight.h"
#include "eventscripts.h"
#include "com_model.h"
#include "bullet_laser.h"

#include <math.h>

extern vec3_t v_origin;
extern vec3_t v_angles;

static const int LASER_SLOTS = 36;

struct laser_shot_t
{
	Vector start;
	Vector end;
	Vector impact;
	float born;
	float travel;
	float life;
	int local;
	int alive;
};

static laser_shot_t g_shots[LASER_SLOTS];
static int g_next = 0;
static cvar_t *cv_tracer = NULL;
static cvar_t *cv_scale = NULL;
static HSPRITE g_hBeam = 0;
static HSPRITE g_hGlow = 0;

static void Laser_Cvars( void )
{
	if( !cv_tracer )
		cv_tracer = gEngfuncs.pfnGetCvarPointer( "bullet_tracer" );
	if( !cv_scale )
		cv_scale = gEngfuncs.pfnGetCvarPointer( "bullet_laser_scale" );
}

static float Laser_Scale( void )
{
	float s = ( cv_scale && cv_scale->value > 0.05f ) ? cv_scale->value : 1.0f;
	if( s < 0.35f ) s = 0.35f;
	if( s > 3.0f ) s = 3.0f;
	return s;
}

static int Laser_On( void )
{
	Laser_Cvars();
	return cv_tracer && cv_tracer->value > 0.0f;
}

static model_s *Laser_Sprite( HSPRITE &handle, const char *name )
{
	if( !handle )
		handle = SPR_Load( name );
	if( !handle )
		return NULL;
	return (model_s *)gEngfuncs.GetSpritePointer( handle );
}

static void Laser_Vert( triangleapi_t *tri, float u, float v, const Vector &p )
{
	tri->TexCoord2f( u, v );
	tri->Vertex3f( p.x, p.y, p.z );
}

static float Laser_Radius( const Vector &p, const Vector &view, float baseR, float distScale )
{
	float d = ( p - view ).Length();
	float screen = d * distScale;
	return baseR > screen ? baseR : screen;
}

static void Laser_Basis( const Vector &dir, const Vector &view, const Vector &mid, Vector &side, Vector &up )
{
	side = CrossProduct( dir, view - mid );
	if( side.Length() < 0.001f )
	{
		side = CrossProduct( dir, Vector( 0, 0, 1 ) );
		if( side.Length() < 0.001f )
			side = CrossProduct( dir, Vector( 0, 1, 0 ) );
	}
	side = side.Normalize();
	up = CrossProduct( side, dir ).Normalize();
}

static bool Laser_ClipNear( const Vector &view, const Vector &fwd, Vector &a, Vector &b )
{
	const float nearD = 7.0f;
	float da = DotProduct( a - view, fwd ) - nearD;
	float db = DotProduct( b - view, fwd ) - nearD;

	if( da < 0.0f && db < 0.0f )
		return false;
	if( da >= 0.0f && db >= 0.0f )
		return true;

	float denom = da - db;
	if( denom > -0.0001f && denom < 0.0001f )
		return da >= 0.0f;

	Vector hit = a + ( b - a ) * ( da / denom );
	if( da < 0.0f )
		a = hit;
	else
		b = hit;
	return true;
}

static void Laser_Ribbon( triangleapi_t *tri, const Vector &a, const Vector &b, const Vector &view, const Vector &axis, float baseR, float distScale, float cr, float cg, float cb, float ca )
{
	const int segs = 8;
	tri->Color4f( cr, cg, cb, ca );
	tri->Begin( TRI_TRIANGLE_STRIP );
	for( int i = 0; i < segs; i++ )
	{
		float t = (float)i / (float)( segs - 1 );
		Vector pos = a + ( b - a ) * t;
		float rad = Laser_Radius( pos, view, baseR, distScale );
		float v = t * 4.0f;
		Laser_Vert( tri, 0.0f, v, pos - axis * rad );
		Laser_Vert( tri, 1.0f, v, pos + axis * rad );
	}
	tri->End();
}

static void Laser_Tube( triangleapi_t *tri, const Vector &a, const Vector &b, const Vector &view, const Vector &side, const Vector &up, float baseR, float distScale, float cr, float cg, float cb, float ca )
{
	const int rings = 6;
	const int sides = 6;
	Vector prev[6];
	int have = 0;

	tri->Color4f( cr, cg, cb, ca );
	tri->Begin( TRI_QUADS );
	for( int i = 0; i < rings; i++ )
	{
		float t = (float)i / (float)( rings - 1 );
		Vector pos = a + ( b - a ) * t;
		float rad = Laser_Radius( pos, view, baseR, distScale );
		Vector ring[6];

		for( int s = 0; s < sides; s++ )
		{
			float ang = (float)s * ( 6.2831853f / (float)sides );
			ring[s] = pos + side * ( cosf( ang ) * rad ) + up * ( sinf( ang ) * rad );
		}

		if( have )
		{
			float v0 = (float)( i - 1 ) / (float)( rings - 1 );
			float v1 = t;
			for( int s = 0; s < sides; s++ )
			{
				int n = ( s + 1 ) % sides;
				Laser_Vert( tri, 0.20f, v0, prev[s] );
				Laser_Vert( tri, 0.80f, v0, prev[n] );
				Laser_Vert( tri, 0.80f, v1, ring[n] );
				Laser_Vert( tri, 0.20f, v1, ring[s] );
			}
		}

		for( int s = 0; s < sides; s++ )
			prev[s] = ring[s];
		have = 1;
	}
	tri->End();
}

static void Laser_Billboard( triangleapi_t *tri, const Vector &org, const Vector &right, const Vector &up, float size, float cr, float cg, float cb, float ca )
{
	tri->Color4f( cr, cg, cb, ca );
	tri->Begin( TRI_QUADS );
	Laser_Vert( tri, 0, 1, org - right * size - up * size );
	Laser_Vert( tri, 1, 1, org + right * size - up * size );
	Laser_Vert( tri, 1, 0, org + right * size + up * size );
	Laser_Vert( tri, 0, 0, org - right * size + up * size );
	tri->End();
}

static void Laser_EngineBeam( const Vector &a, const Vector &b, int sprite, float width, float brightness, float r, float g, float bcol )
{
	if( !sprite )
		return;

	Vector start = a;
	Vector end = b;
	gEngfuncs.pEfxAPI->R_BeamPoints( start, end, sprite, 0.16f, width, 0.0f, brightness, 0.0f, 0, 0.0f, r, g, bcol );
}

static void Laser_Light( int key, const Vector &org, float radius, float die )
{
	dlight_t *dl = gEngfuncs.pEfxAPI->CL_AllocDlight( key );
	if( !dl )
		return;

	dl->origin = org;
	dl->radius = radius;
	dl->color.r = 255;
	dl->color.g = 8;
	dl->color.b = 22;
	dl->die = die;
	dl->decay = radius * 3.2f;
	dl->minlight = 0;
	dl->dark = 0;
}

void BulletLaser_Spawn( int idx, const Vector &src, const Vector &end, const Vector &dir )
{
	if( !Laser_On() )
		return;

	Vector delta = end - src;
	float len = delta.Length();
	Vector dirN;

	if( len > 1.0f )
		dirN = delta / len;
	else if( dir.Length() > 0.001f )
		dirN = dir.Normalize();
	else
		return;

	int local = EV_IsLocal( idx ) ? 1 : 0;
	float lead = local ? 24.0f : 0.0f;
	if( lead > len * 0.45f )
		lead = len * 0.2f;

	Vector start = src + dirN * lead;
	Vector impact = end;
	Vector beamEnd = end - dirN * 1.25f;
	if( DotProduct( beamEnd - start, dirN ) < 3.0f )
		beamEnd = start + dirN * 3.0f;

	float travel = len / 14000.0f;
	if( travel < 0.03f ) travel = 0.03f;
	if( travel > 0.12f ) travel = 0.12f;

	laser_shot_t &shot = g_shots[g_next % LASER_SLOTS];
	shot.start = start;
	shot.end = beamEnd;
	shot.impact = impact;
	shot.born = gEngfuncs.GetClientTime();
	shot.travel = travel;
	shot.life = travel + 0.34f;
	shot.local = local;
	shot.alive = 1;

	int slot = g_next % LASER_SLOTS;
	g_next++;

	float scale = Laser_Scale();
	int sprite = gEngfuncs.pEventAPI->EV_FindModelIndex( "sprites/laserbeam.spr" );
	float punch = local ? 1.0f : 0.82f;

	/* feixe aditivo imediato: halo, corpo e núcleo. o volume 3D corre por cima. */
	Laser_EngineBeam( start, beamEnd, sprite, 7.5f * scale, 0.48f * punch, 1.0f, 0.00f, 0.03f );
	Laser_EngineBeam( start, beamEnd, sprite, 2.4f * scale, 0.82f * punch, 1.0f, 0.04f, 0.06f );
	Laser_EngineBeam( start, beamEnd, sprite, 0.7f * scale, 1.0f * punch, 1.0f, 0.48f, 0.52f );

	float now = gEngfuncs.GetClientTime();
	/* poucas luzes reaproveitadas: o pool do motor é pequeno (16/32) */
	Laser_Light( 0x4C20 + ( slot & 7 ), impact, ( local ? 560.0f : 320.0f ) * scale, now + 0.22f );
	if( local )
		Laser_Light( 0x4C30 + ( slot & 3 ), start, 160.0f * scale, now + 0.06f );
}

void BulletLaser_Draw( void )
{
	if( !Laser_On() )
		return;

	float now = gEngfuncs.GetClientTime();
	int any = 0;
	for( int i = 0; i < LASER_SLOTS; i++ )
	{
		if( !g_shots[i].alive )
			continue;
		if( now - g_shots[i].born >= g_shots[i].life )
		{
			g_shots[i].alive = 0;
			continue;
		}
		any = 1;
	}
	if( !any )
		return;

	triangleapi_t *tri = gEngfuncs.pTriAPI;
	if( !tri )
		return;

	model_s *beam = Laser_Sprite( g_hBeam, "sprites/laserbeam.spr" );
	model_s *glow = Laser_Sprite( g_hGlow, "sprites/glow01.spr" );
	if( !glow )
		glow = beam;
	if( !beam && !glow )
		return;

	Vector view = v_origin;
	Vector fwd, right, up;
	AngleVectors( v_angles, fwd, right, up );

	float scale = Laser_Scale();
	tri->RenderMode( kRenderTransAdd );
	tri->CullFace( TRI_NONE );

	int lit = 0;
	for( int n = 0; n < LASER_SLOTS && lit < 5; n++ )
	{
		int i = ( g_next - 1 - n + LASER_SLOTS * 4 ) % LASER_SLOTS;
		laser_shot_t &shot = g_shots[i];
		if( !shot.alive )
			continue;

		float age = now - shot.born;
		float headT = age / shot.travel;
		if( headT > 1.0f ) headT = 1.0f;
		Vector head = shot.start + ( shot.end - shot.start ) * headT;
		float radius = ( shot.local ? 460.0f : 300.0f ) * scale;
		if( headT >= 1.0f )
			radius *= 1.25f;
		Laser_Light( 0x4C60 + i, head, radius, now + 0.12f );
		lit++;
	}

	for( int i = 0; i < LASER_SLOTS; i++ )
	{
		laser_shot_t &shot = g_shots[i];
		if( !shot.alive )
			continue;

		float age = now - shot.born;
		float fade;
		/* segura o pico e só cai no final, pra o traço continuar legível */
		if( age < shot.life * 0.55f )
			fade = 1.0f;
		else
			fade = 1.0f - ( age - shot.life * 0.55f ) / ( shot.life * 0.45f );
		if( fade < 0.0f ) fade = 0.0f;

		float punch = shot.local ? 1.0f : 0.78f;
		fade *= punch;

		float headT = age / shot.travel;
		if( headT > 1.0f ) headT = 1.0f;
		if( headT < 0.0f ) headT = 0.0f;
		Vector tip = shot.start + ( shot.end - shot.start ) * headT;

		Vector a = shot.start;
		Vector b = tip;
		if( beam && Laser_ClipNear( view, fwd, a, b ) && ( b - a ).Length() >= 2.0f )
		{
			Vector dir = ( b - a ).Normalize();
			Vector mid = ( a + b ) * 0.5f;
			Vector side, axisUp;
			Laser_Basis( dir, view, mid, side, axisUp );

			tri->SpriteTexture( beam, 0 );

			/* halo largo, sempre de frente pra câmera, pra não sumir à distância */
			Laser_Ribbon( tri, a, b, view, side, 6.5f * scale, 0.020f * scale, 1.0f, 0.00f, 0.04f, 0.40f * fade );
			Laser_Ribbon( tri, a, b, view, axisUp, 5.0f * scale, 0.016f * scale, 1.0f, 0.00f, 0.05f, 0.26f * fade );
			Laser_Tube( tri, a, b, view, side, axisUp, 2.6f * scale, 0.009f * scale, 1.0f, 0.02f, 0.05f, 0.50f * fade );
			Laser_Ribbon( tri, a, b, view, side, 1.8f * scale, 0.007f * scale, 1.0f, 0.04f, 0.07f, 0.85f * fade );
			Laser_Ribbon( tri, a, b, view, side, 0.42f * scale, 0.0024f * scale, 1.0f, 0.72f, 0.78f, 1.0f * fade );
		}

		if( !glow )
			continue;

		tri->SpriteTexture( glow, 0 );

		float distImpact = ( shot.impact - view ).Length();
		if( DotProduct( shot.impact - view, fwd ) > 6.0f )
		{
			float outer = distImpact * 0.020f * scale;
			if( outer < 12.0f * scale ) outer = 12.0f * scale;
			float inner = distImpact * 0.007f * scale;
			if( inner < 4.5f * scale ) inner = 4.5f * scale;
			float impactFade = fade * ( headT >= 1.0f ? 1.0f : 0.35f );
			Laser_Billboard( tri, shot.impact - fwd * 1.5f, right, up, outer, 1.0f, 0.02f, 0.05f, 0.62f * impactFade );
			Laser_Billboard( tri, shot.impact - fwd * 1.5f, right, up, inner, 1.0f, 0.78f, 0.84f, impactFade );
		}

		if( headT < 1.0f && DotProduct( tip - view, fwd ) > 6.0f )
		{
			float distHead = ( tip - view ).Length();
			float hs = distHead * 0.012f * scale;
			if( hs < 5.0f * scale ) hs = 5.0f * scale;
			Laser_Billboard( tri, tip, right, up, hs, 1.0f, 0.55f, 0.60f, fade );
			Laser_Billboard( tri, tip, right, up, hs * 0.38f, 1.0f, 0.95f, 0.97f, fade );
		}

		if( age < 0.07f )
		{
			float ma = 1.0f - age / 0.07f;
			Laser_Billboard( tri, shot.start, right, up, 8.0f * scale, 1.0f, 0.20f, 0.24f, ma * fade );
		}
	}
}
