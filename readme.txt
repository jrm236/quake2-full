# Quake 2 ARPG Mod

This mod changes quake2 into a POE / Diablo 2 inspired ARPG with random weapon drops and enemy resistances.

## Accessing the mod

To install the mod:
Download and Extract quake2mod
Place the extracted quake2mod into your Quake2 folder, which has quake2.exe
Either: 
- Create a shortcut of quake2.exe and right-click and go to properties. Inside the shortcut tab and in target add +set game quake2mod and apply.
- Launch quake2 and inside the console do "game quake2mod".

**Additions:**
- Enemies now drop random weapons on the ground.
- Dropped weapons can have varying rarity tiers.
- Depending on the rarity, weapons can have 0 / 2 / 4 total modifiers.
- There are over 20 new modifiers that can spawn on weapons.
- Each weapon now has its own damage type and can gain additional damage types through weapon modifiers
- Enemies also have a health bar and resistances which affect the damage of your weapons based on their damage type.
- Hit fn + f1 to open up the help screen for additional info.

**Weapon Changes:**
- Blaster (Fireball)
    Now functions like a fireball projectile that has radius damage on impact and inflicts ignite on enemies.
- Shotgun (Ethereal Knives)
    Tosses multiple "knives" that inflict sunder on hit.
- Super Shotgun (Rain of Arrows)
    Rains arrows from the sky which explode and inflict sunder on hit.
- Machinegun (Ice Spear)
    Fires an initially slow moving projectile that gains a burst of speed and inflicts chill on hit.
- Chaingun (Forbidden Rite)
    Lobs dark projectiles that explode on impact and inflict poison on hit.
- Grenades (Poison Concoction) 
    Lobs a grenade that lasts on the floor for a few seconds, inflicting those within the radius with poison.
- Grenade Launcher (Explosive Trap)
    Lobs a mine on the ground that activates after a short period of time and explodes once enemies are within its radius inflicting ignite.
- Rocket Launcher (Eye of Wnter)
    Fires a projectile that fires smaller shards which rotate around it, inflicting chill on hit.
- Railgun (Scorching Ray)
    Shoots out a beam which ignites enemies.
- BFG (Spark)
    Fires multiple projectiles that move randomly and inflict shock on hit.

**Ailments:**
- Poison
  Deals damage over a long period of time.
- Chill
  Slows enemies for a duration.
- Ignite
  Damages enemies quickly over a short period of time.
- Shock
  Increases all damage dealt to an enemy.
- Sunder
  Reduces the elemental resistances of an enemy.



## Additional Info
This is the complete source code for Quake 2, version 3.19, buildable with
visual C++ 6.0.  The linux version should be buildable, but we haven't
tested it for the release.

The code is all licensed under the terms of the GPL (gnu public license).  
You should read the entire license, but the gist of it is that you can do 
anything you want with the code, including sell your new version.  The catch 
is that if you distribute new binary versions, you are required to make the 
entire source code available for free to everyone.

The primary intent of this release is for entertainment and educational 
purposes, but the GPL does allow commercial exploitation if you obey the 
full license.  If you want to do something commercial and you just can't bear 
to have your source changes released, we could still negotiate a separate 
license agreement (for $$$), but I would encourage you to just live with the 
GPL.

All of the Q2 data files remain copyrighted and licensed under the 
original terms, so you cannot redistribute data from the original game, but if 
you do a true total conversion, you can create a standalone game based on 
this code.

Thanks to Robert Duffy for doing the grunt work of building this release.

John Carmack
Id Software


