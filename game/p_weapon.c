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
// g_weapon.c

#include "g_local.h"
#include "m_player.h"


static qboolean	is_quad;
static byte		is_silenced;


void weapon_grenade_fire (edict_t *ent, qboolean held);


static void P_ProjectSource (gclient_t *client, vec3_t point, vec3_t distance, vec3_t forward, vec3_t right, vec3_t result)
{
	vec3_t	_distance;

	VectorCopy (distance, _distance);
	if (client->pers.hand == LEFT_HANDED)
		_distance[1] *= -1;
	else if (client->pers.hand == CENTER_HANDED)
		_distance[1] = 0;
	G_ProjectSource (point, _distance, forward, right, result);
}


/*
===============
PlayerNoise

Each player can have two noise objects associated with it:
a personal noise (jumping, pain, weapon firing), and a weapon
target noise (bullet wall impacts)

Monsters that don't directly see the player can move
to a noise in hopes of seeing the player from there.
===============
*/
void PlayerNoise(edict_t *who, vec3_t where, int type)
{
	edict_t		*noise;

	if (type == PNOISE_WEAPON)
	{
		if (who->client->silencer_shots)
		{
			who->client->silencer_shots--;
			return;
		}
	}

	if (deathmatch->value)
		return;

	if (who->flags & FL_NOTARGET)
		return;


	if (!who->mynoise)
	{
		noise = G_Spawn();
		noise->classname = "player_noise";
		VectorSet (noise->mins, -8, -8, -8);
		VectorSet (noise->maxs, 8, 8, 8);
		noise->owner = who;
		noise->svflags = SVF_NOCLIENT;
		who->mynoise = noise;

		noise = G_Spawn();
		noise->classname = "player_noise";
		VectorSet (noise->mins, -8, -8, -8);
		VectorSet (noise->maxs, 8, 8, 8);
		noise->owner = who;
		noise->svflags = SVF_NOCLIENT;
		who->mynoise2 = noise;
	}

	if (type == PNOISE_SELF || type == PNOISE_WEAPON)
	{
		noise = who->mynoise;
		level.sound_entity = noise;
		level.sound_entity_framenum = level.framenum;
	}
	else // type == PNOISE_IMPACT
	{
		noise = who->mynoise2;
		level.sound2_entity = noise;
		level.sound2_entity_framenum = level.framenum;
	}

	VectorCopy (where, noise->s.origin);
	VectorSubtract (where, noise->maxs, noise->absmin);
	VectorAdd (where, noise->maxs, noise->absmax);
	noise->teleport_time = level.time;
	gi.linkentity (noise);
}


qboolean Pickup_Weapon (edict_t *ent, edict_t *other)
{
	int			index;
	gitem_t		*ammo;
	int i;

	index = ITEM_INDEX(ent->item);

	if ( ( ((int)(dmflags->value) & DF_WEAPONS_STAY) || coop->value) 
		&& other->client->pers.inventory[index])
	{
		if (!(ent->spawnflags & (DROPPED_ITEM | DROPPED_PLAYER_ITEM) ) )
			return false;	// leave the weapon for others to pickup
	}

	other->client->pers.inventory[index]++;

	if (ent->spawnflags & DROPPED_ITEM)
	{

		other->client->pers.inventory[index] = 1;
		other->client->pers.weapon_mods[ent->item->weapmodel] = ent->weapon_mods;

		if (ent->item->ammo)
		{
			ammo = FindItem(ent->item->ammo);

			if (ammo)
			{
				Add_Ammo(other, ammo, ammo->quantity);
			}
		}
	}
	else
	{
		other->client->pers.inventory[index]++;
	}

	if (!(ent->spawnflags & DROPPED_ITEM) )
	{
		// give them some ammo with it
		ammo = FindItem (ent->item->ammo);
		if ( (int)dmflags->value & DF_INFINITE_AMMO )
			Add_Ammo (other, ammo, 1000);
		else
			Add_Ammo (other, ammo, ammo->quantity);

		if (! (ent->spawnflags & DROPPED_PLAYER_ITEM) )
		{
			if (deathmatch->value)
			{
				if ((int)(dmflags->value) & DF_WEAPONS_STAY)
					ent->flags |= FL_RESPAWN;
				else
					SetRespawn (ent, 30);
			}
			if (coop->value)
				ent->flags |= FL_RESPAWN;
		}
	}

	if (other->client->pers.weapon != ent->item && 
		(other->client->pers.inventory[index] == 1) &&
		( !deathmatch->value || other->client->pers.weapon == FindItem("blaster") ) )
		other->client->newweapon = ent->item;

	return true;
}


/*
===============
ChangeWeapon

The old weapon has been dropped all the way, so make the new one
current
===============
*/
void ChangeWeapon (edict_t *ent)
{
	int i;

	if (ent->client->grenade_time)
	{
		ent->client->grenade_time = level.time;
		ent->client->weapon_sound = 0;
		weapon_grenade_fire (ent, false);
		ent->client->grenade_time = 0;
	}

	ent->client->pers.lastweapon = ent->client->pers.weapon;
	ent->client->pers.weapon = ent->client->newweapon;
	ent->client->newweapon = NULL;
	ent->client->machinegun_shots = 0;

	// set visible model
	if (ent->s.modelindex == 255) {
		if (ent->client->pers.weapon)
			i = ((ent->client->pers.weapon->weapmodel & 0xff) << 8);
		else
			i = 0;
		ent->s.skinnum = (ent - g_edicts - 1) | i;
	}

	if (ent->client->pers.weapon && ent->client->pers.weapon->ammo)
		ent->client->ammo_index = ITEM_INDEX(FindItem(ent->client->pers.weapon->ammo));
	else
		ent->client->ammo_index = 0;

	if (!ent->client->pers.weapon)
	{	// dead
		ent->client->ps.gunindex = 0;
		return;
	}

	ent->client->weaponstate = WEAPON_ACTIVATING;
	ent->client->ps.gunframe = 0;
	ent->client->ps.gunindex = gi.modelindex(ent->client->pers.weapon->view_model);

	ent->client->anim_priority = ANIM_PAIN;
	if(ent->client->ps.pmove.pm_flags & PMF_DUCKED)
	{
			ent->s.frame = FRAME_crpain1;
			ent->client->anim_end = FRAME_crpain4;
	}
	else
	{
			ent->s.frame = FRAME_pain301;
			ent->client->anim_end = FRAME_pain304;
			
	}
}

/*
=================
NoAmmoWeaponChange
=================
*/
void NoAmmoWeaponChange (edict_t *ent)
{
	if ( ent->client->pers.inventory[ITEM_INDEX(FindItem("slugs"))]
		&&  ent->client->pers.inventory[ITEM_INDEX(FindItem("railgun"))] )
	{
		ent->client->newweapon = FindItem ("railgun");
		return;
	}
	if ( ent->client->pers.inventory[ITEM_INDEX(FindItem("cells"))]
		&&  ent->client->pers.inventory[ITEM_INDEX(FindItem("hyperblaster"))] )
	{
		ent->client->newweapon = FindItem ("hyperblaster");
		return;
	}
	if ( ent->client->pers.inventory[ITEM_INDEX(FindItem("bullets"))]
		&&  ent->client->pers.inventory[ITEM_INDEX(FindItem("chaingun"))] )
	{
		ent->client->newweapon = FindItem ("chaingun");
		return;
	}
	if ( ent->client->pers.inventory[ITEM_INDEX(FindItem("bullets"))]
		&&  ent->client->pers.inventory[ITEM_INDEX(FindItem("machinegun"))] )
	{
		ent->client->newweapon = FindItem ("machinegun");
		return;
	}
	if ( ent->client->pers.inventory[ITEM_INDEX(FindItem("shells"))] > 1
		&&  ent->client->pers.inventory[ITEM_INDEX(FindItem("super shotgun"))] )
	{
		ent->client->newweapon = FindItem ("super shotgun");
		return;
	}
	if ( ent->client->pers.inventory[ITEM_INDEX(FindItem("shells"))]
		&&  ent->client->pers.inventory[ITEM_INDEX(FindItem("shotgun"))] )
	{
		ent->client->newweapon = FindItem ("shotgun");
		return;
	}
	ent->client->newweapon = FindItem ("blaster");
}

/*
=================
Think_Weapon

Called by ClientBeginServerFrame and ClientThink
=================
*/
void Think_Weapon (edict_t *ent)
{
	// if just died, put the weapon away
	if (ent->health < 1)
	{
		ent->client->newweapon = NULL;
		ChangeWeapon (ent);
	}

	// call active weapon think routine
	if (ent->client->pers.weapon && ent->client->pers.weapon->weaponthink)
	{
		is_quad = (ent->client->quad_framenum > level.framenum);
		if (ent->client->silencer_shots)
			is_silenced = MZ_SILENCED;
		else
			is_silenced = 0;
		ent->client->pers.weapon->weaponthink (ent);
	}
}


/*
================
Use_Weapon

Make the weapon ready if there is ammo
================
*/
void Use_Weapon (edict_t *ent, gitem_t *item)
{
	int			ammo_index;
	gitem_t		*ammo_item;

	// see if we're already using it
	if (item == ent->client->pers.weapon)
		return;

	if (item->ammo && !g_select_empty->value && !(item->flags & IT_AMMO))
	{
		ammo_item = FindItem(item->ammo);
		ammo_index = ITEM_INDEX(ammo_item);

		if (!ent->client->pers.inventory[ammo_index])
		{
			gi.cprintf (ent, PRINT_HIGH, "No %s for %s.\n", ammo_item->pickup_name, item->pickup_name);
			return;
		}

		if (ent->client->pers.inventory[ammo_index] < item->quantity)
		{
			gi.cprintf (ent, PRINT_HIGH, "Not enough %s for %s.\n", ammo_item->pickup_name, item->pickup_name);
			return;
		}
	}

	// change to this weapon when down
	ent->client->newweapon = item;
}



/*
================
Drop_Weapon
================
*/
void Drop_Weapon (edict_t *ent, gitem_t *item)
{
	int		index;
	edict_t* dropped;

	if ((int)(dmflags->value) & DF_WEAPONS_STAY)
		return;

	index = ITEM_INDEX(item);
	// see if we're already using it
	if ( ((item == ent->client->pers.weapon) || (item == ent->client->newweapon))&& (ent->client->pers.inventory[index] == 1) )
	{
		gi.cprintf (ent, PRINT_HIGH, "Can't drop current weapon\n");
		return;
	}

	dropped = Drop_Item(ent, item);
	
	if (dropped)
	{
		dropped->weapon_mods = ent->client->pers.weapon_mods[item->weapmodel];
	}

	ent->client->pers.inventory[index]--;
}

/*
================
Drop_Randomized_Weapon
================
*/
edict_t* DropRandomizedWeapon(edict_t* ent, gitem_t* item)
{
	edict_t* dropped;
	dropped = Drop_Item(ent, item);

	if (!dropped)
	{
		return NULL;
	}

	RollWeaponModifiers(&dropped->weapon_mods, RollWeaponRarity());
	return dropped;
}

void DropRandomizedWeaponFromMonster(edict_t* monster)
{
	gitem_t* weapon;
	int weapon_roll;

	weapon_roll = rand() % 10;

	switch (weapon_roll)
	{
	case 0:
		weapon = FindItem("blaster");
		break;
	case 1:
		weapon = FindItem("bfg10k");
		break;
	case 2:
		weapon = FindItem("rocket launcher");
		break;
	case 3:
		weapon = FindItem("machinegun");
		break;
	case 4:
		weapon = FindItem("railgun");
		break;
	case 5:
		weapon = FindItem("grenades");
		break;
	case 6:
		weapon = FindItem("grenade launcher");
		break;
	case 7:
		weapon = FindItem("shotgun");
		break;
	case 8:
		weapon = FindItem("super shotgun");
		break;
	case 9:
		weapon = FindItem("chaingun");
		break;
	default:
		return;
	}

	DropRandomizedWeapon(monster, weapon);
}

/*
================
Weapon_Generic

A generic function to handle the basics of weapon thinking
================
*/
#define FRAME_FIRE_FIRST		(FRAME_ACTIVATE_LAST + 1)
#define FRAME_IDLE_FIRST		(FRAME_FIRE_LAST + 1)
#define FRAME_DEACTIVATE_FIRST	(FRAME_IDLE_LAST + 1)

void Weapon_Generic (edict_t *ent, int FRAME_ACTIVATE_LAST, int FRAME_FIRE_LAST, int FRAME_IDLE_LAST, int FRAME_DEACTIVATE_LAST, int *pause_frames, int *fire_frames, void (*fire)(edict_t *ent))
{
	int		n;

	if(ent->deadflag || ent->s.modelindex != 255) // VWep animations screw up corpses
	{
		return;
	}

	if (ent->client->weaponstate == WEAPON_DROPPING)
	{
		if (ent->client->ps.gunframe == FRAME_DEACTIVATE_LAST)
		{
			ChangeWeapon (ent);
			return;
		}
		else if ((FRAME_DEACTIVATE_LAST - ent->client->ps.gunframe) == 4)
		{
			ent->client->anim_priority = ANIM_REVERSE;
			if(ent->client->ps.pmove.pm_flags & PMF_DUCKED)
			{
				ent->s.frame = FRAME_crpain4+1;
				ent->client->anim_end = FRAME_crpain1;
			}
			else
			{
				ent->s.frame = FRAME_pain304+1;
				ent->client->anim_end = FRAME_pain301;
				
			}
		}

		ent->client->ps.gunframe++;
		return;
	}

	if (ent->client->weaponstate == WEAPON_ACTIVATING)
	{
		if (ent->client->ps.gunframe == FRAME_ACTIVATE_LAST)
		{
			ent->client->weaponstate = WEAPON_READY;
			ent->client->ps.gunframe = FRAME_IDLE_FIRST;
			return;
		}

		ent->client->ps.gunframe++;
		return;
	}

	if ((ent->client->newweapon) && (ent->client->weaponstate != WEAPON_FIRING))
	{
		ent->client->weaponstate = WEAPON_DROPPING;
		ent->client->ps.gunframe = FRAME_DEACTIVATE_FIRST;

		if ((FRAME_DEACTIVATE_LAST - FRAME_DEACTIVATE_FIRST) < 4)
		{
			ent->client->anim_priority = ANIM_REVERSE;
			if(ent->client->ps.pmove.pm_flags & PMF_DUCKED)
			{
				ent->s.frame = FRAME_crpain4+1;
				ent->client->anim_end = FRAME_crpain1;
			}
			else
			{
				ent->s.frame = FRAME_pain304+1;
				ent->client->anim_end = FRAME_pain301;
				
			}
		}
		return;
	}

	if (ent->client->weaponstate == WEAPON_READY)
	{
		if ( ((ent->client->latched_buttons|ent->client->buttons) & BUTTON_ATTACK) )
		{
			ent->client->latched_buttons &= ~BUTTON_ATTACK;
			if ((!ent->client->ammo_index) || 
				( ent->client->pers.inventory[ent->client->ammo_index] >= ent->client->pers.weapon->quantity))
			{
				ent->client->ps.gunframe = FRAME_FIRE_FIRST;
				ent->client->weaponstate = WEAPON_FIRING;

				// start the animation
				ent->client->anim_priority = ANIM_ATTACK;
				if (ent->client->ps.pmove.pm_flags & PMF_DUCKED)
				{
					ent->s.frame = FRAME_crattak1-1;
					ent->client->anim_end = FRAME_crattak9;
				}
				else
				{
					ent->s.frame = FRAME_attack1-1;
					ent->client->anim_end = FRAME_attack8;
				}
			}
			else
			{
				if (level.time >= ent->pain_debounce_time)
				{
					gi.sound(ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
					ent->pain_debounce_time = level.time + 1;
				}
				NoAmmoWeaponChange (ent);
			}
		}
		else
		{
			if (ent->client->ps.gunframe == FRAME_IDLE_LAST)
			{
				ent->client->ps.gunframe = FRAME_IDLE_FIRST;
				return;
			}

			if (pause_frames)
			{
				for (n = 0; pause_frames[n]; n++)
				{
					if (ent->client->ps.gunframe == pause_frames[n])
					{
						if (rand()&15)
							return;
					}
				}
			}

			ent->client->ps.gunframe++;
			return;
		}
	}

	if (ent->client->weaponstate == WEAPON_FIRING)
	{
		for (n = 0; fire_frames[n]; n++)
		{
			if (ent->client->ps.gunframe == fire_frames[n])
			{
				if (ent->client->quad_framenum > level.framenum)
					gi.sound(ent, CHAN_ITEM, gi.soundindex("items/damage3.wav"), 1, ATTN_NORM, 0);

				fire (ent);
				break;
			}
		}

		if (!fire_frames[n])
			ent->client->ps.gunframe++;

		if (ent->client->ps.gunframe == FRAME_IDLE_FIRST+1)
			ent->client->weaponstate = WEAPON_READY;
	}
}


/*
======================================================================

GRENADE

======================================================================
*/

#define GRENADE_TIMER		3.0
#define GRENADE_MINSPEED	400
#define GRENADE_MAXSPEED	800

void weapon_grenade_fire (edict_t *ent, qboolean held)
{
	vec3_t	offset;
	vec3_t	forward, right;
	vec3_t	start;
	int		damage = 50;
	damage_total_t	damage_total;
	float	timer;
	int		speed;
	float	radius;

	int projectiles;
	int additional_projectiles;
	int greater_additional_projectiles;

	int modified_projectile_speed;
	int greater_modified_projectile_speed;
	int modified_speed;

	vec3_t projectile_angles;
	vec3_t projectile_dir;
	float spread;

	radius = damage+120;
	if (is_quad)
		damage *= 4;

	VectorSet(offset, 8, 8, ent->viewheight-8);
	AngleVectors (ent->client->v_angle, forward, right, NULL);
	P_ProjectSource (ent->client, ent->s.origin, offset, forward, right, start);

	timer = ent->client->grenade_time - level.time;

	additional_projectiles = ent->client->pers.weapon_mods[WEAP_GRENADES].additional_projectiles;
	greater_additional_projectiles = ent->client->pers.weapon_mods[WEAP_GRENADES].greater_additional_projectiles;
	modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_GRENADES].modified_projectile_speed;
	greater_modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_GRENADES].greater_modified_projectile_speed;

	if (additional_projectiles > 0 && greater_additional_projectiles > 0)
	{
		projectiles = 5;
	}
	else
	{
		projectiles = 1 + additional_projectiles + greater_additional_projectiles;
	}

	spread = 10.0f;
	speed = 600;
	modified_speed = modified_projectile_speed + greater_modified_projectile_speed;
	speed += modified_speed;

	if (speed < 100)
	{
		speed = 100;
	}

	damage_total = SumDamageTotal(damage, DAMAGE_TYPE_CHAOS, &ent->client->pers.weapon_mods[WEAP_GRENADES]);

	fire_poison_concoction(ent, start, forward, damage_total, speed, 2.5, radius);

	if (projectiles == 2)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_poison_concoction(ent, start, projectile_dir, damage_total, speed, 2.5, radius);
	}
	else if (projectiles == 3)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_poison_concoction(ent, start, projectile_dir, damage_total, speed, 2.5, radius);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_poison_concoction(ent, start, projectile_dir, damage_total, speed, 2.5, radius);
	}
	else if (projectiles == 5)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread * 2;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_poison_concoction(ent, start, projectile_dir, damage_total, speed, 2.5, radius);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_poison_concoction(ent, start, projectile_dir, damage_total, speed, 2.5, radius);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_poison_concoction(ent, start, projectile_dir, damage_total, speed, 2.5, radius);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread * 2;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_poison_concoction(ent, start, projectile_dir, damage_total, speed, 2.5, radius);
	}

	if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )
		ent->client->pers.inventory[ent->client->ammo_index]--;

	ent->client->grenade_time = level.time + 1.0;

	if(ent->deadflag || ent->s.modelindex != 255) // VWep animations screw up corpses
	{
		return;
	}

	if (ent->health <= 0)
		return;

	if (ent->client->ps.pmove.pm_flags & PMF_DUCKED)
	{
		ent->client->anim_priority = ANIM_ATTACK;
		ent->s.frame = FRAME_crattak1-1;
		ent->client->anim_end = FRAME_crattak3;
	}
	else
	{
		ent->client->anim_priority = ANIM_REVERSE;
		ent->s.frame = FRAME_wave08;
		ent->client->anim_end = FRAME_wave01;
	}
}

void Weapon_Grenade (edict_t *ent)
{
	if ((ent->client->newweapon) && (ent->client->weaponstate == WEAPON_READY))
	{
		ChangeWeapon (ent);
		return;
	}

	if (ent->client->weaponstate == WEAPON_ACTIVATING)
	{
		ent->client->weaponstate = WEAPON_READY;
		ent->client->ps.gunframe = 16;
		return;
	}

	if (ent->client->weaponstate == WEAPON_READY)
	{
		if ( ((ent->client->latched_buttons|ent->client->buttons) & BUTTON_ATTACK) )
		{
			ent->client->latched_buttons &= ~BUTTON_ATTACK;
			if (ent->client->pers.inventory[ent->client->ammo_index])
			{
				ent->client->ps.gunframe = 1;
				ent->client->weaponstate = WEAPON_FIRING;
				ent->client->grenade_time = 0;
			}
			else
			{
				if (level.time >= ent->pain_debounce_time)
				{
					gi.sound(ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
					ent->pain_debounce_time = level.time + 1;
				}
				NoAmmoWeaponChange (ent);
			}
			return;
		}

		if ((ent->client->ps.gunframe == 29) || (ent->client->ps.gunframe == 34) || (ent->client->ps.gunframe == 39) || (ent->client->ps.gunframe == 48))
		{
			if (rand()&15)
				return;
		}

		if (++ent->client->ps.gunframe > 48)
			ent->client->ps.gunframe = 16;
		return;
	}

	if (ent->client->weaponstate == WEAPON_FIRING)
	{
		if (ent->client->ps.gunframe == 5)
			gi.sound(ent, CHAN_WEAPON, gi.soundindex("weapons/hgrena1b.wav"), 1, ATTN_NORM, 0);

		if (ent->client->ps.gunframe == 11)
		{
			if (!ent->client->grenade_time)
			{
				ent->client->grenade_time = level.time + GRENADE_TIMER + 0.2;
				ent->client->weapon_sound = gi.soundindex("weapons/hgrenc1b.wav");
			}

			// they waited too long, detonate it in their hand
			if (!ent->client->grenade_blew_up && level.time >= ent->client->grenade_time)
			{
				ent->client->weapon_sound = 0;
				weapon_grenade_fire (ent, true);
				ent->client->grenade_blew_up = true;
			}

			if (ent->client->buttons & BUTTON_ATTACK)
				return;

			if (ent->client->grenade_blew_up)
			{
				if (level.time >= ent->client->grenade_time)
				{
					ent->client->ps.gunframe = 15;
					ent->client->grenade_blew_up = false;
				}
				else
				{
					return;
				}
			}
		}

		if (ent->client->ps.gunframe == 12)
		{
			ent->client->weapon_sound = 0;
			weapon_grenade_fire (ent, false);

			if (ent->client->pers.weapon_mods[WEAP_GRENADES].increased_attack_frame > 0)
			{
				weapon_grenade_fire(ent, false);
			}
		}

		if ((ent->client->ps.gunframe == 15) && (level.time < ent->client->grenade_time))
			return;

		ent->client->ps.gunframe++;

		if (ent->client->ps.gunframe == 16)
		{
			ent->client->grenade_time = 0;
			ent->client->weaponstate = WEAPON_READY;
		}
	}
}

/*
======================================================================

GRENADE LAUNCHER

======================================================================
*/

void weapon_grenadelauncher_fire (edict_t *ent)
{
	vec3_t	offset;
	vec3_t	forward, right, up;
	vec3_t	start;
	int		damage = 80;
	float	radius;
	int		projectile;
	int		speed;

	int projectiles;
	int additional_projectiles;
	int greater_additional_projectiles;

	int modified_projectile_speed;
	int greater_modified_projectile_speed;
	int modified_speed;

	vec3_t projectile_angles;
	vec3_t projectile_dir;
	float spread;

	damage_total_t damage_total;

	radius = damage+40;
	if (is_quad)
		damage *= 4;

	VectorSet(offset, 8, 8, ent->viewheight-8);
	AngleVectors (ent->client->v_angle, forward, right, NULL);
	P_ProjectSource (ent->client, ent->s.origin, offset, forward, right, start);

	VectorScale (forward, -2, ent->client->kick_origin);
	ent->client->kick_angles[0] = -1;

	additional_projectiles = ent->client->pers.weapon_mods[WEAP_GRENADELAUNCHER].additional_projectiles;
	greater_additional_projectiles = ent->client->pers.weapon_mods[WEAP_GRENADELAUNCHER].greater_additional_projectiles;
	modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_GRENADELAUNCHER].modified_projectile_speed;
	greater_modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_GRENADELAUNCHER].greater_modified_projectile_speed;

	if (additional_projectiles > 0 && greater_additional_projectiles > 0)
	{
		projectiles = 5;
	}
	else
	{
		projectiles = 1 + additional_projectiles + greater_additional_projectiles;
	}

	spread = 10.0f;
	speed = 500;
	modified_speed = modified_projectile_speed + greater_modified_projectile_speed;
	speed += modified_speed;

	if (speed < 100)
	{
		speed = 100;
	}

	damage_total = SumDamageTotal(damage, DAMAGE_TYPE_FIRE, &ent->client->pers.weapon_mods[WEAP_GRENADELAUNCHER]);

	fire_explosive_trap(ent, start, forward, damage_total, speed);

	if (projectiles == 2)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_explosive_trap(ent, start, projectile_dir, damage_total, speed);
	}
	else if (projectiles == 3)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_explosive_trap(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_explosive_trap(ent, start, projectile_dir, damage_total, speed);
	}
	else if (projectiles == 5)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread * 2;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_explosive_trap(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_explosive_trap(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_explosive_trap(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread * 2;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_explosive_trap(ent, start, projectile_dir, damage_total, speed);
	}

	gi.WriteByte (svc_muzzleflash);
	gi.WriteShort (ent-g_edicts);
	gi.WriteByte (MZ_GRENADE | is_silenced);
	gi.multicast (ent->s.origin, MULTICAST_PVS);

	ent->client->ps.gunframe++;

	PlayerNoise(ent, start, PNOISE_WEAPON);

	if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )
		ent->client->pers.inventory[ent->client->ammo_index]--;
}

void Weapon_GrenadeLauncher (edict_t *ent)
{
	static int	pause_frames[]	= {34, 51, 59, 0};
	static int	normal_fire_frames[] = { 6, 0 };
	static int  increased_fire_frames[] = { 6, 8, 0 };

	int fire_frames;

	if (ent->client->pers.weapon_mods[WEAP_GRENADELAUNCHER].increased_attack_frame > 0)
	{
		fire_frames = increased_fire_frames;
	}
	else
	{
		fire_frames = normal_fire_frames;
	}

	Weapon_Generic(ent, 5, 16, 59, 64, pause_frames, fire_frames, weapon_grenadelauncher_fire);
}

/*
======================================================================

ROCKET

======================================================================
*/

void Weapon_RocketLauncher_Fire (edict_t *ent)
{
	vec3_t	offset, start;
	vec3_t	forward, right;
	int		damage;
	float	damage_radius;
	int		radius_damage;
	damage_total_t damage_total;

	int projectiles;
	int additional_projectiles;
	int greater_additional_projectiles;

	int modified_projectile_speed;
	int greater_modified_projectile_speed;
	int modified_speed;
	int speed;

	vec3_t projectile_angles;
	vec3_t projectile_dir;
	float spread;

	damage = 15;
	radius_damage = 120;
	damage_radius = 120;

	AngleVectors (ent->client->v_angle, forward, right, NULL);

	VectorScale (forward, -2, ent->client->kick_origin);
	ent->client->kick_angles[0] = -1;

	VectorSet(offset, 8, 8, ent->viewheight-8);
	P_ProjectSource (ent->client, ent->s.origin, offset, forward, right, start);

	additional_projectiles = ent->client->pers.weapon_mods[WEAP_ROCKETLAUNCHER].additional_projectiles;
	greater_additional_projectiles = ent->client->pers.weapon_mods[WEAP_ROCKETLAUNCHER].greater_additional_projectiles;
	modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_ROCKETLAUNCHER].modified_projectile_speed;
	greater_modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_ROCKETLAUNCHER].greater_modified_projectile_speed;

	if (additional_projectiles > 0 && greater_additional_projectiles > 0)
	{
		projectiles = 5;
	}
	else
	{
		projectiles = 1 + additional_projectiles + greater_additional_projectiles;
	}

	spread = 10.0f;
	speed = 250;
	modified_speed = modified_projectile_speed + greater_modified_projectile_speed;
	speed += modified_speed;

	if (speed < 100)
	{
		speed = 100;
	}
	
	damage_total = SumDamageTotal(damage, DAMAGE_TYPE_COLD, &ent->client->pers.weapon_mods[WEAP_ROCKETLAUNCHER]);

	fire_eye_of_winter(ent, start, forward, damage_total, speed);

	if (projectiles == 2)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_eye_of_winter(ent, start, projectile_dir, damage_total, speed);
	}
	else if (projectiles == 3)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_eye_of_winter(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_eye_of_winter(ent, start, projectile_dir, damage_total, speed);
	}
	else if (projectiles == 5)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread * 2;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_eye_of_winter(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_eye_of_winter(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_eye_of_winter(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread * 2;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_eye_of_winter(ent, start, projectile_dir, damage_total, speed);
	}

	// send muzzle flash
	gi.WriteByte (svc_muzzleflash);
	gi.WriteShort (ent-g_edicts);
	gi.WriteByte (MZ_ROCKET | is_silenced);
	gi.multicast (ent->s.origin, MULTICAST_PVS);

	ent->client->ps.gunframe++;

	PlayerNoise(ent, start, PNOISE_WEAPON);

	if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )
		ent->client->pers.inventory[ent->client->ammo_index]--;
}

void Weapon_RocketLauncher (edict_t *ent)
{
	static int	pause_frames[]	= {25, 33, 42, 50, 0};
	static int	normal_fire_frames[] = { 5, 0 };
	static int  increased_fire_frames[] = { 5, 6, 0 };

	int fire_frames;

	if (ent->client->pers.weapon_mods[WEAP_ROCKETLAUNCHER].increased_attack_frame > 0)
	{
		fire_frames = increased_fire_frames;
	}
	else
	{
		fire_frames = normal_fire_frames;
	}

	Weapon_Generic (ent, 4, 12, 50, 54, pause_frames, fire_frames, Weapon_RocketLauncher_Fire);
}


/*
======================================================================

BLASTER / HYPERBLASTER

======================================================================
*/

void Blaster_Fire (edict_t *ent, vec3_t g_offset, damage_total_t damage, qboolean hyper, int effect)
{
	vec3_t	forward, right;
	vec3_t	start;
	vec3_t	offset;

	int projectiles;
	int additional_projectiles;
	int greater_additional_projectiles;

	vec3_t projectile_angles;
	vec3_t projectile_dir;
	float spread;

	int modified_projectile_speed;
	int greater_modified_projectile_speed;
	int modified_speed;
	int speed;

	AngleVectors (ent->client->v_angle, forward, right, NULL);
	VectorSet(offset, 24, 8, ent->viewheight-8);
	VectorAdd (offset, g_offset, offset);
	P_ProjectSource (ent->client, ent->s.origin, offset, forward, right, start);

	VectorScale (forward, -2, ent->client->kick_origin);
	ent->client->kick_angles[0] = -1;

	additional_projectiles = ent->client->pers.weapon_mods[WEAP_BLASTER].additional_projectiles;
	greater_additional_projectiles = ent->client->pers.weapon_mods[WEAP_BLASTER].greater_additional_projectiles;
	modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_BLASTER].modified_projectile_speed;
	greater_modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_BLASTER].greater_modified_projectile_speed;


	if (additional_projectiles > 0 && greater_additional_projectiles > 0)
	{
		projectiles = 5;
	}
	else
	{
		projectiles = 1 + additional_projectiles + greater_additional_projectiles;
	}

	spread = 10.0f;
	speed = 650;
	modified_speed = modified_projectile_speed + greater_modified_projectile_speed;
	speed += modified_speed;

	if (speed < 100)
	{
		speed = 100;
	}

	fire_explosive_blaster(ent, start, forward, damage, speed, EF_BLASTER, false);

	if (projectiles == 2)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_explosive_blaster(ent, start, projectile_dir, damage, speed, EF_BLASTER, false);
	}
	else if (projectiles == 3)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_explosive_blaster(ent, start, projectile_dir, damage, speed, EF_BLASTER, false);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_explosive_blaster(ent, start, projectile_dir, damage, speed, EF_BLASTER, false);
	}
	else if (projectiles == 5)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread * 2;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_explosive_blaster(ent, start, projectile_dir, damage, speed, EF_BLASTER, false);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_explosive_blaster(ent, start, projectile_dir, damage, speed, EF_BLASTER, false);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_explosive_blaster(ent, start, projectile_dir, damage, speed, EF_BLASTER, false);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread * 2;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_explosive_blaster(ent, start, projectile_dir, damage, speed, EF_BLASTER, false);
	}

	gi.WriteByte (svc_muzzleflash);
	gi.WriteShort (ent-g_edicts);
	if (hyper)
		gi.WriteByte (MZ_HYPERBLASTER | is_silenced);
	else
		gi.WriteByte (MZ_BLASTER | is_silenced);
	gi.multicast (ent->s.origin, MULTICAST_PVS);

	PlayerNoise(ent, start, PNOISE_WEAPON);
}


void Weapon_Blaster_Fire (edict_t *ent)
{
	int		damage;
	int		base_damage;
	damage_total_t damage_total;

	if (deathmatch->value)
		base_damage = 25;
	else
		base_damage = 20;

	damage_total = SumDamageTotal(base_damage, DAMAGE_TYPE_FIRE, &ent->client->pers.weapon_mods[WEAP_BLASTER]);

	Blaster_Fire (ent, vec3_origin, damage_total, false, EF_BLASTER);
	ent->client->ps.gunframe++;
}

void Weapon_Blaster (edict_t *ent)
{
	static int	pause_frames[]	= {19, 32, 0};
	static int	normal_fire_frames[]	= {5, 0};
	static int  increased_fire_frames[] = { 5, 6, 0 };

	int fire_frames;

	if (ent->client->pers.weapon_mods[WEAP_BLASTER].increased_attack_frame > 0)
	{
		fire_frames = increased_fire_frames;
	}
	else
	{
		fire_frames = normal_fire_frames;
	}

	Weapon_Generic (ent, 4, 8, 52, 55, pause_frames, fire_frames, Weapon_Blaster_Fire);
}


void Weapon_HyperBlaster_Fire (edict_t *ent)
{
	float	rotation;
	vec3_t	offset;
	int		effect;
	int		damage;
	damage_total_t	damage_total;

	ent->client->weapon_sound = gi.soundindex("weapons/hyprbl1a.wav");

	if (!(ent->client->buttons & BUTTON_ATTACK))
	{
		ent->client->ps.gunframe++;
	}
	else
	{
		if (! ent->client->pers.inventory[ent->client->ammo_index] )
		{
			if (level.time >= ent->pain_debounce_time)
			{
				gi.sound(ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
				ent->pain_debounce_time = level.time + 1;
			}
			NoAmmoWeaponChange (ent);
		}
		else
		{
			rotation = (ent->client->ps.gunframe - 5) * 2*M_PI/6;
			offset[0] = -4 * sin(rotation);
			offset[1] = 0;
			offset[2] = 4 * cos(rotation);

			if ((ent->client->ps.gunframe == 6) || (ent->client->ps.gunframe == 9))
				effect = EF_HYPERBLASTER;
			else
				effect = 0;
			if (deathmatch->value)
				damage = 15;
			else
				damage = 20;

			damage_total = SumDamageTotal(damage, DAMAGE_TYPE_FIRE, &ent->client->pers.weapon_mods[WEAP_HYPERBLASTER]);
			Blaster_Fire (ent, offset, damage_total, true, effect);
			if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )
				ent->client->pers.inventory[ent->client->ammo_index]--;

			ent->client->anim_priority = ANIM_ATTACK;
			if (ent->client->ps.pmove.pm_flags & PMF_DUCKED)
			{
				ent->s.frame = FRAME_crattak1 - 1;
				ent->client->anim_end = FRAME_crattak9;
			}
			else
			{
				ent->s.frame = FRAME_attack1 - 1;
				ent->client->anim_end = FRAME_attack8;
			}
		}

		ent->client->ps.gunframe++;
		if (ent->client->ps.gunframe == 12 && ent->client->pers.inventory[ent->client->ammo_index])
			ent->client->ps.gunframe = 6;
	}

	if (ent->client->ps.gunframe == 12)
	{
		gi.sound(ent, CHAN_AUTO, gi.soundindex("weapons/hyprbd1a.wav"), 1, ATTN_NORM, 0);
		ent->client->weapon_sound = 0;
	}

}

void Weapon_HyperBlaster (edict_t *ent)
{
	static int	pause_frames[]	= {0};
	static int	fire_frames[]	= {6, 7, 8, 9, 10, 11, 0};

	Weapon_Generic (ent, 5, 20, 49, 53, pause_frames, fire_frames, Weapon_HyperBlaster_Fire);
}

/*
======================================================================

MACHINEGUN / CHAINGUN

======================================================================
*/

void Machinegun_Fire (edict_t *ent)
{
	int	i;
	vec3_t		start;
	vec3_t		forward, right;
	vec3_t		angles;
	int			damage = 8;
	damage_total_t damage_total;
	int			kick = 2;
	vec3_t		offset;

	int projectiles;
	int additional_projectiles;
	int greater_additional_projectiles;

	vec3_t projectile_angles;
	vec3_t projectile_dir;
	float spread;

	int modified_projectile_speed;
	int greater_modified_projectile_speed;
	int modified_speed;
	int speed;

	if (!(ent->client->buttons & BUTTON_ATTACK))
	{
		ent->client->machinegun_shots = 0;
		ent->client->ps.gunframe++;
		return;
	}

	if (ent->client->ps.gunframe == 5)
		ent->client->ps.gunframe = 4;
	else
		ent->client->ps.gunframe = 5;

	if (ent->client->pers.inventory[ent->client->ammo_index] < 1)
	{
		ent->client->ps.gunframe = 6;
		if (level.time >= ent->pain_debounce_time)
		{
			gi.sound(ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
			ent->pain_debounce_time = level.time + 1;
		}
		NoAmmoWeaponChange (ent);
		return;
	}
	damage_total = SumDamageTotal(damage, DAMAGE_TYPE_COLD, &ent->client->pers.weapon_mods[WEAP_MACHINEGUN]);

	if (is_quad)
	{
		damage *= 4;
		kick *= 4;
	}

	for (i=1 ; i<3 ; i++)
	{
		ent->client->kick_origin[i] = crandom() * 0.15;
		ent->client->kick_angles[i] = crandom() * 0.4;
	}
	ent->client->kick_origin[0] = crandom() * 0.35;
	ent->client->kick_angles[0] = ent->client->machinegun_shots * -0.5;

	// raise the gun as it is firing
	if (!deathmatch->value)
	{
		ent->client->machinegun_shots++;
		if (ent->client->machinegun_shots > 9)
			ent->client->machinegun_shots = 9;
	}

	// get start / end positions
	VectorAdd (ent->client->v_angle, ent->client->kick_angles, angles);
	AngleVectors (angles, forward, right, NULL);
	VectorSet(offset, 0, 8, ent->viewheight-8);
	P_ProjectSource (ent->client, ent->s.origin, offset, forward, right, start);

	additional_projectiles = ent->client->pers.weapon_mods[WEAP_MACHINEGUN].additional_projectiles;
	greater_additional_projectiles = ent->client->pers.weapon_mods[WEAP_MACHINEGUN].greater_additional_projectiles;
	modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_MACHINEGUN].modified_projectile_speed;
	greater_modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_MACHINEGUN].greater_modified_projectile_speed;

	if (additional_projectiles > 0 && greater_additional_projectiles > 0)
	{
		projectiles = 5;
	}
	else
	{
		projectiles = 1 + additional_projectiles + greater_additional_projectiles;
	}

	spread = 10.0f;
	speed = 50;
	modified_speed = modified_projectile_speed + greater_modified_projectile_speed;
	speed += modified_speed;

	if (speed < 50)
	{
		speed = 5;
	}
	fire_ice_spear(ent, start, forward, damage_total, speed);

	if (projectiles == 2)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_ice_spear(ent, start, projectile_dir, damage_total, speed);
	}
	else if (projectiles == 3)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_ice_spear(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_ice_spear(ent, start, projectile_dir, damage_total, speed);
	}
	else if (projectiles == 5)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread * 2;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_ice_spear(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_ice_spear(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_ice_spear(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread * 2;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_ice_spear(ent, start, projectile_dir, damage_total, speed);
	}

	gi.WriteByte (svc_muzzleflash);
	gi.WriteShort (ent-g_edicts);
	gi.WriteByte (MZ_MACHINEGUN | is_silenced);
	gi.multicast (ent->s.origin, MULTICAST_PVS);

	PlayerNoise(ent, start, PNOISE_WEAPON);

	if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )
		ent->client->pers.inventory[ent->client->ammo_index]--;

	ent->client->anim_priority = ANIM_ATTACK;
	if (ent->client->ps.pmove.pm_flags & PMF_DUCKED)
	{
		ent->s.frame = FRAME_crattak1 - (int) (random()+0.25);
		ent->client->anim_end = FRAME_crattak9;
	}
	else
	{
		ent->s.frame = FRAME_attack1 - (int) (random()+0.25);
		ent->client->anim_end = FRAME_attack8;
	}
}

void Weapon_Machinegun (edict_t *ent)
{
	static int	pause_frames[]	= {23, 45, 0};
	static int	normal_fire_frames[] = { 5, 0 };
	static int  increased_fire_frames[] = { 4, 5, 0 };

	int fire_frames;

	if (ent->client->pers.weapon_mods[WEAP_MACHINEGUN].increased_attack_frame > 0)
	{
		fire_frames = increased_fire_frames;
	}
	else
	{
		fire_frames = normal_fire_frames;
	}
	Weapon_Generic (ent, 3, 5, 45, 49, pause_frames, fire_frames, Machinegun_Fire);
}

void Chaingun_Fire (edict_t *ent)
{
	int			i;
	int			shots;
	vec3_t		start;
	vec3_t		forward, right, up;
	float		r, u;
	vec3_t		offset;
	int			damage;
	int			kick = 2;

	int projectiles;
	int additional_projectiles;
	int greater_additional_projectiles;

	vec3_t projectile_angles;
	vec3_t projectile_dir;
	float spread;
	float damage_radius;

	int modified_projectile_speed;
	int greater_modified_projectile_speed;
	int modified_speed;
	int speed;

	damage_total_t damage_total;

	if (deathmatch->value)
		damage = 6;
	else
		damage = 12;

	if (ent->client->ps.gunframe == 5)
		gi.sound(ent, CHAN_AUTO, gi.soundindex("weapons/chngnu1a.wav"), 1, ATTN_IDLE, 0);

	if ((ent->client->ps.gunframe == 14) && !(ent->client->buttons & BUTTON_ATTACK))
	{
		ent->client->ps.gunframe = 32;
		ent->client->weapon_sound = 0;
		return;
	}
	else if ((ent->client->ps.gunframe == 21) && (ent->client->buttons & BUTTON_ATTACK)
		&& ent->client->pers.inventory[ent->client->ammo_index])
	{
		ent->client->ps.gunframe = 15;
	}
	else
	{
		ent->client->ps.gunframe++;
	}

	if (ent->client->ps.gunframe == 22)
	{
		ent->client->weapon_sound = 0;
		gi.sound(ent, CHAN_AUTO, gi.soundindex("weapons/chngnd1a.wav"), 1, ATTN_IDLE, 0);
	}
	else
	{
		ent->client->weapon_sound = gi.soundindex("weapons/chngnl1a.wav");
	}

	ent->client->anim_priority = ANIM_ATTACK;
	if (ent->client->ps.pmove.pm_flags & PMF_DUCKED)
	{
		ent->s.frame = FRAME_crattak1 - (ent->client->ps.gunframe & 1);
		ent->client->anim_end = FRAME_crattak9;
	}
	else
	{
		ent->s.frame = FRAME_attack1 - (ent->client->ps.gunframe & 1);
		ent->client->anim_end = FRAME_attack8;
	}

	if (ent->client->ps.gunframe <= 9)
		shots = 1;
	else if (ent->client->ps.gunframe <= 14)
	{
		if (ent->client->buttons & BUTTON_ATTACK)
			shots = 2;
		else
			shots = 1;
	}
	else
		shots = 3;

	if (ent->client->pers.inventory[ent->client->ammo_index] < shots)
		shots = ent->client->pers.inventory[ent->client->ammo_index];

	if (!shots)
	{
		if (level.time >= ent->pain_debounce_time)
		{
			gi.sound(ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
			ent->pain_debounce_time = level.time + 1;
		}
		NoAmmoWeaponChange (ent);
		return;
	}

	additional_projectiles = ent->client->pers.weapon_mods[WEAP_CHAINGUN].additional_projectiles;
	greater_additional_projectiles = ent->client->pers.weapon_mods[WEAP_CHAINGUN].greater_additional_projectiles;
	modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_CHAINGUN].modified_projectile_speed;
	greater_modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_CHAINGUN].greater_modified_projectile_speed;

	if (additional_projectiles > 0 && greater_additional_projectiles > 0)
	{
		projectiles = 5;
	}
	else
	{
		projectiles = 1 + additional_projectiles + greater_additional_projectiles;
	}

	spread = 10.0f;
	damage_radius = 100.0f;
	speed = 500;
	modified_speed = modified_projectile_speed + greater_modified_projectile_speed;
	speed += modified_speed;

	if (speed < 100)
	{
		speed = 100;
	}

	if (ent->client->pers.weapon_mods[WEAP_CHAINGUN].increased_attack_frame > 0)
	{
		damage += damage * 0.20f;
	}

	if (is_quad)
	{
		damage *= 4;
		kick *= 4;
	}

	damage_total = SumDamageTotal(damage, DAMAGE_TYPE_CHAOS, &ent->client->pers.weapon_mods[WEAP_CHAINGUN]);

	for (i=0 ; i<3 ; i++)
	{
		ent->client->kick_origin[i] = crandom() * 0.35;
		ent->client->kick_angles[i] = crandom() * 0.7;
	}

	for (i=0 ; i<shots ; i++)
	{
		// get start / end positions
		AngleVectors (ent->client->v_angle, forward, right, up);
		r = 7 + crandom()*4;
		u = crandom()*4;
		VectorSet(offset, 0, r, u + ent->viewheight-8);
		P_ProjectSource (ent->client, ent->s.origin, offset, forward, right, start);

		fire_forbidden_rite(ent, start, forward, damage_total, speed, damage_radius);

		if (projectiles == 2)
		{
			VectorCopy(ent->client->v_angle, projectile_angles);
			projectile_angles[YAW] += spread;
			AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

			fire_forbidden_rite(ent, start, projectile_dir, damage_total, speed, damage_radius);
		}
		else if (projectiles == 3)
		{
			VectorCopy(ent->client->v_angle, projectile_angles);
			projectile_angles[YAW] -= spread;
			AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

			fire_forbidden_rite(ent, start, projectile_dir, damage_total, speed, damage_radius);

			VectorCopy(ent->client->v_angle, projectile_angles);
			projectile_angles[YAW] += spread;
			AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

			fire_forbidden_rite(ent, start, projectile_dir, damage_total, speed, damage_radius);
		}
		else if (projectiles == 5)
		{
			VectorCopy(ent->client->v_angle, projectile_angles);
			projectile_angles[YAW] -= spread * 2;
			AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

			fire_forbidden_rite(ent, start, projectile_dir, damage_total, speed, damage_radius);

			VectorCopy(ent->client->v_angle, projectile_angles);
			projectile_angles[YAW] -= spread;
			AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

			fire_forbidden_rite(ent, start, projectile_dir, damage_total, speed, damage_radius);

			VectorCopy(ent->client->v_angle, projectile_angles);
			projectile_angles[YAW] += spread;
			AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

			fire_forbidden_rite(ent, start, projectile_dir, damage_total, speed, damage_radius);

			VectorCopy(ent->client->v_angle, projectile_angles);
			projectile_angles[YAW] += spread * 2;
			AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

			fire_forbidden_rite(ent, start, projectile_dir, damage_total, speed, damage_radius);
		}
	}

	// send muzzle flash
	gi.WriteByte (svc_muzzleflash);
	gi.WriteShort (ent-g_edicts);
	gi.WriteByte ((MZ_CHAINGUN1 + shots - 1) | is_silenced);
	gi.multicast (ent->s.origin, MULTICAST_PVS);

	PlayerNoise(ent, start, PNOISE_WEAPON);

	if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )
		ent->client->pers.inventory[ent->client->ammo_index] -= shots;
}


void Weapon_Chaingun (edict_t *ent)
{
	static int	pause_frames[]	= {38, 43, 51, 61, 0};
	//	static int	fire_frames[]	= {5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 0};
	static int	fire_frames[]	= {5, 8, 11, 14, 18, 21, 0};

	Weapon_Generic (ent, 4, 31, 61, 64, pause_frames, fire_frames, Chaingun_Fire);
}


/*
======================================================================

SHOTGUN / SUPERSHOTGUN

======================================================================
*/

void weapon_shotgun_fire (edict_t *ent)
{
	vec3_t		start;
	vec3_t		forward, right;
	vec3_t		offset;
	int			damage = 12;
	int			kick = 8;
	int			i;
	int			base_knives = 6;

	int additional_projectiles;
	int greater_additional_projectiles;

	vec3_t projectile_angles;
	vec3_t projectile_dir;
	float spread;

	int modified_projectile_speed;
	int greater_modified_projectile_speed;
	int modified_speed;
	int speed;

	damage_total_t damage_total;

	if (ent->client->ps.gunframe == 9)
	{
		ent->client->ps.gunframe++;
		return;
	}

	AngleVectors (ent->client->v_angle, forward, right, NULL);

	VectorScale (forward, -2, ent->client->kick_origin);
	ent->client->kick_angles[0] = -2;

	VectorSet(offset, 0, 8,  ent->viewheight-8);
	P_ProjectSource (ent->client, ent->s.origin, offset, forward, right, start);

	if (is_quad)
	{
		damage *= 4;
		kick *= 4;
	}

	additional_projectiles = ent->client->pers.weapon_mods[WEAP_SHOTGUN].additional_projectiles;
	greater_additional_projectiles = ent->client->pers.weapon_mods[WEAP_SHOTGUN].greater_additional_projectiles;
	modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_SHOTGUN].modified_projectile_speed;
	greater_modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_SHOTGUN].greater_modified_projectile_speed;

	if (additional_projectiles > 0 && greater_additional_projectiles > 0)
	{
		base_knives += 5;
	}
	else
	{
		base_knives += additional_projectiles + greater_additional_projectiles;
	}

	spread = 10.0f;
	speed = 700;
	modified_speed = modified_projectile_speed + greater_modified_projectile_speed;
	speed += modified_speed;

	if (speed < 100)
	{
		speed = 100;
	}

	damage_total = SumDamageTotal(damage, DAMAGE_TYPE_PHYSICAL, &ent->client->pers.weapon_mods[WEAP_SHOTGUN]);

	for (i = 0; i < base_knives; i++)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += crandom() * spread;
		projectile_angles[PITCH] += crandom() * spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_ethereal_knives(ent, start, projectile_dir, damage_total, speed);
	}

	if (base_knives == 7)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_ethereal_knives(ent, start, projectile_dir, damage_total, speed);
	}
	else if (base_knives == 8)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_ethereal_knives(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_ethereal_knives(ent, start, projectile_dir, damage_total, speed);
	}
	else if (base_knives == 11)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread * 2;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_ethereal_knives(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_ethereal_knives(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_ethereal_knives(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread * 2;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_ethereal_knives(ent, start, projectile_dir, damage_total, speed);
	}

	// send muzzle flash
	gi.WriteByte (svc_muzzleflash);
	gi.WriteShort (ent-g_edicts);
	gi.WriteByte (MZ_SHOTGUN | is_silenced);
	gi.multicast (ent->s.origin, MULTICAST_PVS);

	ent->client->ps.gunframe++;
	PlayerNoise(ent, start, PNOISE_WEAPON);

	if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )
		ent->client->pers.inventory[ent->client->ammo_index]--;
}

void Weapon_Shotgun (edict_t *ent)
{
	static int	pause_frames[]	= {22, 28, 34, 0};
	static int	normal_fire_frames[] = {8, 9, 0};
	static int  increased_fire_frames[] = {8, 9, 10, 0};

	int fire_frames;

	if (ent->client->pers.weapon_mods[WEAP_SHOTGUN].increased_attack_frame > 0)
	{
		fire_frames = increased_fire_frames;
	}
	else
	{
		fire_frames = normal_fire_frames;
	}

	Weapon_Generic(ent, 7, 18, 36, 39, pause_frames, fire_frames, weapon_shotgun_fire);
}


void weapon_supershotgun_fire (edict_t *ent)
{
	vec3_t		start;
	vec3_t		forward, right;
	vec3_t		offset;
	vec3_t		v;
	int			damage = 60;
	int			kick = 12;

	int additional_projectiles;
	int greater_additional_projectiles;

	vec3_t projectile_angles;
	vec3_t projectile_dir;
	float spread;

	int modified_projectile_speed;
	int greater_modified_projectile_speed;
	int modified_speed;
	int speed;

	vec3_t end;
	vec3_t arrow_start;
	trace_t tr;
	int arrows = 10;
	int i;
	damage_total_t damage_total;

	AngleVectors (ent->client->v_angle, forward, right, NULL);

	VectorScale (forward, -2, ent->client->kick_origin);
	ent->client->kick_angles[0] = -2;

	VectorSet(offset, 0, 8,  ent->viewheight-8);
	P_ProjectSource (ent->client, ent->s.origin, offset, forward, right, start);

	VectorMA(start, 1200, forward, end);
	tr = gi.trace(start, NULL, NULL, end, ent, MASK_SHOT);

	additional_projectiles = ent->client->pers.weapon_mods[WEAP_SUPERSHOTGUN].additional_projectiles;
	greater_additional_projectiles = ent->client->pers.weapon_mods[WEAP_SUPERSHOTGUN].greater_additional_projectiles;
	modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_SUPERSHOTGUN].modified_projectile_speed;
	greater_modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_SUPERSHOTGUN].greater_modified_projectile_speed;

	if (additional_projectiles > 0 && greater_additional_projectiles > 0)
	{
		arrows += 5;
	}
	else
	{
		arrows += additional_projectiles + greater_additional_projectiles;
	}

	spread = 60.0f;
	speed = 800;
	modified_speed = modified_projectile_speed + greater_modified_projectile_speed;
	speed += modified_speed;

	if (speed < 100)
	{
		speed = 100;
	}

	if (is_quad)
	{
		damage *= 4;
		kick *= 4;
	}

	damage_total = SumDamageTotal(damage, DAMAGE_TYPE_PHYSICAL, &ent->client->pers.weapon_mods[WEAP_SUPERSHOTGUN]);

	for (i = 0; i < arrows; i++)
	{
		VectorCopy(tr.endpos, arrow_start);
		arrow_start[0] += crandom() * spread;
		arrow_start[1] += crandom() * spread;
		arrow_start[2] += 200.0f;

		fire_arrow_rain(ent, arrow_start, damage_total, speed);
	}

	// send muzzle flash
	gi.WriteByte (svc_muzzleflash);
	gi.WriteShort (ent-g_edicts);
	gi.WriteByte (MZ_SSHOTGUN | is_silenced);
	gi.multicast (ent->s.origin, MULTICAST_PVS);

	ent->client->ps.gunframe++;
	PlayerNoise(ent, start, PNOISE_WEAPON);

	if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )
		ent->client->pers.inventory[ent->client->ammo_index] -= 2;
}

void Weapon_SuperShotgun (edict_t *ent)
{
	static int	pause_frames[]	= {29, 42, 57, 0};
	static int	normal_fire_frames[] = { 8, 0 };
	static int  increased_fire_frames[] = { 8, 9, 0 };

	int fire_frames;

	if (ent->client->pers.weapon_mods[WEAP_SUPERSHOTGUN].increased_attack_frame > 0)
	{
		fire_frames = increased_fire_frames;
	}
	else
	{
		fire_frames = normal_fire_frames;
	}

	Weapon_Generic(ent, 7, 18, 36, 39, pause_frames, fire_frames, weapon_supershotgun_fire);
}



/*
======================================================================

RAILGUN

======================================================================
*/

void weapon_railgun_fire (edict_t *ent)
{
	vec3_t		start;
	vec3_t		forward, right;
	vec3_t		offset;
	int			damage;
	damage_total_t damage_total;

	int projectiles;
	int additional_projectiles;
	int greater_additional_projectiles;

	vec3_t projectile_angles;
	vec3_t projectile_dir;
	float spread;

	int modified_projectile_speed;
	int greater_modified_projectile_speed;
	int modified_speed;

	if (!(ent->client->buttons & BUTTON_ATTACK))
	{
		ent->client->ps.gunframe++;
		return;
	}

	if (ent->client->pers.inventory[ent->client->ammo_index] < 1)
	{
		ent->client->ps.gunframe++;
		NoAmmoWeaponChange(ent);

		return;
	}

	if (deathmatch->value)
	{	// normal damage is too extreme in dm
		damage = 100;
	}
	else
	{
		damage = 5;
	}

	if (is_quad)
	{
		damage *= 4;
	}
	
	AngleVectors (ent->client->v_angle, forward, right, NULL);
	VectorSet(offset, 0, 7,  ent->viewheight-8);
	P_ProjectSource (ent->client, ent->s.origin, offset, forward, right, start);

	additional_projectiles = ent->client->pers.weapon_mods[WEAP_RAILGUN].additional_projectiles;
	greater_additional_projectiles = ent->client->pers.weapon_mods[WEAP_RAILGUN].greater_additional_projectiles;
	modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_RAILGUN].modified_projectile_speed;
	greater_modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_RAILGUN].greater_modified_projectile_speed;

	if (additional_projectiles > 0 && greater_additional_projectiles > 0)
	{
		projectiles = 5;
	}
	else
	{
		projectiles = 1 + additional_projectiles + greater_additional_projectiles;
	}

	spread = 10.0f;
	modified_speed = modified_projectile_speed + greater_modified_projectile_speed;
	damage *= 1.0f + (modified_speed / 1000.0f);

	damage_total = SumDamageTotal(damage, DAMAGE_TYPE_FIRE, &ent->client->pers.weapon_mods[WEAP_RAILGUN]);

	fire_scorching_ray(ent, start, forward, damage_total);

	if (projectiles == 2)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_scorching_ray(ent, start, projectile_dir, damage_total);
	}
	else if (projectiles == 3)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_scorching_ray(ent, start, projectile_dir, damage_total);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_scorching_ray(ent, start, projectile_dir, damage_total);
	}
	else if (projectiles == 5)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread * 2;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_scorching_ray(ent, start, projectile_dir, damage_total);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_scorching_ray(ent, start, projectile_dir, damage_total);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_scorching_ray(ent, start, projectile_dir, damage_total);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread * 2;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_scorching_ray(ent, start, projectile_dir, damage_total);
	}

	gi.WriteByte (svc_muzzleflash);
	gi.WriteShort (ent-g_edicts);
	gi.WriteByte (MZ_RAILGUN | is_silenced);
	gi.multicast (ent->s.origin, MULTICAST_PVS);

	PlayerNoise(ent, start, PNOISE_WEAPON);

	if (!((int)dmflags->value & DF_INFINITE_AMMO))
	{
		if (ent->client->ps.gunframe == 7)
		{
			ent->client->pers.inventory[ent->client->ammo_index]--;
		}
	}

	if (ent->client->ps.gunframe > 7)
	{
		ent->client->ps.gunframe = 4;
	}
	else
	{
		ent->client->ps.gunframe++;
	}
}


void Weapon_Railgun (edict_t *ent)
{
	static int	pause_frames[]	= {56, 0};
	static int	normal_fire_frames[] = { 4, 5, 6, 7, 0 };
	static int  increased_fire_frames[] = { 4, 5, 6, 7, 8, 0 };

	int fire_frames;
	int fire_last;

	if (ent->client->pers.weapon_mods[WEAP_RAILGUN].increased_attack_frame > 0)
	{
		fire_frames = increased_fire_frames;
		fire_last = 8;
	}
	else
	{
		fire_frames = normal_fire_frames;
		fire_last = 7;
	}

	Weapon_Generic(ent, 3, fire_last, 56, 61, pause_frames, fire_frames, weapon_railgun_fire);
}


/*
======================================================================

BFG10K

======================================================================
*/

void weapon_bfg_fire (edict_t *ent)
{
	vec3_t	offset, start;
	vec3_t	forward, right;
	int		damage;
	damage_total_t damage_total;

	int projectiles;
	int additional_projectiles;
	int greater_additional_projectiles;

	vec3_t projectile_angles;
	vec3_t projectile_dir;
	float spread;

	int modified_projectile_speed;
	int greater_modified_projectile_speed;
	int modified_speed;
	int speed;

	if (deathmatch->value)
		damage = 200;
	else
		damage = 40;

	if (is_quad)
		damage *= 4;

	damage_total = SumDamageTotal(damage, DAMAGE_TYPE_LIGHTNING, &ent->client->pers.weapon_mods[WEAP_BFG]);

	if (ent->client->ps.gunframe == 9)
	{
		// send muzzle flash
		gi.WriteByte (svc_muzzleflash);
		gi.WriteShort (ent-g_edicts);
		gi.WriteByte (MZ_BFG | is_silenced);
		gi.multicast (ent->s.origin, MULTICAST_PVS);

		ent->client->ps.gunframe++;

		PlayerNoise(ent, ent->s.origin, PNOISE_WEAPON);
		return;
	}

	// cells can go down during windup (from power armor hits), so
	// check again and abort firing if we don't have enough now
	if (ent->client->pers.inventory[ent->client->ammo_index] < 5)
	{
		ent->client->ps.gunframe++;
		return;
	}

	AngleVectors (ent->client->v_angle, forward, right, NULL);

	VectorScale (forward, -2, ent->client->kick_origin);

	// make a big pitch kick with an inverse fall
	ent->client->v_dmg_pitch = -10;
	ent->client->v_dmg_roll = crandom()*0.8;
	ent->client->v_dmg_time = level.time + DAMAGE_TIME;

	VectorSet(offset, 8, 8, ent->viewheight-8);
	P_ProjectSource (ent->client, ent->s.origin, offset, forward, right, start);

	additional_projectiles = ent->client->pers.weapon_mods[WEAP_BFG].additional_projectiles;
	greater_additional_projectiles = ent->client->pers.weapon_mods[WEAP_BFG].greater_additional_projectiles;
	modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_BFG].modified_projectile_speed;
	greater_modified_projectile_speed = ent->client->pers.weapon_mods[WEAP_BFG].greater_modified_projectile_speed;

	if (additional_projectiles > 0 && greater_additional_projectiles > 0)
	{
		projectiles = 5;
	}
	else
	{
		projectiles = 1 + additional_projectiles + greater_additional_projectiles;
	}

	spread = 10.0f;
	speed = 300;
	modified_speed = modified_projectile_speed + greater_modified_projectile_speed;
	speed += modified_speed;

	if (speed < 100)
	{
		speed = 100;
	}
	fire_spark(ent, start, forward, damage_total, speed);
	fire_spark(ent, start, forward, damage_total, speed);
	fire_spark(ent, start, forward, damage_total, speed);

	if (projectiles == 2)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_spark(ent, start, projectile_dir, damage_total, speed);
	}
	else if (projectiles == 3)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_spark(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_spark(ent, start, projectile_dir, damage_total, speed);
	}
	else if (projectiles == 5)
	{
		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread * 2;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_spark(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] -= spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_spark(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_spark(ent, start, projectile_dir, damage_total, speed);

		VectorCopy(ent->client->v_angle, projectile_angles);
		projectile_angles[YAW] += spread * 2;
		AngleVectors(projectile_angles, projectile_dir, NULL, NULL);

		fire_spark(ent, start, projectile_dir, damage_total, speed);
	}
	
	ent->client->ps.gunframe++;

	PlayerNoise(ent, start, PNOISE_WEAPON);

	if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )
		ent->client->pers.inventory[ent->client->ammo_index] -= 5;
}

void Weapon_BFG (edict_t *ent)
{
	static int	pause_frames[]	= {19, 32, 0};
	static int	normal_fire_frames[] = { 5, 0 };
	static int  increased_fire_frames[] = { 5, 6, 0 };

	int fire_frames;

	if (ent->client->pers.weapon_mods[WEAP_RAILGUN].increased_attack_frame > 0)
	{
		fire_frames = increased_fire_frames;
	}
	else
	{
		fire_frames = normal_fire_frames;
	}
	Weapon_Generic (ent, 4, 8, 32, 58, pause_frames, fire_frames, weapon_bfg_fire);
}


//======================================================================
