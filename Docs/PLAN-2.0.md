# Version 2.0: the swing

Why: the player tried 1.0 for nine minutes (30 catches, one every 19 s, one machine, no star, no moon, no contract, never a
snapped line) and said: the loop is repetitive, the fishing is not engaging, and it does not give the satisfaction of a good
incremental game. 1.0 is kept in `Backups/1.0` (source, zip, the player's save).

## The new core

**Hold the left button: the harpoon grabs the nearest thing. Keep holding: it is a wrecking ball that follows your aim.
Whatever it hits comes loose and sticks to it. Let go: everything comes crashing down at once.**

1. *Cast*: fast, forgiving (wide cone), repeats by itself while the button is held.
2. *Swing*: the haul follows the crosshair like a weight on a line: heavy, with overshoot. Hits are judged as they look from the
   camera (angles), the depth takes care of itself. Fast swings hit harder.
3. *Greed*: the line holds N things (pips). Every thing makes all of them worth more (+10% each). More than N is allowed and pays
   a better grade (Full line x1.2, Overloaded x1.35 from 1.25 N, Ridiculous x1.6 from 1.5 N), but the line starts to tear.
   If it tears, everything falls down by itself, without any bonus.
4. *Slam*: let go and it falls close by; or whip it down onto the ground yourself for up to +30%, for example into a Crusher Bowl.
   One big bang, one crater, one fountain of chunks that fly to you by themselves.

What things do when they are hit (one look has to be enough):
| kind | what happens |
|---|---|
| rock | sticks |
| metal | sticks, and the haul becomes magnetic: things close by jump onto it |
| ice | bursts into splinters that hit others. Needs no room on the line |
| crystal | shatters, the whole haul is worth more (+0.25). Needs no room |
| living | swims about, sticks, fills the frenzy bar five times as fast |
| weird | sticks, worth three |
| fridge, booster, station, dyson | explodes: everything around is knocked down to the planet |
| comet | crosses the sky quickly, worth five |
| giant | takes several hits, then comes down by itself |

Knocked down (by bombs, splinters, shock waves, moons, birds) = falls to the planet by itself and pays the plain value.

**Feeding frenzy**: hits fill a bar; when it is full everybody has 10 seconds in which the line cannot tear, everything breaks
at the first hit, everything pays double and shoals pour in.
**Conkers**: two players' hauls that meet in the air make a shock wave (crew of two or more).

## Rhythm that has to come out
- something every 0.5 s (hit), 6-8 s (slam), 20 s (upgrade), 30-45 s (star, machine, new toy), 2 min (frenzy, event), 25 min (Whopper)
- first upgrade after the first slam, first star before 2 min, first machine before 2 min, chart opens at 4 t
- sector 1 about 25 min, whole trip about 2.5 h alone

## Buying
Upgrades are bought with 1-7 while playing (a strip at the bottom shows price and progress). Emotes move to F1-F4.

## Work list
- [x] swing on the owner's machine, haul in the sky, slam as one group
- [x] shoals, giants, comets, what each kind does
- [x] HUD: line gauge, multiplier, grades, buying strip, frenzy bar, giants' health
- [x] rules and tables: stats, upgrades, 48 stars, perks, contracts, feats, events; save version 2 (old planets keep the
      almanac, pearls and hats, the run starts again, the old file is kept)
- [x] balance. The separate pace simulator is gone: it said other things than the game. `Tools/fast.sh` lets test players play the
      real game instead
- [x] sounds: knocks per kind, rising plucks, whoosh, explosion, frenzy, conkers (length and level checked, never heard by anybody)
- [x] Whopper with swings, moons, birds, autocasters, boomerang, second haul, quake, geyser
- [x] test player that swings
- [x] docs, version 2.0

What came out differently: a sector takes a quarter of an hour instead of 25 minutes, because the loop is so much denser. Living
things feed the frenzy four times as fast, not five. Mooring posts take a fixed share of damage per hit, or a strong rod ends the
fight in seconds. Whole campaigns with test players also turned up things no short test had shown: moons were hardly ever within
reach (they pass over home now), a harpoon that missed could carry somebody up to one, where nothing came by any more, the sky ran
empty once every star was lit, and on a big planet half of a crew missed the big fight (now they fly over).
