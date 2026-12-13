#pragma once
#include "util_vector.h"

/* Laser 3D do tiro. O segmento já vem do trace com spread (e penetração). */
void BulletLaser_Spawn( int idx, const Vector &src, const Vector &end, const Vector &dir );
void BulletLaser_Draw( void );
