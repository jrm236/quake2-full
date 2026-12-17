/*
Copyright (C) 1997-2001 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/
#include "g_local.h"


/*
=================
check_dodge

This is a support routine used when a client is firing
a non-instant attack weapon.  It checks to see if a
monster's dodge function should be called.
=================
*/
static void check_dodge (edict_t *self, vec3_t start, vec3_t dir, int speed)
{
	vec3_t	end;
	vec3_t	v;
	trace_t	tr;
	float	eta;

	// easy mode only ducks one quarter the time
	if (skill->value == 0)
	{
		if (random() > 0.25)
			return;
	}
	VectorMA (start, 8192, dir, end);
	tr = gi.trace (start, NULL, NULL, end, self, MASK_SHOT);
	if ((tr.ent) && (tr.ent->svflags & SVF_MONSTER) && (tr.ent->health > 0) && (tr.ent->monsterinfo.dodge) && infront(tr.ent, self))
	{
		VectorSubtract (tr.endpos, start, v);
		eta = (VectorLength(v) - tr.ent->maxs[0]) / speed;
		tr.ent->monsterinfo.dodge (tr.ent, self, eta);
	}
}


/*
=================
fire_hit

Used for all impact (hit/punch/slash) attacks
=================
*/
qboolean fire_hit (edict_t *self, vec3_t aim, int damage, int kick)
{
	trace_t		tr;
	vec3_t		forward, right, up;
	vec3_t		v;
	vec3_t		point;
	float		range;
	vec3_t		dir;

	//see if enemy is in range
	VectorSubtract (self->enemy->s.origin, self->s.origin, dir);
	range = VectorLength(dir);
	if (range > aim[0])
		return false;

	if (aim[1] > self->mins[0] && aim[1] < self->maxs[0])
	{
		// the hit is straight on so back the range up to the edge of their bbox
		range -= self->enemy->maxs[0];
	}
	else
	{
		// this is a side hit so adjust the "right" value out to the edge of their bbox
		if (aim[1] < 0)
			aim[1] = self->enemy->mins[0];
		else
			aim[1] = self->enemy->maxs[0];
	}

	VectorMA (self->s.origin, range, dir, point);

	tr = gi.trace (self->s.origin, NULL, NULL, point, self, MASK_SHOT);
	if (tr.fraction < 1)
	{
		if (!tr.ent->takedamage)
			return false;
		// if it will hit any client/monster then hit the one we wanted to hit
		if ((tr.ent->svflags & SVF_MONSTER) || (tr.ent->client))
			tr.ent = self->enemy;
	}

	AngleVectors(self->s.angles, forward, right, up);
	VectorMA (self->s.origin, range, forward, point);
	VectorMA (point, aim[1], right, point);
	VectorMA (point, aim[2], up, point);
	VectorSubtract (point, self->enemy->s.origin, dir);

	// do the damage
	T_Damage (tr.ent, self, self, dir, point, vec3_origin, damage, kick/2, DAMAGE_NO_KNOCKBACK, MOD_HIT);

	if (!(tr.ent->svflags & SVF_MONSTER) && (!tr.ent->client))
		return false;

	// do our special form of knockback here
	VectorMA (self->enemy->absmin, 0.5, self->enemy->size, v);
	VectorSubtract (v, point, v);
	VectorNormalize (v);
	VectorMA (self->enemy->velocity, kick, v, self->enemy->velocity);
	if (self->enemy->velocity[2] > 0)
		self->enemy->groundentity = NULL;
	return true;
}


/*
=================
fire_lead

This is an internal support routine used for bullet/pellet based weapons.
=================
*/
static void fire_lead (edict_t *self, vec3_t start, vec3_t aimdir, int damage, int kick, int te_impact, int hspread, int vspread, int mod)
{
	trace_t		tr;
	vec3_t		dir;
	vec3_t		forward, right, up;
	vec3_t		end;
	float		r;
	float		u;
	vec3_t		water_start;
	qboolean	water = false;
	int			content_mask = MASK_SHOT | MASK_WATER;

	tr = gi.trace (self->s.origin, NULL, NULL, start, self, MASK_SHOT);
	if (!(tr.fraction < 1.0))
	{
		vectoangles (aimdir, dir);
		AngleVectors (dir, forward, right, up);

		r = crandom()*hspread;
		u = crandom()*vspread;
		VectorMA (start, 8192, forward, end);
		VectorMA (end, r, right, end);
		VectorMA (end, u, up, end);

		if (gi.pointcontents (start) & MASK_WATER)
		{
			water = true;
			VectorCopy (start, water_start);
			content_mask &= ~MASK_WATER;
		}

		tr = gi.trace (start, NULL, NULL, end, self, content_mask);

		// see if we hit water
		if (tr.contents & MASK_WATER)
		{
			int		color;

			water = true;
			VectorCopy (tr.endpos, water_start);

			if (!VectorCompare (start, tr.endpos))
			{
				if (tr.contents & CONTENTS_WATER)
				{
					if (strcmp(tr.surface->name, "*brwater") == 0)
						color = SPLASH_BROWN_WATER;
					else
						color = SPLASH_BLUE_WATER;
				}
				else if (tr.contents & CONTENTS_SLIME)
					color = SPLASH_SLIME;
				else if (tr.contents & CONTENTS_LAVA)
					color = SPLASH_LAVA;
				else
					color = SPLASH_UNKNOWN;

				if (color != SPLASH_UNKNOWN)
				{
					gi.WriteByte (svc_temp_entity);
					gi.WriteByte (TE_SPLASH);
					gi.WriteByte (8);
					gi.WritePosition (tr.endpos);
					gi.WriteDir (tr.plane.normal);
					gi.WriteByte (color);
					gi.multicast (tr.endpos, MULTICAST_PVS);
				}

				// change bullet's course when it enters water
				VectorSubtract (end, start, dir);
				vectoangles (dir, dir);
				AngleVectors (dir, forward, right, up);
				r = crandom()*hspread*2;
				u = crandom()*vspread*2;
				VectorMA (water_start, 8192, forward, end);
				VectorMA (end, r, right, end);
				VectorMA (end, u, up, end);
			}

			// re-trace ignoring water this time
			tr = gi.trace (water_start, NULL, NULL, end, self, MASK_SHOT);
		}
	}

	// send gun puff / flash
	if (!((tr.surface) && (tr.surface->flags & SURF_SKY)))
	{
		if (tr.fraction < 1.0)
		{
			if (tr.ent->takedamage)
			{
				T_Damage (tr.ent, self, self, aimdir, tr.endpos, tr.plane.normal, damage, kick, DAMAGE_BULLET, mod);
			}
			else
			{
				if (strncmp (tr.surface->name, "sky", 3) != 0)
				{
					gi.WriteByte (svc_temp_entity);
					gi.WriteByte (te_impact);
					gi.WritePosition (tr.endpos);
					gi.WriteDir (tr.plane.normal);
					gi.multicast (tr.endpos, MULTICAST_PVS);

					if (self->client)
						PlayerNoise(self, tr.endpos, PNOISE_IMPACT);
				}
			}
		}
	}

	// if went through water, determine where the end and make a bubble trail
	if (water)
	{
		vec3_t	pos;

		VectorSubtract (tr.endpos, water_start, dir);
		VectorNormalize (dir);
		VectorMA (tr.endpos, -2, dir, pos);
		if (gi.pointcontents (pos) & MASK_WATER)
			VectorCopy (pos, tr.endpos);
		else
			tr = gi.trace (pos, NULL, NULL, water_start, tr.ent, MASK_WATER);

		VectorAdd (water_start, tr.endpos, pos);
		VectorScale (pos, 0.5, pos);

		gi.WriteByte (svc_temp_entity);
		gi.WriteByte (TE_BUBBLETRAIL);
		gi.WritePosition (water_start);
		gi.WritePosition (tr.endpos);
		gi.multicast (pos, MULTICAST_PVS);
	}
}


/*
=================
fire_bullet

Fires a single round.  Used for machinegun and chaingun.  Would be fine for
pistols, rifles, etc....
=================
*/
void fire_bullet (edict_t *self, vec3_t start, vec3_t aimdir, int damage, int kick, int hspread, int vspread, int mod)
{
	fire_lead (self, start, aimdir, damage, kick, TE_GUNSHOT, hspread, vspread, mod);
}


/*
=================
fire_shotgun

Shoots shotgun pellets.  Used by shotgun and super shotgun.
=================
*/
void fire_shotgun (edict_t *self, vec3_t start, vec3_t aimdir, int damage, int kick, int hspread, int vspread, int count, int mod)
{
	int		i;

	for (i = 0; i < count; i++)
		fire_lead (self, start, aimdir, damage, kick, TE_SHOTGUN, hspread, vspread, mod);
}


/*
=================
fire_blaster

Fires a single blaster bolt.  Used by the blaster and hyper blaster.
=================
*/
void blaster_touch (edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf)
{
	int		mod;

	if (other == self->owner)
		return;

	if (surf && (surf->flags & SURF_SKY))
	{
		G_FreeEdict (self);
		return;
	}

	if (self->owner->client)
		PlayerNoise(self->owner, self->s.origin, PNOISE_IMPACT);

	if (other->takedamage)
	{
		if (self->spawnflags & 1)
			mod = MOD_HYPERBLASTER;
		else
			mod = MOD_BLASTER;
		T_Damage (other, self, self->owner, self->velocity, self->s.origin, plane->normal, self->dmg, 1, DAMAGE_ENERGY, mod);
	}
	else
	{
		gi.WriteByte (svc_temp_entity);
		gi.WriteByte (TE_BLASTER);
		gi.WritePosition (self->s.origin);
		if (!plane)
			gi.WriteDir (vec3_origin);
		else
			gi.WriteDir (plane->normal);
		gi.multicast (self->s.origin, MULTICAST_PVS);
	}

	G_FreeEdict (self);
}

void fire_blaster (edict_t *self, vec3_t start, vec3_t dir, int damage, int speed, int effect, qboolean hyper)
{
	edict_t	*bolt;
	trace_t	tr;

	VectorNormalize (dir);

	bolt = G_Spawn();
	bolt->svflags = SVF_DEADMONSTER;
	// yes, I know it looks weird that projectiles are deadmonsters
	// what this means is that when prediction is used against the object
	// (blaster/hyperblaster shots), the player won't be solid clipped against
	// the object.  Right now trying to run into a firing hyperblaster
	// is very jerky since you are predicted 'against' the shots.
	VectorCopy (start, bolt->s.origin);
	VectorCopy (start, bolt->s.old_origin);
	vectoangles (dir, bolt->s.angles);
	VectorScale (dir, speed, bolt->velocity);
	bolt->movetype = MOVETYPE_FLYMISSILE;
	bolt->clipmask = MASK_SHOT;
	bolt->solid = SOLID_BBOX;
	bolt->s.effects |= effect;
	VectorClear (bolt->mins);
	VectorClear (bolt->maxs);
	bolt->s.modelindex = gi.modelindex ("models/objects/laser/tris.md2");
	bolt->s.sound = gi.soundindex ("misc/lasfly.wav");
	bolt->owner = self;
	bolt->touch = blaster_touch;
	bolt->nextthink = level.time + 2;
	bolt->think = G_FreeEdict;
	bolt->dmg = damage;
	bolt->classname = "bolt";
	if (hyper)
		bolt->spawnflags = 1;
	gi.linkentity (bolt);

	if (self->client)
		check_dodge (self, bolt->s.origin, dir, speed);

	tr = gi.trace (self->s.origin, NULL, NULL, bolt->s.origin, bolt, MASK_SHOT);
	if (tr.fraction < 1.0)
	{
		VectorMA (bolt->s.origin, -10, dir, bolt->s.origin);
		bolt->touch (bolt, tr.ent, NULL, NULL);
	}
}	

/*
=================
fire_grenade
=================
*/
static void Grenade_Explode (edict_t *ent)
{
	vec3_t		origin;
	int			mod;

	if (ent->owner->client)
		PlayerNoise(ent->owner, ent->s.origin, PNOISE_IMPACT);

	//FIXME: if we are onground then raise our Z just a bit since we are a point?
	if (ent->enemy)
	{
		float	points;
		vec3_t	v;
		vec3_t	dir;

		VectorAdd (ent->enemy->mins, ent->enemy->maxs, v);
		VectorMA (ent->enemy->s.origin, 0.5, v, v);
		VectorSubtract (ent->s.origin, v, v);
		points = ent->dmg - 0.5 * VectorLength (v);
		VectorSubtract (ent->enemy->s.origin, ent->s.origin, dir);
		if (ent->spawnflags & 1)
			mod = MOD_HANDGRENADE;
		else
			mod = MOD_GRENADE;
		T_Damage (ent->enemy, ent, ent->owner, dir, ent->s.origin, vec3_origin, (int)points, (int)points, DAMAGE_RADIUS, mod);
	}

	if (ent->spawnflags & 2)
		mod = MOD_HELD_GRENADE;
	else if (ent->spawnflags & 1)
		mod = MOD_HG_SPLASH;
	else
		mod = MOD_G_SPLASH;
	T_RadiusDamage(ent, ent->owner, ent->dmg, ent->enemy, ent->dmg_radius, mod);

	VectorMA (ent->s.origin, -0.02, ent->velocity, origin);
	gi.WriteByte (svc_temp_entity);
	if (ent->waterlevel)
	{
		if (ent->groundentity)
			gi.WriteByte (TE_GRENADE_EXPLOSION_WATER);
		else
			gi.WriteByte (TE_ROCKET_EXPLOSION_WATER);
	}
	else
	{
		if (ent->groundentity)
			gi.WriteByte (TE_GRENADE_EXPLOSION);
		else
			gi.WriteByte (TE_ROCKET_EXPLOSION);
	}
	gi.WritePosition (origin);
	gi.multicast (ent->s.origin, MULTICAST_PHS);

	G_FreeEdict (ent);
}

static void Grenade_Touch (edict_t *ent, edict_t *other, cplane_t *plane, csurface_t *surf)
{
	if (other == ent->owner)
		return;

	if (surf && (surf->flags & SURF_SKY))
	{
		G_FreeEdict (ent);
		return;
	}

	if (!other->takedamage)
	{
		if (ent->spawnflags & 1)
		{
			if (random() > 0.5)
				gi.sound (ent, CHAN_VOICE, gi.soundindex ("weapons/hgrenb1a.wav"), 1, ATTN_NORM, 0);
			else
				gi.sound (ent, CHAN_VOICE, gi.soundindex ("weapons/hgrenb2a.wav"), 1, ATTN_NORM, 0);
		}
		else
		{
			gi.sound (ent, CHAN_VOICE, gi.soundindex ("weapons/grenlb1b.wav"), 1, ATTN_NORM, 0);
		}
		return;
	}

	ent->enemy = other;
	Grenade_Explode (ent);
}

void fire_grenade (edict_t *self, vec3_t start, vec3_t aimdir, int damage, int speed, float timer, float damage_radius)
{
	edict_t	*grenade;
	vec3_t	dir;
	vec3_t	forward, right, up;

	vectoangles (aimdir, dir);
	AngleVectors (dir, forward, right, up);

	grenade = G_Spawn();
	VectorCopy (start, grenade->s.origin);
	VectorScale (aimdir, speed, grenade->velocity);
	VectorMA (grenade->velocity, 200 + crandom() * 10.0, up, grenade->velocity);
	VectorMA (grenade->velocity, crandom() * 10.0, right, grenade->velocity);
	//VectorMA(grenade->velocity, 400, forward, grenade->velocity);
	VectorSet (grenade->avelocity, 300, 300, 300);
	grenade->movetype = MOVETYPE_BOUNCE;
	grenade->clipmask = MASK_SHOT;
	grenade->solid = SOLID_BBOX;
	grenade->s.effects |= EF_GRENADE;
	VectorClear (grenade->mins);
	VectorClear (grenade->maxs);
	grenade->s.modelindex = gi.modelindex("models/objects/grenade/tris.md2");
	grenade->owner = self;
	grenade->touch = Grenade_Touch;
	grenade->nextthink = level.time + timer;
	grenade->think = Grenade_Explode;
	grenade->dmg = damage;
	grenade->dmg_radius = damage_radius;
	grenade->classname = "grenade";

	gi.linkentity (grenade);
}

void fire_grenade2 (edict_t *self, vec3_t start, vec3_t aimdir, int damage, int speed, float timer, float damage_radius, qboolean held)
{
	edict_t	*grenade;
	vec3_t	dir;
	vec3_t	forward, right, up;

	vectoangles (aimdir, dir);
	AngleVectors (dir, forward, right, up);

	grenade = G_Spawn();
	VectorCopy (start, grenade->s.origin);
	VectorScale (aimdir, speed, grenade->velocity);
	VectorMA (grenade->velocity, 200 + crandom() * 10.0, up, grenade->velocity);
	VectorMA (grenade->velocity, crandom() * 10.0, right, grenade->velocity);
	VectorSet (grenade->avelocity, 300, 300, 300);
	grenade->movetype = MOVETYPE_BOUNCE;
	grenade->clipmask = MASK_SHOT;
	grenade->solid = SOLID_BBOX;
	grenade->s.effects |= EF_GRENADE;
	VectorClear (grenade->mins);
	VectorClear (grenade->maxs);
	grenade->s.modelindex = gi.modelindex ("models/objects/grenade2/tris.md2");
	grenade->owner = self;
	grenade->touch = Grenade_Touch;
	grenade->nextthink = level.time + timer;
	grenade->think = Grenade_Explode;
	grenade->dmg = damage;
	grenade->dmg_radius = damage_radius;
	grenade->classname = "hgrenade";
	if (held)
		grenade->spawnflags = 3;
	else
		grenade->spawnflags = 1;
	grenade->s.sound = gi.soundindex("weapons/hgrenc1b.wav");

	if (timer <= 0.0)
		Grenade_Explode (grenade);
	else
	{
		gi.sound (self, CHAN_WEAPON, gi.soundindex ("weapons/hgrent1a.wav"), 1, ATTN_NORM, 0);
		gi.linkentity (grenade);
	}
}


/*
=================
fire_rocket
=================
*/
void rocket_touch (edict_t *ent, edict_t *other, cplane_t *plane, csurface_t *surf)
{
	vec3_t		origin;
	int			n;

	if (other == ent->owner)
		return;

	if (surf && (surf->flags & SURF_SKY))
	{
		G_FreeEdict (ent);
		return;
	}

	if (ent->owner->client)
		PlayerNoise(ent->owner, ent->s.origin, PNOISE_IMPACT);

	// calculate position for the explosion entity
	VectorMA (ent->s.origin, -0.02, ent->velocity, origin);

	if (other->takedamage)
	{
		T_Damage (other, ent, ent->owner, ent->velocity, ent->s.origin, plane->normal, ent->dmg, 0, 0, MOD_ROCKET);
	}
	else
	{
		// don't throw any debris in net games
		if (!deathmatch->value && !coop->value)
		{
			if ((surf) && !(surf->flags & (SURF_WARP|SURF_TRANS33|SURF_TRANS66|SURF_FLOWING)))
			{
				n = rand() % 5;
				while(n--)
					ThrowDebris (ent, "models/objects/debris2/tris.md2", 2, ent->s.origin);
			}
		}
	}

	T_RadiusDamage(ent, ent->owner, ent->radius_dmg, other, ent->dmg_radius, MOD_R_SPLASH);

	gi.WriteByte (svc_temp_entity);
	if (ent->waterlevel)
		gi.WriteByte (TE_ROCKET_EXPLOSION_WATER);
	else
		gi.WriteByte (TE_ROCKET_EXPLOSION);
	gi.WritePosition (origin);
	gi.multicast (ent->s.origin, MULTICAST_PHS);

	G_FreeEdict (ent);
}

void fire_rocket (edict_t *self, vec3_t start, vec3_t dir, int damage, int speed, float damage_radius, int radius_damage)
{
	edict_t	*rocket;

	rocket = G_Spawn();
	VectorCopy (start, rocket->s.origin);
	VectorCopy (dir, rocket->movedir);
	vectoangles (dir, rocket->s.angles);
	VectorScale (dir, speed, rocket->velocity);
	rocket->movetype = MOVETYPE_FLYMISSILE;
	rocket->clipmask = MASK_SHOT;
	rocket->solid = SOLID_BBOX;
	rocket->s.effects |= EF_ROCKET;
	VectorClear (rocket->mins);
	VectorClear (rocket->maxs);
	rocket->s.modelindex = gi.modelindex ("models/objects/rocket/tris.md2");
	rocket->owner = self;
	rocket->touch = rocket_touch;
	rocket->nextthink = level.time + 8000/speed;
	rocket->think = G_FreeEdict;
	rocket->dmg = damage;
	rocket->radius_dmg = radius_damage;
	rocket->dmg_radius = damage_radius;
	rocket->s.sound = gi.soundindex ("weapons/rockfly.wav");
	rocket->classname = "rocket";

	if (self->client)
		check_dodge (self, rocket->s.origin, dir, speed);

	gi.linkentity (rocket);
}


/*
=================
fire_rail
=================
*/
void fire_rail (edict_t *self, vec3_t start, vec3_t aimdir, int damage, int kick)
{
	vec3_t		from;
	vec3_t		end;
	trace_t		tr;
	edict_t		*ignore;
	int			mask;
	qboolean	water;

	VectorMA (start, 8192, aimdir, end);
	VectorCopy (start, from);
	ignore = self;
	water = false;
	mask = MASK_SHOT|CONTENTS_SLIME|CONTENTS_LAVA;
	while (ignore)
	{
		tr = gi.trace (from, NULL, NULL, end, ignore, mask);

		if (tr.contents & (CONTENTS_SLIME|CONTENTS_LAVA))
		{
			mask &= ~(CONTENTS_SLIME|CONTENTS_LAVA);
			water = true;
		}
		else
		{
			if ((tr.ent->svflags & SVF_MONSTER) || (tr.ent->client))
				ignore = tr.ent;
			else
				ignore = NULL;

			if ((tr.ent != self) && (tr.ent->takedamage))
				T_Damage (tr.ent, self, self, aimdir, tr.endpos, tr.plane.normal, damage, kick, 0, MOD_RAILGUN);
		}

		VectorCopy (tr.endpos, from);
	}

	// send gun puff / flash
	gi.WriteByte (svc_temp_entity);
	gi.WriteByte (TE_RAILTRAIL);
	gi.WritePosition (start);
	gi.WritePosition (tr.endpos);
	gi.multicast (self->s.origin, MULTICAST_PHS);
//	gi.multicast (start, MULTICAST_PHS);
	if (water)
	{
		gi.WriteByte (svc_temp_entity);
		gi.WriteByte (TE_RAILTRAIL);
		gi.WritePosition (start);
		gi.WritePosition (tr.endpos);
		gi.multicast (tr.endpos, MULTICAST_PHS);
	}

	if (self->client)
		PlayerNoise(self, tr.endpos, PNOISE_IMPACT);
}


/*
=================
fire_bfg
=================
*/
void bfg_explode (edict_t *self)
{
	edict_t	*ent;
	float	points;
	vec3_t	v;
	float	dist;

	if (self->s.frame == 0)
	{
		// the BFG effect
		ent = NULL;
		while ((ent = findradius(ent, self->s.origin, self->dmg_radius)) != NULL)
		{
			if (!ent->takedamage)
				continue;
			if (ent == self->owner)
				continue;
			if (!CanDamage (ent, self))
				continue;
			if (!CanDamage (ent, self->owner))
				continue;

			VectorAdd (ent->mins, ent->maxs, v);
			VectorMA (ent->s.origin, 0.5, v, v);
			VectorSubtract (self->s.origin, v, v);
			dist = VectorLength(v);
			points = self->radius_dmg * (1.0 - sqrt(dist/self->dmg_radius));
			if (ent == self->owner)
				points = points * 0.5;

			gi.WriteByte (svc_temp_entity);
			gi.WriteByte (TE_BFG_EXPLOSION);
			gi.WritePosition (ent->s.origin);
			gi.multicast (ent->s.origin, MULTICAST_PHS);
			T_Damage (ent, self, self->owner, self->velocity, ent->s.origin, vec3_origin, (int)points, 0, DAMAGE_ENERGY, MOD_BFG_EFFECT);
		}
	}

	self->nextthink = level.time + FRAMETIME;
	self->s.frame++;
	if (self->s.frame == 5)
		self->think = G_FreeEdict;
}

void bfg_touch (edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf)
{
	if (other == self->owner)
		return;

	if (surf && (surf->flags & SURF_SKY))
	{
		G_FreeEdict (self);
		return;
	}

	if (self->owner->client)
		PlayerNoise(self->owner, self->s.origin, PNOISE_IMPACT);

	// core explosion - prevents firing it into the wall/floor
	if (other->takedamage)
		T_Damage (other, self, self->owner, self->velocity, self->s.origin, plane->normal, 200, 0, 0, MOD_BFG_BLAST);
	T_RadiusDamage(self, self->owner, 200, other, 100, MOD_BFG_BLAST);

	gi.sound (self, CHAN_VOICE, gi.soundindex ("weapons/bfg__x1b.wav"), 1, ATTN_NORM, 0);
	self->solid = SOLID_NOT;
	self->touch = NULL;
	VectorMA (self->s.origin, -1 * FRAMETIME, self->velocity, self->s.origin);
	VectorClear (self->velocity);
	self->s.modelindex = gi.modelindex ("sprites/s_bfg3.sp2");
	self->s.frame = 0;
	self->s.sound = 0;
	self->s.effects &= ~EF_ANIM_ALLFAST;
	self->think = bfg_explode;
	self->nextthink = level.time + FRAMETIME;
	self->enemy = other;

	gi.WriteByte (svc_temp_entity);
	gi.WriteByte (TE_BFG_BIGEXPLOSION);
	gi.WritePosition (self->s.origin);
	gi.multicast (self->s.origin, MULTICAST_PVS);
}


void bfg_think (edict_t *self)
{
	edict_t	*ent;
	edict_t	*ignore;
	vec3_t	point;
	vec3_t	dir;
	vec3_t	start;
	vec3_t	end;
	int		dmg;
	trace_t	tr;

	if (deathmatch->value)
		dmg = 5;
	else
		dmg = 10;

	ent = NULL;
	while ((ent = findradius(ent, self->s.origin, 256)) != NULL)
	{
		if (ent == self)
			continue;

		if (ent == self->owner)
			continue;

		if (!ent->takedamage)
			continue;

		if (!(ent->svflags & SVF_MONSTER) && (!ent->client) && (strcmp(ent->classname, "misc_explobox") != 0))
			continue;

		VectorMA (ent->absmin, 0.5, ent->size, point);

		VectorSubtract (point, self->s.origin, dir);
		VectorNormalize (dir);

		ignore = self;
		VectorCopy (self->s.origin, start);
		VectorMA (start, 2048, dir, end);
		while(1)
		{
			tr = gi.trace (start, NULL, NULL, end, ignore, CONTENTS_SOLID|CONTENTS_MONSTER|CONTENTS_DEADMONSTER);

			if (!tr.ent)
				break;

			// hurt it if we can
			if ((tr.ent->takedamage) && !(tr.ent->flags & FL_IMMUNE_LASER) && (tr.ent != self->owner))
				T_Damage (tr.ent, self, self->owner, dir, tr.endpos, vec3_origin, dmg, 1, DAMAGE_ENERGY, MOD_BFG_LASER);

			// if we hit something that's not a monster or player we're done
			if (!(tr.ent->svflags & SVF_MONSTER) && (!tr.ent->client))
			{
				gi.WriteByte (svc_temp_entity);
				gi.WriteByte (TE_LASER_SPARKS);
				gi.WriteByte (4);
				gi.WritePosition (tr.endpos);
				gi.WriteDir (tr.plane.normal);
				gi.WriteByte (self->s.skinnum);
				gi.multicast (tr.endpos, MULTICAST_PVS);
				break;
			}

			ignore = tr.ent;
			VectorCopy (tr.endpos, start);
		}

		gi.WriteByte (svc_temp_entity);
		gi.WriteByte (TE_BFG_LASER);
		gi.WritePosition (self->s.origin);
		gi.WritePosition (tr.endpos);
		gi.multicast (self->s.origin, MULTICAST_PHS);
	}

	self->nextthink = level.time + FRAMETIME;
}


void fire_bfg (edict_t *self, vec3_t start, vec3_t dir, int damage, int speed, float damage_radius)
{
	edict_t	*bfg;

	bfg = G_Spawn();
	VectorCopy (start, bfg->s.origin);
	VectorCopy (dir, bfg->movedir);
	vectoangles (dir, bfg->s.angles);
	VectorScale (dir, speed, bfg->velocity);
	bfg->movetype = MOVETYPE_FLYMISSILE;
	bfg->clipmask = MASK_SHOT;
	bfg->solid = SOLID_BBOX;
	bfg->s.effects |= EF_BFG | EF_ANIM_ALLFAST;
	VectorClear (bfg->mins);
	VectorClear (bfg->maxs);
	bfg->s.modelindex = gi.modelindex ("sprites/s_bfg1.sp2");
	bfg->owner = self;
	bfg->touch = bfg_touch;
	bfg->nextthink = level.time + 8000/speed;
	bfg->think = G_FreeEdict;
	bfg->radius_dmg = damage;
	bfg->dmg_radius = damage_radius;
	bfg->classname = "bfg blast";
	bfg->s.sound = gi.soundindex ("weapons/bfg__l1a.wav");

	bfg->think = bfg_think;
	bfg->nextthink = level.time + FRAMETIME;
	bfg->teammaster = bfg;
	bfg->teamchain = NULL;

	if (self->client)
		check_dodge (self, bfg->s.origin, dir, speed);

	gi.linkentity (bfg);
}

/*
=================
Added for my mod
=================
*/

/*
=================
Weapon Modifiers
=================
*/
void ClearWeaponModifiers(weapon_modifiers_t* mods)
{
	int i;

	mods->added_fire_damage = 0;
	mods->added_cold_damage = 0;
	mods->added_lightning_damage = 0;
	mods->greater_added_fire_damage = 0;
	mods->greater_added_cold_damage = 0;
	mods->greater_added_lightning_damage = 0;
	mods->increased_damage = 0;
	mods->greater_increased_damage = 0;
	mods->additional_projectiles = 0;
	mods->greater_additional_projectiles = 0;
	mods->modified_projectile_speed = 0;
	mods->greater_modified_projectile_speed = 0;
	mods->increased_attack_frame = 0;
	mods->inflict_poison = 0;
	mods->greater_inflict_poison = 0;
	mods->inflict_chill = 0;
	mods->greater_inflict_chill = 0;
	mods->inflict_ignite = 0;
	mods->greater_inflict_ignite = 0;
	mods->inflict_shock = 0;
	mods->greater_inflict_shock = 0;
	mods->inflict_sunder = 0;
	mods->greater_inflict_sunder = 0;

	mods->rarity = WEAPON_RARITY_NORMAL;
	mods->modifier_count = 0;

	for (i = 0; i < 4; i++)
	{
		mods->rolled_modifiers[i] = -1;
	}
}

void RollWeaponModifiers(weapon_modifiers_t* mods, weapon_rarity_tier_t rarity)
{
	int modifier_count;
	int modifiers_rolled;
	int modifier;

	ClearWeaponModifiers(mods);
	mods->rarity = rarity;

	if (rarity == WEAPON_RARITY_NORMAL)
	{
		modifier_count = 0;
	}
	else if (rarity == WEAPON_RARITY_MAGIC)
	{
		modifier_count = 2;
	}
	else
	{
		modifier_count = 4;
	}

	modifiers_rolled = 0;

	while (modifiers_rolled < modifier_count)
	{
		modifier = rand() % MODIFIER_COUNT;

		if (HasWeaponModifier(mods, modifier))
		{
			continue;
		}

		SetRandomRolledWeaponModifier(mods, modifier);
		mods->rolled_modifiers[mods->modifier_count] = modifier;
		mods->modifier_count++;
		modifiers_rolled++;
	}
}

void SetRandomRolledWeaponModifier(weapon_modifiers_t* mods, int modifier)
{
	switch (modifier)
	{
	case MODIFIER_ADDED_FIRE_DAMAGE:
		mods->added_fire_damage = 3 + rand() % 8;
		break;
	case MODIFIER_ADDED_COLD_DAMAGE:
		mods->added_cold_damage = 3 + rand() % 8;
		break;
	case MODIFIER_ADDED_LIGHTNING_DAMAGE:
		mods->added_lightning_damage = 3 + rand() % 8;
		break;
	case MODIFIER_GREATER_ADDED_FIRE_DAMAGE:
		mods->greater_added_fire_damage = 11 + rand() % 10;
		break;
	case MODIFIER_GREATER_ADDED_COLD_DAMAGE:
		mods->greater_added_cold_damage = 11 + rand() % 10;
		break;
	case MODIFIER_GREATER_ADDED_LIGHTNING_DAMAGE:
		mods->greater_added_lightning_damage = 11 + rand() % 10;
		break;
	case MODIFIER_INCREASED_DAMAGE:
		mods->increased_damage = 10 + rand() % 21;
		break;
	case MODIFIER_GREATER_INCREASED_DAMAGE:
		mods->greater_increased_damage = 20 + rand() % 31;
		break;
	case MODIFIER_ADDITIONAL_PROJECTILES:
		mods->additional_projectiles = 1;
		break;
	case MODIFIER_GREATER_ADDITIONAL_PROJECTILES:
		mods->greater_additional_projectiles = 2;
		break;
	case MODIFIER_MODIFIED_PROJECTILE_SPEED:
		mods->modified_projectile_speed = (-1 + rand() % 3) * 100;
		break;
	case MODIFIER_GREATER_MODIFIED_PROJECTILE_SPEED:
		mods->greater_modified_projectile_speed = (-3 + rand() % 7) * 100;
		break;
	case MODIFIER_INCREASED_ATTACK_FRAME:
		mods->increased_attack_frame = 1;
		break;
	case MODIFIER_INFLICT_POISON:
		mods->inflict_poison = 15;
		break;
	case MODIFIER_GREATER_INFLICT_POISON:
		mods->greater_inflict_poison = 35;
		break;
	case MODIFIER_INFLICT_CHILL:
		mods->inflict_chill = 15;
		break;
	case MODIFIER_GREATER_INFLICT_CHILL:
		mods->greater_inflict_chill = 35;
		break;
	case MODIFIER_INFLICT_IGNITE:
		mods->inflict_ignite = 15;
		break;
	case MODIFIER_GREATER_INFLICT_IGNITE:
		mods->greater_inflict_ignite = 35;
		break;
	case MODIFIER_INFLICT_SHOCK:
		mods->inflict_shock = 15;
		break;
	case MODIFIER_GREATER_INFLICT_SHOCK:
		mods->greater_inflict_shock = 35;
		break;
	case MODIFIER_INFLICT_SUNDER:
		mods->inflict_sunder = 15;
		break;
	case MODIFIER_GREATER_INFLICT_SUNDER:
		mods->greater_inflict_sunder = 35;
		break;
	}
}

char* GetWeaponBaseName(int weapmodel)
{
	switch (weapmodel)
	{
	case WEAP_BLASTER:
		return "Fireball";
	case WEAP_MACHINEGUN:
		return "Ice Spear";
	case WEAP_ROCKETLAUNCHER:
		return "Eye of Winter";
	case WEAP_RAILGUN:
		return "Scorching Ray";
	case WEAP_BFG:
		return "Spark";
	case WEAP_GRENADES:
		return "Poison Concoction";
	case WEAP_GRENADELAUNCHER:
		return "Explosive Trap";
	case WEAP_SHOTGUN:
		return "Ethereal Knives";
	case WEAP_SUPERSHOTGUN:
		return "Rain of Arrows";
	case WEAP_CHAINGUN:
		return "Forbidden Rite";
	}
}

char* GetModifierPrefixandSuffix(int modifier, qboolean suffix)
{
	switch (modifier)
	{
	case MODIFIER_ADDED_FIRE_DAMAGE:
		return suffix ? " of Embers" : "Kindling";
	case MODIFIER_ADDED_COLD_DAMAGE:
		return suffix ? " of Snowing" : "Shivering";
	case MODIFIER_ADDED_LIGHTNING_DAMAGE:
		return suffix ? " of Crackling" : "Sparking";
	case MODIFIER_INCREASED_DAMAGE:
		return suffix ? " of Serration" : "Deadly";
	case MODIFIER_GREATER_ADDED_FIRE_DAMAGE:
		return suffix ? " of Scorching" : "Volcanic";
	case MODIFIER_GREATER_ADDED_COLD_DAMAGE:
		return suffix ? " of Winter" : "Boreal";
	case MODIFIER_GREATER_ADDED_LIGHTNING_DAMAGE:
		return suffix ? " of Storms" : "Shocking";
	case MODIFIER_GREATER_INCREASED_DAMAGE:
		return suffix ? " of Cruelty" : "Merciless";
	case MODIFIER_ADDITIONAL_PROJECTILES:
		return suffix ? " of Surplus" : "Splitting";
	case MODIFIER_GREATER_ADDITIONAL_PROJECTILES:
		return suffix ? " of Many" : "Shotgunning";
	case MODIFIER_MODIFIED_PROJECTILE_SPEED:
		return suffix ? " of Modification" : "Modified";
	case MODIFIER_GREATER_MODIFIED_PROJECTILE_SPEED:
		return suffix ? " of Chaotic Modification" : "Chaotic";
	case MODIFIER_INCREASED_ATTACK_FRAME:
		return suffix ? " of Mastery" : "Hasted";
	case MODIFIER_INFLICT_POISON:
		return suffix ? " of Venom" : "Venomous";
	case MODIFIER_GREATER_INFLICT_POISON:
		return suffix ? " of Toxins" : "Toxic";
	case MODIFIER_INFLICT_CHILL:
		return suffix ? " of Chilling" : "Chilling";
	case MODIFIER_GREATER_INFLICT_CHILL:
		return suffix ? " of Freezing" : "Freezing";
	case MODIFIER_INFLICT_IGNITE:
		return suffix ? " of Igniting" : "Igniting";
	case MODIFIER_GREATER_INFLICT_IGNITE:
		return suffix ? " of Flaming" : "Flaming";
	case MODIFIER_INFLICT_SHOCK:
		return suffix ? " of Shocking" : "Shocking";
	case MODIFIER_GREATER_INFLICT_SHOCK:
		return suffix ? " of Thundering" : "Thundering";
	case MODIFIER_INFLICT_SUNDER:
		return suffix ? " of Weakening" : "Weakening";
	case MODIFIER_GREATER_INFLICT_SUNDER:
		return suffix ? " of Rending" : "Rending";
	}

	return "";
}

void GetRandomizedWeaponName(gitem_t* item, weapon_modifiers_t* mods, char* output, int output_size)
{
	char* base_name;
	char* prefix;
	char* suffix;

	prefix = "";
	suffix = "";

	base_name = GetWeaponBaseName(item->weapmodel);

	if (mods->rarity == WEAPON_RARITY_NORMAL)
	{
		Com_sprintf(output, output_size, "%s", base_name);
		return;
	}

	prefix = GetModifierPrefixandSuffix(mods->rolled_modifiers[0], false);

	if (mods->rarity == WEAPON_RARITY_MAGIC || mods->rarity == WEAPON_RARITY_RARE)
	{
		suffix = GetModifierPrefixandSuffix(mods->rolled_modifiers[1], true);
	}

	Com_sprintf(output, output_size, "%s %s%s", prefix, base_name, suffix);
}

char* GetModifierName(int modifier)
{
	switch (modifier)
	{
	case MODIFIER_ADDED_FIRE_DAMAGE:
		return "Added Fire Damage";
	case MODIFIER_ADDED_COLD_DAMAGE:
		return "Added Cold Damage";
	case MODIFIER_ADDED_LIGHTNING_DAMAGE:
		return "Added Lightning Damage";
	case MODIFIER_GREATER_ADDED_FIRE_DAMAGE:
		return "Greater Added Fire Damage";
	case MODIFIER_GREATER_ADDED_COLD_DAMAGE:
		return "Greater Added Cold Damage";
	case MODIFIER_GREATER_ADDED_LIGHTNING_DAMAGE:
		return "Greater Added Lightning Damage";
	case MODIFIER_INCREASED_DAMAGE:
		return "Increased Damage";
	case MODIFIER_GREATER_INCREASED_DAMAGE:
		return "Greater Increased Damage";
	case MODIFIER_ADDITIONAL_PROJECTILES:
		return "Additional Projectiles";
	case MODIFIER_GREATER_ADDITIONAL_PROJECTILES:
		return "Greater Additional Projectiles";
	case MODIFIER_MODIFIED_PROJECTILE_SPEED:
		return "Modified Projectile Speed";
	case MODIFIER_GREATER_MODIFIED_PROJECTILE_SPEED:
		return "Greater Modified Projectile Speed";
	case MODIFIER_INCREASED_ATTACK_FRAME:
		return "Increased Attack Frame";
	case MODIFIER_INFLICT_POISON:
		return "Chance To Poison";
	case MODIFIER_GREATER_INFLICT_POISON:
		return "Greater Chance To Poison";
	case MODIFIER_INFLICT_CHILL:
		return "Chance To Chill";
	case MODIFIER_GREATER_INFLICT_CHILL:
		return "Greater Chance To Chill";
	case MODIFIER_INFLICT_IGNITE:
		return "Chance To Ignite";
	case MODIFIER_GREATER_INFLICT_IGNITE:
		return "Greater Chance To Ignite";
	case MODIFIER_INFLICT_SHOCK:
		return "Chance To Shock";
	case MODIFIER_GREATER_INFLICT_SHOCK:
		return "Greater Chance To Shock";
	case MODIFIER_INFLICT_SUNDER:
		return "Chance To SUNDER";
	case MODIFIER_GREATER_INFLICT_SUNDER:
		return "Greater Chance To Sunder";
	}
}

qboolean HasWeaponModifier(weapon_modifiers_t* mods, int modifier)
{
	int i;

	switch (modifier)
	{
	case MODIFIER_ADDED_FIRE_DAMAGE:
		return mods->added_fire_damage > 0;
	case MODIFIER_ADDED_COLD_DAMAGE:
		return mods->added_cold_damage > 0;
	case MODIFIER_ADDED_LIGHTNING_DAMAGE:
		return mods->added_lightning_damage > 0;
	case MODIFIER_GREATER_ADDED_FIRE_DAMAGE:
		return mods->greater_added_fire_damage > 0;
	case MODIFIER_GREATER_ADDED_COLD_DAMAGE:
		return mods->greater_added_cold_damage > 0;
	case MODIFIER_GREATER_ADDED_LIGHTNING_DAMAGE:
		return mods->greater_added_lightning_damage > 0;
	case MODIFIER_INCREASED_DAMAGE:
		return mods->increased_damage > 0;
	case MODIFIER_GREATER_INCREASED_DAMAGE:
		return mods->greater_increased_damage > 0;
	case MODIFIER_ADDITIONAL_PROJECTILES:
		return mods->additional_projectiles > 0;
	case MODIFIER_GREATER_ADDITIONAL_PROJECTILES:
		return mods->greater_additional_projectiles > 0;
	case MODIFIER_MODIFIED_PROJECTILE_SPEED:
		for (i = 0; i < mods->modifier_count; i++)
		{
			if (mods->rolled_modifiers[i] == MODIFIER_MODIFIED_PROJECTILE_SPEED)
			{
				return true;
			}
		}
		return false;
	case MODIFIER_GREATER_MODIFIED_PROJECTILE_SPEED:
		for (i = 0; i < mods->modifier_count; i++)
		{
			if (mods->rolled_modifiers[i] == MODIFIER_GREATER_MODIFIED_PROJECTILE_SPEED)
			{
				return true;
			}
		}
		return false;
	case MODIFIER_INCREASED_ATTACK_FRAME:
		return mods->increased_attack_frame > 0;
	case MODIFIER_INFLICT_POISON:
		return mods->inflict_poison > 0;
	case MODIFIER_GREATER_INFLICT_POISON:
		return mods->greater_inflict_poison > 0;
	case MODIFIER_INFLICT_CHILL:
		return mods->inflict_chill > 0;
	case MODIFIER_GREATER_INFLICT_CHILL:
		return mods->greater_inflict_chill > 0;
	case MODIFIER_INFLICT_IGNITE:
		return mods->inflict_ignite > 0;
	case MODIFIER_GREATER_INFLICT_IGNITE:
		return mods->greater_inflict_ignite > 0;
	case MODIFIER_INFLICT_SHOCK:
		return mods->inflict_shock > 0;
	case MODIFIER_GREATER_INFLICT_SHOCK:
		return mods->greater_inflict_shock > 0;
	case MODIFIER_INFLICT_SUNDER:
		return mods->inflict_sunder > 0;
	case MODIFIER_GREATER_INFLICT_SUNDER:
		return mods->greater_inflict_sunder > 0;
	}


	return false;
}

weapon_rarity_tier_t RollWeaponRarity(void)
{
	int roll;

	roll = rand() % 100;

	if (roll < 30)
	{
		return WEAPON_RARITY_NORMAL;
	}
	else if (roll < 70)
	{
		return WEAPON_RARITY_MAGIC;
	}
	else
	{
		return WEAPON_RARITY_RARE;
	}
}
/*
=================
Elemental Damage
=================
*/
void ClearDamageTotal(damage_total_t* damage)
{
	damage->physical_damage = 0;
	damage->fire_damage = 0;
	damage->cold_damage = 0;
	damage->lightning_damage = 0;
	damage->chaos_damage = 0;
}

damage_total_t SumDamageTotal(int base_damage, damage_types_t base_type, weapon_modifiers_t* mods)
{
	damage_total_t damage;
	float damage_multiplier;
	float total_damage;
	
	ClearDamageTotal(&damage);

	switch (base_type)
	{
	case DAMAGE_TYPE_PHYSICAL:
		damage.physical_damage = base_damage;
		break;
	case DAMAGE_TYPE_FIRE:
		damage.fire_damage = base_damage;
		break;
	case DAMAGE_TYPE_COLD:
		damage.cold_damage = base_damage;
		break;
	case DAMAGE_TYPE_LIGHTNING:
		damage.lightning_damage = base_damage;
		break;
	case DAMAGE_TYPE_CHAOS:
		damage.chaos_damage = base_damage;
		break;
	}

	damage.fire_damage += mods->added_fire_damage;
	damage.fire_damage += mods->greater_added_fire_damage;
	damage.cold_damage += mods->added_cold_damage;
	damage.cold_damage += mods->greater_added_cold_damage;
	damage.lightning_damage += mods->added_lightning_damage;
	damage.lightning_damage += mods->greater_added_lightning_damage;
	damage_multiplier = 1.0f + ((mods->increased_damage + mods->greater_increased_damage) / 100.0f);

	damage.physical_damage *= damage_multiplier;
	damage.fire_damage *= damage_multiplier;
	damage.cold_damage *= damage_multiplier;
	damage.lightning_damage *= damage_multiplier;
	damage.chaos_damage *= damage_multiplier;

	return damage;
}
/*
=================
Weapons & Ailments
=================
*/

/*
=================
Ailments
=================
*/

void InflictPoison(edict_t* targ, edict_t* attacker, weapon_modifiers_t* mods, int inflict_chance)
{
	int poison_chance;
	int inflict_roll;

	poison_chance = inflict_chance;
	poison_chance += mods->inflict_poison + mods->greater_inflict_poison;
	inflict_roll = rand() % 100;

	if (poison_chance >= 100)
	{
		poison_chance = 100;
	}

	if (poison_chance <= 0)
	{
		return;
	}

	if (inflict_roll < poison_chance)
	{
		targ->poison_total_duration = level.time + 7.0f;
		targ->next_poison_damage_instance = level.time + 1.0f;
		targ->poison_damage = 20;
		targ->poison_attacker = attacker;
	}

}

void InflictChill(edict_t* targ, weapon_modifiers_t* mods, int inflict_chance)
{
	int chill_chance;
	int inflict_roll;

	chill_chance = inflict_chance;
	chill_chance += mods->inflict_chill + mods->greater_inflict_chill;
	inflict_roll = rand() % 100;

	if (chill_chance >= 100)
	{
		chill_chance = 100;
	}

	if (chill_chance <= 0)
	{
		return;
	}

	if (inflict_roll < chill_chance)
	{
		targ->chill_total_duration = level.time + 7.0f;
		targ->chill_slow_power = 0.25f;
	}
}

void InflictIgnite(edict_t* targ, edict_t* attacker, weapon_modifiers_t* mods, int inflict_chance)
{
	int ignite_chance;
	int inflict_roll;

	ignite_chance = inflict_chance;
	ignite_chance += mods->inflict_ignite + mods->greater_inflict_ignite;
	inflict_roll = rand() % 100;

	if (ignite_chance >= 100)
	{
		ignite_chance = 100;
	}

	if (ignite_chance <= 0)
	{
		return;
	}

	if (inflict_roll < ignite_chance)
	{
		targ->ignite_total_duration = level.time + 3.0f;
		targ->next_ignite_damage_instance = level.time + 1.0f;
		targ->ignite_damage = 15;
		targ->ignite_attacker = attacker;
	}

}

void InflictShock(edict_t* targ, weapon_modifiers_t* mods, int inflict_chance)
{
	int shock_chance;
	int inflict_roll;

	shock_chance = inflict_chance;
	shock_chance += mods->inflict_shock + mods->greater_inflict_shock;
	inflict_roll = rand() % 100;

	if (shock_chance >= 100)
	{
		shock_chance = 100;
	}

	if (shock_chance <= 0)
	{
		return;
	}

	if (inflict_roll < shock_chance)
	{
		targ->shock_total_duration = level.time + 7.0f;
		targ->shock_power = 1.20f;
	}
}

void InflictSunder(edict_t* targ, weapon_modifiers_t* mods, int inflict_chance)
{
	int sunder_chance;
	int inflict_roll;

	sunder_chance = inflict_chance;
	sunder_chance += mods->inflict_sunder + mods->greater_inflict_sunder;
	inflict_roll = rand() % 100;

	if (sunder_chance >= 100)
	{
		sunder_chance = 100;
	}

	if (sunder_chance <= 0)
	{
		return;
	}

	if (inflict_roll < sunder_chance)
	{
		targ->sunder_total_duration = level.time + 7.0f;
	}
}
/*
=================
fire_explosive_blaster
=================
*/

void explosive_blaster_touch(edict_t* self, edict_t* other, cplane_t* plane, csurface_t* surf)
{
	if (other == self->owner)
		return;

	if (surf && (surf->flags & SURF_SKY))
	{
		G_FreeEdict(self);
		return;
	}

	if (other->takedamage)
	{
		T_TypeDamage(other, self, self->owner, self->velocity, self->s.origin, plane->normal, &self->damage_total, 1, DAMAGE_ENERGY, MOD_BLASTER);
		
		if (other->classname && !strncmp(other->classname, "monster_", 8))
		{
			InflictPoison(other, self->owner, &self->owner->client->pers.weapon_mods[WEAP_BLASTER], 0);
			InflictChill(other, &self->owner->client->pers.weapon_mods[WEAP_BLASTER], 0);
			InflictIgnite(other, self->owner, &self->owner->client->pers.weapon_mods[WEAP_BLASTER], 100);
			InflictShock(other, &self->owner->client->pers.weapon_mods[WEAP_BLASTER], 0);
			InflictSunder(other, &self->owner->client->pers.weapon_mods[WEAP_BLASTER], 0);
		}
	}

	T_RadiusDamage(self, self->owner, self->radius_dmg, other, self->dmg_radius, MOD_G_SPLASH);

	gi.WriteByte(svc_temp_entity);
	gi.WriteByte(TE_ROCKET_EXPLOSION);
	gi.WritePosition(self->s.origin);
	gi.multicast(self->s.origin, MULTICAST_PVS);

	G_FreeEdict(self);
}

void fire_explosive_blaster(edict_t* self, vec3_t start, vec3_t dir, damage_total_t damage, int speed, int effect, qboolean hyper)
{
	edict_t* bolt;
	trace_t	tr;

	VectorNormalize(dir);

	bolt = G_Spawn();
	bolt->svflags = SVF_DEADMONSTER;
	VectorCopy(start, bolt->s.origin);
	VectorCopy(start, bolt->s.old_origin);
	vectoangles(dir, bolt->s.angles);
	VectorScale(dir, speed, bolt->velocity);
	bolt->movetype = MOVETYPE_FLYMISSILE;
	bolt->clipmask = MASK_SHOT;
	bolt->solid = SOLID_BBOX;
	bolt->s.effects |= EF_BFG | EF_ANIM_ALLFAST;
	VectorClear(bolt->mins);
	VectorClear(bolt->maxs);
	bolt->s.modelindex = gi.modelindex("sprites/s_bfg1.sp2");
	bolt->s.sound = gi.soundindex("misc/lasfly.wav");
	bolt->owner = self;
	bolt->touch = explosive_blaster_touch;
	bolt->nextthink = level.time + 2;
	bolt->think = G_FreeEdict;
	bolt->damage_total = damage;
	bolt->radius_dmg = 50;
	bolt->dmg_radius = 120;
	bolt->classname = "bolt";
	if (hyper)
		bolt->spawnflags = 1;
	gi.linkentity(bolt);

	if (self->client)
		check_dodge(self, bolt->s.origin, dir, speed);

	tr = gi.trace(self->s.origin, NULL, NULL, bolt->s.origin, bolt, MASK_SHOT);
	if (tr.fraction < 1.0)
	{
		VectorMA(bolt->s.origin, -10, dir, bolt->s.origin);
		bolt->touch(bolt, tr.ent, NULL, NULL);
	}
}

/*
=================
fire_eye_of_winter
=================
*/

// Copied straight from the original blaster code
void eye_of_winter_shard_touch(edict_t* self, edict_t* other, cplane_t* plane, csurface_t* surf)
{
	int		mod;

	if (other == self->owner)
		return;

	if (surf && (surf->flags & SURF_SKY))
	{
		G_FreeEdict(self);
		return;
	}

	if (self->owner->client)
		PlayerNoise(self->owner, self->s.origin, PNOISE_IMPACT);

	if (other->takedamage)
	{
		if (self->spawnflags & 1)
			mod = MOD_HYPERBLASTER;
		else
			mod = MOD_BLASTER;
		T_Damage(other, self, self->owner, self->velocity, self->s.origin, plane->normal, self->dmg, 1, DAMAGE_ENERGY, mod);
	}
	else
	{
		gi.WriteByte(svc_temp_entity);
		gi.WriteByte(TE_BLASTER);
		gi.WritePosition(self->s.origin);
		if (!plane)
			gi.WriteDir(vec3_origin);
		else
			gi.WriteDir(plane->normal);
		gi.multicast(self->s.origin, MULTICAST_PVS);
	}

	G_FreeEdict(self);
}

void fire_eye_of_winter_shard(edict_t* self, vec3_t start, vec3_t dir, int damage, int speed, int effect, qboolean hyper)
{
	edict_t* bolt;
	trace_t	tr;

	VectorNormalize(dir);

	bolt = G_Spawn();
	bolt->svflags = SVF_DEADMONSTER;
	// yes, I know it looks weird that projectiles are deadmonsters
	// what this means is that when prediction is used against the object
	// (blaster/hyperblaster shots), the player won't be solid clipped against
	// the object.  Right now trying to run into a firing hyperblaster
	// is very jerky since you are predicted 'against' the shots.
	VectorCopy(start, bolt->s.origin);
	VectorCopy(start, bolt->s.old_origin);
	vectoangles(dir, bolt->s.angles);
	VectorScale(dir, speed, bolt->velocity);
	bolt->movetype = MOVETYPE_FLYMISSILE;
	bolt->clipmask = MASK_SHOT;
	bolt->solid = SOLID_BBOX;
	bolt->s.effects |= effect;
	VectorClear(bolt->mins);
	VectorClear(bolt->maxs);
	bolt->s.modelindex = gi.modelindex("models/objects/laser/tris.md2");
	bolt->s.sound = gi.soundindex("misc/lasfly.wav");
	bolt->owner = self;
	bolt->touch = eye_of_winter_shard_touch;
	bolt->nextthink = level.time + 2;
	bolt->think = G_FreeEdict;
	bolt->dmg = damage;
	bolt->classname = "shard";
	if (hyper)
		bolt->spawnflags = 1;
	gi.linkentity(bolt);

	if (self->client)
		check_dodge(self, bolt->s.origin, dir, speed);

	tr = gi.trace(self->s.origin, NULL, NULL, bolt->s.origin, bolt, MASK_SHOT);
	if (tr.fraction < 1.0)
	{
		VectorMA(bolt->s.origin, -10, dir, bolt->s.origin);
		bolt->touch(bolt, tr.ent, NULL, NULL);
	}
}

void eye_of_winter_touch(edict_t* self, edict_t* other, cplane_t* plane, csurface_t* surf)
{
	if (other == self->owner)
	{
		return;
	}

	if (surf && (surf->flags & SURF_SKY))
	{
		G_FreeEdict(self);
		return;
	}

	if (other->takedamage)
	{
		T_TypeDamage(other, self, self->owner, self->velocity, self->s.origin, plane->normal, &self->damage_total, 0, DAMAGE_ENERGY, MOD_BLASTER);

		if (other->classname && !strncmp(other->classname, "monster_", 8))
		{
			InflictPoison(other, self->owner, &self->owner->client->pers.weapon_mods[WEAP_ROCKETLAUNCHER], 0);
			InflictChill(other, &self->owner->client->pers.weapon_mods[WEAP_ROCKETLAUNCHER], 100);
			InflictIgnite(other, self->owner, &self->owner->client->pers.weapon_mods[WEAP_ROCKETLAUNCHER], 0);
			InflictShock(other, &self->owner->client->pers.weapon_mods[WEAP_ROCKETLAUNCHER], 0);
			InflictSunder(other, &self->owner->client->pers.weapon_mods[WEAP_ROCKETLAUNCHER], 0);
		}
	}

	gi.WriteByte(svc_temp_entity);
	gi.WriteByte(TE_BLASTER);
	gi.WritePosition(self->s.origin);
	if (plane)
		gi.WriteDir(plane->normal);
	else
		gi.WriteDir(vec3_origin);
	gi.multicast(self->s.origin, MULTICAST_PVS);

	G_FreeEdict(self);
}

void eye_of_winter_think(edict_t* self)
{
	vec3_t angles;
	vec3_t shard_direction;

	if (level.time >= self->timestamp)
	{
		G_FreeEdict(self);
		return;
	}

	VectorClear(angles);
	angles[YAW] = self->angle;
	AngleVectors(angles, shard_direction, NULL, NULL);

	fire_eye_of_winter_shard(self->owner, self->s.origin, shard_direction, 10, 400, EF_BLASTER, false);

	self->angle += 45;

	if (self->angle >= 360)
	{
		self->angle -= 360;
	}

	self->nextthink = level.time + 0.1f;
}

void fire_eye_of_winter(edict_t* self, vec3_t start, vec3_t dir, damage_total_t damage, int speed)
{
	edict_t* projectile;
	projectile = G_Spawn();

	VectorCopy(start, projectile->s.origin);
	VectorCopy(dir, projectile->movedir);
	vectoangles(dir, projectile->s.angles);
	VectorScale(dir, speed, projectile->velocity);
	projectile->movetype = MOVETYPE_FLYMISSILE;
	projectile->clipmask = MASK_SHOT;
	projectile->solid = SOLID_BBOX;
	//projectile->s.effects |= EF_BFG | EF_ANIM_ALLFAST;
	VectorClear(projectile->mins);
	VectorClear(projectile->maxs);
	projectile->s.modelindex = gi.modelindex("sprites/s_bfg1.sp2");
	projectile->owner = self;
	projectile->touch = eye_of_winter_touch;
	projectile->timestamp = level.time + 3.0f;
	projectile->angle = 0;
	projectile->nextthink = level.time + 0.1f;
	projectile->think = eye_of_winter_think;
	projectile->damage_total = damage;
	projectile->classname = "eye of winter";

	gi.linkentity(projectile);

}

/*
=================
fire_ice_spear
=================
*/

void ice_spear_pierce(edict_t* self)
{
	self->solid = SOLID_BBOX;

	VectorScale(self->movedir, 1000, self->velocity);
	gi.linkentity(self);

	self->think = G_FreeEdict;
	self->nextthink = level.time + 4.0f;
}

void ice_spear_touch(edict_t* self, edict_t* other, cplane_t* plane, csurface_t* surf)
{
	if (other == self->owner)
	{
		return;
	}

	if (surf && (surf->flags & SURF_SKY))
	{
		G_FreeEdict(self);
		return;
	}

	if (other->takedamage)
	{
		T_TypeDamage(other, self, self->owner, self->velocity, self->s.origin, plane->normal, &self->damage_total, 0, DAMAGE_ENERGY, MOD_BLASTER);
		
		if (other->classname && !strncmp(other->classname, "monster_", 8))
		{
			InflictPoison(other, self->owner, &self->owner->client->pers.weapon_mods[WEAP_MACHINEGUN], 0);
			InflictChill(other, &self->owner->client->pers.weapon_mods[WEAP_MACHINEGUN], 100);
			InflictIgnite(other, self->owner, &self->owner->client->pers.weapon_mods[WEAP_MACHINEGUN], 0);
			InflictShock(other, &self->owner->client->pers.weapon_mods[WEAP_MACHINEGUN], 0);
			InflictSunder(other, &self->owner->client->pers.weapon_mods[WEAP_MACHINEGUN], 0);
		}

		if (self->count == 1)
		{
			self->solid = SOLID_NOT;
			VectorScale(self->movedir, 1000, self->velocity);
			self->think = ice_spear_pierce;
			self->nextthink = level.time + FRAMETIME;
			gi.linkentity(self);
			return;
		}
	}

	G_FreeEdict(self);
}

void ice_spear_boosted(edict_t* self)
{
	self->count = 1;
	VectorScale(self->movedir, 1000, self->velocity);

	self->think = G_FreeEdict;
	self->nextthink = level.time + 4.0f;
}

void fire_ice_spear(edict_t* self, vec3_t start, vec3_t dir, damage_total_t damage, int speed)
{
	edict_t* projectile;
	VectorNormalize(dir);
	projectile = G_Spawn();
	projectile->svflags = SVF_DEADMONSTER;
	VectorCopy(start, projectile->s.origin);
	VectorCopy(dir, projectile->movedir);
	vectoangles(dir, projectile->s.angles);
	VectorScale(dir, speed, projectile->velocity);
	projectile->movetype = MOVETYPE_FLYMISSILE;
	projectile->clipmask = MASK_SHOT;
	projectile->solid = SOLID_BBOX;
	VectorClear(projectile->mins);
	VectorClear(projectile->maxs);
	projectile->s.modelindex = gi.modelindex("models/objects/laser/tris.md2");
	projectile->s.effects |= EF_DOUBLE;
	projectile->s.effects |= EF_GRENADE;
	projectile->owner = self;
	projectile->touch = ice_spear_touch;
	projectile->damage_total = damage;
	projectile->speed = speed;
	projectile->count = 0;
	projectile->nextthink = level.time + 0.8f;
	projectile->think = ice_spear_boosted;
	projectile->classname = "ice spear";

	gi.linkentity(projectile);

}

/*
=================
fire_scorching_ray
=================
*/
void fire_scorching_ray(edict_t* self, vec3_t start, vec3_t dir, damage_total_t damage)
{
	vec3_t	end;
	trace_t	tr;

	VectorMA(start, 8192, dir, end);
	tr = gi.trace(start, NULL, NULL, end, self, MASK_SHOT);

	if (tr.ent && tr.ent->takedamage)
	{
		T_TypeDamage(tr.ent, self, self, dir, tr.endpos, tr.plane.normal, &damage, 0, DAMAGE_ENERGY, MOD_BLASTER);

		if (tr.ent->classname && !strncmp(tr.ent->classname, "monster_", 8))
		{
			InflictPoison(tr.ent, self, &self->client->pers.weapon_mods[WEAP_RAILGUN], 0);
			InflictChill(tr.ent, &self->client->pers.weapon_mods[WEAP_RAILGUN], 0);
			InflictIgnite(tr.ent, self, &self->client->pers.weapon_mods[WEAP_RAILGUN], 100);
			InflictShock(tr.ent, &self->client->pers.weapon_mods[WEAP_RAILGUN], 0);
			InflictSunder(tr.ent, &self->client->pers.weapon_mods[WEAP_RAILGUN], 0);
		}
	}

	gi.WriteByte(svc_temp_entity);
	gi.WriteByte(TE_BFG_LASER);
	gi.WritePosition(start);
	gi.WritePosition(tr.endpos);
	gi.multicast(self->s.origin, MULTICAST_PHS);

	gi.WriteByte(svc_temp_entity);
	gi.WriteByte(TE_BFG_EXPLOSION);
	gi.WritePosition(tr.endpos);
	gi.multicast(self->s.origin, MULTICAST_PHS);

}

/*
=================
fire_spark
=================
*/

void spark_touch(edict_t* self, edict_t* other, cplane_t* plane, csurface_t* surf)
{
	if (other == self->owner)
		return;

	if (surf && (surf->flags & SURF_SKY))
	{
		G_FreeEdict(self);
		return;
	}

	if (other->takedamage)
	{
		T_TypeDamage(other, self, self->owner, self->velocity, self->s.origin, plane->normal, &self->damage_total, 0, DAMAGE_ENERGY, MOD_BLASTER);
		
		if (other->classname && !strncmp(other->classname, "monster_", 8))
		{
			InflictPoison(other, self->owner, &self->owner->client->pers.weapon_mods[WEAP_BFG], 0);
			InflictChill(other, &self->owner->client->pers.weapon_mods[WEAP_BFG], 0);
			InflictIgnite(other, self->owner, &self->owner->client->pers.weapon_mods[WEAP_BFG], 0);
			InflictShock(other, &self->owner->client->pers.weapon_mods[WEAP_BFG], 100);
			InflictSunder(other, &self->owner->client->pers.weapon_mods[WEAP_BFG], 0);
		}

		G_FreeEdict(self);
		return;
	}

	gi.WriteByte(svc_temp_entity);
	gi.WriteByte(TE_EXPLOSION1);
	gi.WritePosition(self->s.origin);
	gi.multicast(self->s.origin, MULTICAST_PHS);

	G_FreeEdict(self);

}

void spark_think(edict_t* self)
{
	vec3_t angles;
	vec3_t random_direction;

	if (level.time >= self->delay)
	{
		G_FreeEdict(self);
		return;
	}

	if (level.time >= self->timestamp)
	{
		vectoangles(self->velocity, angles);
		angles[YAW] += crandom() * 45;

		AngleVectors(angles, random_direction, NULL, NULL);
		VectorCopy(random_direction, self->movedir);
		VectorScale(random_direction, self->speed, self->velocity);
		vectoangles(random_direction, self->s.angles);
	}

	self->nextthink = level.time + 0.1f;
}

void fire_spark(edict_t* self, vec3_t start, vec3_t dir, damage_total_t damage, int speed)
{
	edict_t* spark;
	
	VectorNormalize(dir);
	spark = G_Spawn();
	spark->svflags = SVF_DEADMONSTER;
	VectorCopy(start, spark->s.origin);
	VectorCopy(start, spark->s.old_origin);
	VectorCopy(dir, spark->movedir);
	vectoangles(dir, spark->s.angles);
	VectorScale(dir, speed, spark->velocity);
	spark->movetype = MOVETYPE_FLYMISSILE;
	spark->clipmask = MASK_SHOT;
	spark->solid = SOLID_BBOX;
	VectorClear(spark->mins);
	VectorClear(spark->maxs);
	spark->s.modelindex = gi.modelindex("sprites/s_bfg1.sp2");
	spark->s.sound = gi.soundindex("misc/lasfly.wav");
	spark->s.effects |= EF_SPHERETRANS;
	spark->s.effects |= EF_TELEPORTER;
	spark->s.effects |= EF_FLAG2;
	spark->owner = self;
	spark->touch = spark_touch;
	spark->damage_total = damage;
	spark->speed = speed;
	spark->timestamp = level.time + 0.3f;
	spark->delay = level.time + 4.0f;
	spark->think = spark_think;
	spark->nextthink = level.time + 0.1f;
	spark->classname = "spark";
	gi.linkentity(spark);

}

/*
=================
fire_poison_concoction
=================
*/

void poison_concoction_think(edict_t* self)
{
	edict_t* ent = NULL;

	if (level.time >= self->delay)
	{
		G_FreeEdict(self);
		return;
	}

	while ((ent = findradius(ent, self->s.origin, 100)) != NULL)
	{
		if (ent == self)
			continue;

		if (ent == self->owner)
			continue;

		if (!ent->takedamage)
			continue;

		if (!ent->classname)
			continue;

		if (strncmp(ent->classname, "monster_", 8) != 0)
			continue;

		InflictPoison(ent, self->owner, &self->owner->client->pers.weapon_mods[WEAP_GRENADES], 100);
	}

	gi.WriteByte(svc_temp_entity);
	gi.WriteByte(TE_ROCKET_EXPLOSION);
	gi.WritePosition(self->s.origin);
	gi.multicast(self->s.origin, MULTICAST_PVS);

	self->nextthink = level.time + 0.25f;

}

void poison_concoction_touch(edict_t* ent, edict_t* other, cplane_t* plane, csurface_t* surf)
{
	edict_t* targ = NULL;

	if (other == ent->owner)
		return;

	if (surf && (surf->flags & SURF_SKY))
	{
		G_FreeEdict(ent);
		return;
	}

	while ((targ = findradius(targ, ent->s.origin, ent->dmg_radius)) != NULL)
	{
		if (ent == targ)
			continue;

		if (targ == ent->owner)
			continue;

		if (!targ->takedamage)
			continue;

		if (!targ->classname)
			continue;

		if (strncmp(targ->classname, "monster_", 8) != 0)
			continue;

		T_TypeDamage(targ, ent, ent->owner, vec3_origin, targ->s.origin, vec3_origin, &ent->damage_total, 0, DAMAGE_RADIUS, MOD_EXPLOSIVE);
		InflictChill(targ, &ent->owner->client->pers.weapon_mods[WEAP_GRENADES], 0);
		InflictIgnite(targ, ent->owner, &ent->owner->client->pers.weapon_mods[WEAP_GRENADES], 0);
		InflictShock(targ, &ent->owner->client->pers.weapon_mods[WEAP_GRENADES], 0);
		InflictSunder(targ, &ent->owner->client->pers.weapon_mods[WEAP_GRENADES], 0);
	}

	ent->movetype = MOVETYPE_NONE;
	VectorClear(ent->velocity);
	VectorClear(ent->avelocity);
	ent->solid = SOLID_NOT;
	ent->delay = level.time + 4.0f;
	ent->think = poison_concoction_think;
	ent->nextthink = level.time + 0.1f;

	gi.linkentity(ent);
}

void fire_poison_concoction(edict_t* self, vec3_t start, vec3_t aimdir, damage_total_t damage, int speed, float timer, float damage_radius)
{
	edict_t* grenade;
	vec3_t	dir;
	vec3_t	forward, right, up;

	vectoangles(aimdir, dir);
	AngleVectors(dir, forward, right, up);

	grenade = G_Spawn();
	VectorCopy(start, grenade->s.origin);
	VectorScale(aimdir, speed, grenade->velocity);
	VectorMA(grenade->velocity, 200 + crandom() * 10.0, up, grenade->velocity);
	VectorMA(grenade->velocity, crandom() * 10.0, right, grenade->velocity);
	//VectorMA(grenade->velocity, 400, forward, grenade->velocity);
	VectorSet(grenade->avelocity, 300, 300, 300);
	grenade->movetype = MOVETYPE_BOUNCE;
	grenade->clipmask = MASK_SHOT;
	grenade->solid = SOLID_BBOX;
	grenade->s.effects |= EF_GRENADE;
	VectorClear(grenade->mins);
	VectorClear(grenade->maxs);
	grenade->s.modelindex = gi.modelindex("models/objects/grenade/tris.md2");
	grenade->owner = self;
	grenade->touch = poison_concoction_touch;
	grenade->damage_total = damage;
	grenade->dmg_radius = damage_radius;
	grenade->think = G_FreeEdict;
	grenade->classname = "grenade";

	gi.linkentity(grenade);
}

/*
=================
fire_explosive_trap
=================
*/

void explosive_trap_explode(edict_t* trap)
{
	edict_t* enemy;

	if (!trap->owner || !trap->owner->client)
	{
		G_FreeEdict(trap);
		return;
	}

	enemy = NULL;

	while ((enemy = findradius(enemy, trap->s.origin, 160.0f)) != NULL)
	{
		if (!enemy->classname)
			continue;

		if (!enemy->takedamage)
			continue;

		if (strncmp(enemy->classname, "monster_", 8) != 0)
			continue;

		if (enemy->health <= 0)
			continue;

		T_TypeDamage(enemy, trap, trap->owner, vec3_origin, enemy->s.origin, vec3_origin, &trap->damage_total, 0, DAMAGE_RADIUS, MOD_EXPLOSIVE);
		InflictPoison(enemy, trap->owner, &trap->owner->client->pers.weapon_mods[WEAP_GRENADELAUNCHER], 0);
		InflictChill(enemy, &trap->owner->client->pers.weapon_mods[WEAP_GRENADELAUNCHER], 0);
		InflictIgnite(enemy, trap->owner, &trap->owner->client->pers.weapon_mods[WEAP_GRENADELAUNCHER], 100);
		InflictShock(enemy, &trap->owner->client->pers.weapon_mods[WEAP_GRENADELAUNCHER], 0);
		InflictSunder(enemy, &trap->owner->client->pers.weapon_mods[WEAP_GRENADELAUNCHER], 0);
	}

	gi.WriteByte(svc_temp_entity);
	gi.WriteByte(TE_ROCKET_EXPLOSION);
	gi.WritePosition(trap->s.origin);
	gi.multicast(trap->s.origin, MULTICAST_PVS);

	G_FreeEdict(trap);
}

void explosive_trap_think(edict_t* trap)
{
	edict_t* enemy;

	if (level.time >= trap->trap_expire_time)
	{
		G_FreeEdict(trap);
		return;
	}

	if (level.time < trap->trap_arming_time)
	{
		trap->nextthink = level.time + 0.1f;
		return;
	}

	enemy = NULL;

	while ((enemy = findradius(enemy, trap->s.origin, 120.0f)) != NULL)
	{
		if (!enemy->classname)
			continue;

		if (!enemy->takedamage)
			continue;

		if (strncmp(enemy->classname, "monster_", 8) != 0)
			continue;

		if (enemy->health <= 0)
			continue;

		explosive_trap_explode(trap);
		return;
	}

	trap->nextthink = level.time + 0.1f;
}

void explosive_trap_touch(edict_t* trap, edict_t* other, cplane_t* plane, csurface_t* surf)
{
	if (other == trap->owner)
		return;

	if (surf && (surf->flags & SURF_SKY))
	{
		G_FreeEdict(trap);
		return;
	}
}

void fire_explosive_trap(edict_t* self, vec3_t start, vec3_t aimdir, damage_total_t damage, int speed)
{
	edict_t* trap;
	vec3_t	dir;
	vec3_t	forward, right, up;

	vectoangles(aimdir, dir);
	AngleVectors(dir, forward, right, up);

	trap = G_Spawn();
	VectorCopy(start, trap->s.origin);
	VectorScale(aimdir, speed, trap->velocity);
	VectorMA(trap->velocity, 200 + crandom() * 10.0, up, trap->velocity);
	VectorMA(trap->velocity, crandom() * 10.0, right, trap->velocity);
	VectorSet(trap->avelocity, 300, 300, 300);
	trap->movetype = MOVETYPE_BOUNCE;
	trap->clipmask = MASK_SHOT;
	trap->solid = SOLID_BBOX;
	trap->s.effects |= EF_GRENADE;
	trap->s.effects |= EF_ROTATE;
	VectorClear(trap->mins);
	VectorClear(trap->maxs);
	trap->s.modelindex = gi.modelindex("models/objects/grenade/tris.md2");
	trap->owner = self;
	trap->touch = explosive_trap_touch;
	trap->damage_total = damage;
	trap->classname = "mine";
	trap->trap_arming_time = level.time + 2.25f;
	trap->trap_expire_time = level.time + 10.0f;
	trap->think = explosive_trap_think;
	trap->nextthink = level.time + 0.1f;
	gi.linkentity(trap);
}

/*
=================
fire_ethereal_knives
=================
*/

void ethereal_knives_touch(edict_t* self, edict_t* other, cplane_t* plane, csurface_t* surf)
{
	if (other == self->owner)
		return;

	if (surf && (surf->flags & SURF_SKY))
	{
		G_FreeEdict(self);
		return;
	}

	if (other->takedamage)
	{
		T_TypeDamage(other, self, self->owner, self->velocity, self->s.origin, plane->normal, &self->damage_total, 0, DAMAGE_ENERGY, MOD_BLASTER);

		if (other->classname && !strncmp(other->classname, "monster_", 8))
		{
			InflictPoison(other, self->owner, &self->owner->client->pers.weapon_mods[WEAP_SHOTGUN], 0);
			InflictChill(other, &self->owner->client->pers.weapon_mods[WEAP_SHOTGUN], 0);
			InflictIgnite(other, self->owner, &self->owner->client->pers.weapon_mods[WEAP_SHOTGUN], 0);
			InflictShock(other, &self->owner->client->pers.weapon_mods[WEAP_SHOTGUN], 0);
			InflictSunder(other, &self->owner->client->pers.weapon_mods[WEAP_SHOTGUN], 100);
		}
	}
	else
	{
		gi.WriteByte(svc_temp_entity);
		gi.WriteByte(TE_BLASTER);
		gi.WritePosition(self->s.origin);

		if (!plane)
			gi.WriteDir(vec3_origin);
		else
			gi.WriteDir(plane->normal);
		gi.multicast(self->s.origin, MULTICAST_PVS);
	}

	G_FreeEdict(self);
}

void fire_ethereal_knives(edict_t* self, vec3_t start, vec3_t dir, damage_total_t damage, int speed)
{
	edict_t* knife;
	trace_t tr;

	VectorNormalize(dir);

	knife = G_Spawn();
	knife->svflags = SVF_DEADMONSTER;
	// yes, I know it looks weird that projectiles are deadmonsters
	// what this means is that when prediction is used against the object
	// (blaster/hyperblaster shots), the player won't be solid clipped against
	// the object.  Right now trying to run into a firing hyperblaster
	// is very jerky since you are predicted 'against' the shots.
	VectorCopy(start, knife->s.origin);
	VectorCopy(start, knife->s.old_origin);
	vectoangles(dir, knife->s.angles);
	VectorScale(dir, speed, knife->velocity);
	knife->movetype = MOVETYPE_FLYMISSILE;
	knife->clipmask = MASK_SHOT;
	knife->solid = SOLID_BBOX;
	knife->s.effects |= EF_BLASTER;
	knife->s.effects |= EF_ROCKET;
	VectorClear(knife->mins);
	VectorClear(knife->maxs);
	knife->s.modelindex = gi.modelindex("models/objects/laser/tris.md2");
	knife->s.sound = gi.soundindex("misc/lasfly.wav");
	knife->owner = self;
	knife->touch = ethereal_knives_touch;
	knife->damage_total = damage;
	knife->nextthink = level.time + 2.0f;
	knife->classname = "knife";
	knife->think = G_FreeEdict;
	gi.linkentity(knife);

	tr = gi.trace(self->s.origin, NULL, NULL, knife->s.origin, knife, MASK_SHOT);

	if (tr.fraction < 1.0f)
	{
		VectorMA(knife->s.origin, -10, dir, knife->s.origin);
		knife->touch(knife, tr.ent, NULL, NULL);
	}
}

/*
=================
fire_arrow_rain
=================
*/
void arrow_rain_touch(edict_t* self, edict_t* other, cplane_t* plane, csurface_t* surf)
{
	if (other == self->owner)
		return;

	if (surf && (surf->flags & SURF_SKY))
	{
		G_FreeEdict(self);
		return;
	}

	if (other->takedamage)
	{
		T_TypeDamage(other, self, self->owner, self->velocity, self->s.origin, plane ? plane->normal : vec3_origin, &self->damage_total, 0, DAMAGE_ENERGY, MOD_BLASTER);

		if (other->classname && !strncmp(other->classname, "monster_", 8))
		{
			InflictPoison(other, self->owner, &self->owner->client->pers.weapon_mods[WEAP_SUPERSHOTGUN], 0);
			InflictChill(other, &self->owner->client->pers.weapon_mods[WEAP_SUPERSHOTGUN], 0);
			InflictIgnite(other, self->owner, &self->owner->client->pers.weapon_mods[WEAP_SUPERSHOTGUN], 0);
			InflictShock(other, &self->owner->client->pers.weapon_mods[WEAP_SUPERSHOTGUN], 0);
			InflictSunder(other, &self->owner->client->pers.weapon_mods[WEAP_SUPERSHOTGUN], 100);
		}
	}

	gi.WriteByte(svc_temp_entity);
	gi.WriteByte(TE_GRENADE_EXPLOSION);
	gi.WritePosition(self->s.origin);
	gi.multicast(self->s.origin, MULTICAST_PVS);

	G_FreeEdict(self);

}


void fire_arrow_rain(edict_t* self, vec3_t start, damage_total_t damage, int speed)
{
	edict_t* arrow;
	vec3_t dir;

	arrow = G_Spawn();
	VectorSet(dir, 0, 0, -1);
	VectorCopy(start, arrow->s.origin);
	VectorCopy(start, arrow->s.old_origin);
	vectoangles(dir, arrow->s.angles);
	VectorScale(dir, speed, arrow->velocity);
	arrow->movetype = MOVETYPE_FLYMISSILE;
	arrow->clipmask = MASK_SHOT;
	arrow->solid = SOLID_BBOX;
	VectorClear(arrow->mins);
	VectorClear(arrow->maxs);
	arrow->s.modelindex = gi.modelindex("models/objects/laser/tris.md2");
	arrow->s.effects |= EF_BLASTER;
	arrow->owner = self;
	arrow->touch = arrow_rain_touch;
	arrow->damage_total = damage;
	arrow->think = G_FreeEdict;
	arrow->nextthink = level.time + 3.0f;
	arrow->classname = "rain_arrow";

	gi.linkentity(arrow);
}

/*
=================
fire_forbidden_rite
=================
*/

void forbidden_rite_touch(edict_t* ent, edict_t* other, cplane_t* plane, csurface_t* surf)
{
	edict_t* targ = NULL;

	if (other == ent->owner)
		return;

	if (surf && (surf->flags & SURF_SKY))
	{
		G_FreeEdict(ent);
		return;
	}

	while ((targ = findradius(targ, ent->s.origin, ent->dmg_radius)) != NULL)
	{
		if (ent == targ)
			continue;

		if (targ == ent->owner)
			continue;

		if (!targ->takedamage)
			continue;

		if (!targ->classname)
			continue;

		if (strncmp(targ->classname, "monster_", 8) != 0)
			continue;

		T_TypeDamage(targ, ent, ent->owner, vec3_origin, targ->s.origin, vec3_origin, &ent->damage_total, 0, DAMAGE_RADIUS, MOD_EXPLOSIVE);
		InflictPoison(ent, ent->owner, &ent->owner->client->pers.weapon_mods[WEAP_CHAINGUN], 100);
		InflictChill(targ, &ent->owner->client->pers.weapon_mods[WEAP_CHAINGUN], 0);
		InflictIgnite(targ, ent->owner, &ent->owner->client->pers.weapon_mods[WEAP_CHAINGUN], 0);
		InflictShock(targ, &ent->owner->client->pers.weapon_mods[WEAP_CHAINGUN], 0);
		InflictSunder(targ, &ent->owner->client->pers.weapon_mods[WEAP_CHAINGUN], 0);
	}


	gi.WriteByte(svc_temp_entity);
	gi.WriteByte(TE_BFG_EXPLOSION);
	gi.WritePosition(ent->s.origin);
	gi.multicast(ent->s.origin, MULTICAST_PVS);

	gi.linkentity(ent);
}

void fire_forbidden_rite(edict_t* self, vec3_t start, vec3_t aimdir, damage_total_t damage, int speed, float damage_radius)
{
	edict_t* projectile;
	vec3_t	dir;
	vec3_t	forward, right, up;

	vectoangles(aimdir, dir);
	AngleVectors(dir, forward, right, up);

	projectile = G_Spawn();
	VectorCopy(start, projectile->s.origin);
	VectorScale(aimdir, speed, projectile->velocity);
	VectorMA(projectile->velocity, 200 + crandom() * 10.0, up, projectile->velocity);
	VectorMA(projectile->velocity, crandom() * 10.0, right, projectile->velocity);
	VectorSet(projectile->avelocity, 300, 300, 300);
	projectile->movetype = MOVETYPE_BOUNCE;
	projectile->clipmask = MASK_SHOT;
	projectile->solid = SOLID_BBOX;
	VectorClear(projectile->mins);
	VectorClear(projectile->maxs);
	projectile->s.modelindex = gi.modelindex("models/objects/grenade/tris.md2");
	projectile->s.effects |= EF_TRACKERTRAIL;
	projectile->owner = self;
	projectile->touch = forbidden_rite_touch;
	projectile->damage_total = damage;
	projectile->dmg_radius = damage_radius;
	projectile->think = G_FreeEdict;
	projectile->nextthink = level.time + 1.5f;
	projectile->classname = "chaos_proj";
	gi.linkentity(projectile);
}