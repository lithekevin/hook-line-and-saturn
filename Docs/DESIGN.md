# Hook, Line & Saturn: design

A co-op incremental game for 1 to 4 players, made in Unreal Engine 5.9 with C++.

You live on a very small planet. Things drift past. You harpoon one, swing it through the rest until the
line is full, and let the whole lot crash into your home. Home gets bigger, so bigger things come by.
The last catch is Saturn.

## What must be true

1. **Swinging feels great.** Clunk, whoosh, pluck-pluck-pluck, let go, BOOM, coins everywhere. Something happens every half second.
2. **Home visibly grows.** From a 14 m pebble with a lighthouse to a green planet with moons.
3. **There is always a choice.** Systems feed each other; none is a chore.
4. **Together is better, alone is fine.** Everything is shared. Two hauls that meet in the air knock everything around them out of the sky.
5. **Dry humour.** Slapstick physics, deadpan captions. You will be flattened by a piano.

## Tone and look

Retro angler's almanac meets 1960s space-age travel poster.
- World: chunky flat-shaded low-poly, soft bevels, saturated but slightly dusty colours, glowing accents, rich painted nebula skies.
- Interface: cream paper cards with navy ink, coral and mustard accents; the star chart is an antique celestial map.
- Never: neon-on-black sci-fi HUD, purple gradients, glassmorphism.

Palette: ink `#1B2240`, night `#0E1430`, paper `#F6E9CF`, paper-shade `#E6D3AE`, coral `#E8533F`, mustard `#E9A820`, sea `#2C8C84`, sky `#7FC4D6`, rose `#D9778B`.

## The swing

Hold the left button: the harpoon grabs the nearest thing. Keep holding: it is a wrecking ball that follows the crosshair like
a weight on a spring. Whatever it hits comes loose and sticks to it. Let go: everything comes down at once.

- **Cast**: fast and forgiving. It repeats by itself while the button is held.
- **Swing**: hits are judged as they look from the camera (angles), the depth takes care of itself. Fast swings hit harder; with
  Crack the Whip they are critical. The fuller the line, the heavier it follows.
- **Greed**: the line holds N things. Each one makes all of them worth 10% more. More than N is allowed: Full line x1.2,
  Overloaded x1.35 from 1.25 N, Ridiculous x1.6 from 1.5 N. But from N on the line tears, the faster the more hangs on it.
  A torn line pays the plain value of everything and nothing else.
- **Slam**: let go and it falls close by, or look at the ground and whip it down for up to +30%, for example into a Crusher Bowl.
- **Knocked down** things (bombs, splinters, moons, birds, quakes) fall to the planet by themselves and pay the plain value.
- **Feeding frenzy**: hits fill a bar. When it is full: ten seconds without tearing, everything breaks at the first hit and pays
  double, shoals pour in.
- **Conkers**: two players' hauls that meet in the air make a shock wave.
- **Moons** are whole hauls kept in orbit. They pass over home, a quarter of the time within reach, and knock down what they meet.
  With Moon Walk a click on one pulls you up onto it: the line reaches 40% further there, shoals come to that height, and whatever
  is let go counts as whipped. Jump takes you back down.

| class | when it is hit |
|---|---|
| rock | sticks |
| metal | sticks and makes the haul magnetic: things close by jump onto it, up to a full line |
| ice | bursts into splinters that hit others. Needs no room on the line |
| crystal | shatters, the whole haul is worth more (+0.25). Needs no room |
| living | swims about, sticks, fills the frenzy bar four times as fast |
| weird | sticks, worth three |
| fridge, and others with a red ring | explodes: everything around is knocked down |
| comet | crosses the sky quickly, worth five |
| giant | takes several hits, then comes down by itself |

## Loop

- **Half a second:** hit something. **Six seconds:** a slam. **Twenty:** an upgrade, bought with 1 to 7 without stopping.
- **Half a minute:** a star that changes how you play (boomerang, quake, geyser, lightning, bolas), a machine, a contract, a frenzy,
  something happening in the sky.
- **Planet (about a quarter of an hour):** grow until the sector's Whopper can be called. It holds on to mooring posts, three for
  Halley's Comet, six for Saturn, one more for each friend. A single hit only ever takes so much off a post (`SatSwing::PostMost`),
  so the fight is about swinging hard and often, not about numbers. With every post it loses it turns faster, the other way round,
  and throws rocks. Knock all of them loose within four minutes, then heave together on the beat.
  It comes to where the crew is. Whoever is on a moon or on another part of the planet flies over by themselves (`ASatPawn::Gather`),
  or a big planet would have most of the crew miss the fight, and moons make room for it.
- **Game (an evening):** landing a Whopper sets off a supernova. Everything becomes Stardust, which buys permanent perks. Five
  sectors, ending with Saturn. After that the last sector can be played again, faster each time.

Test players need 48 to 66 minutes from the first pebble to Saturn, 9 to 15 per planet, the clumsiest the longest. They never read,
look around or think, so a person needs longer: one and a half to two hours is an estimate, not a measurement. A crew of two to four
is about a third faster (`FSatRules::CrewMass`).

## Numbers

- Planet mass `M` starts at 1,000 kg. Saturn is 5.7e26 kg. `L = log10(M)`.
- Planet radius in metres: `14 + 5.5 * (L - 3)`. About 140 m at the end.
- The sky refills the faster the emptier it is (`ASatSky::ServerTick`): with every star lit a player clears it in seconds, and a bare
  sky is no fun.
- Things come in tiers, one per power of ten of the planet's mass. `T` = tenfolds of the first tonne = `L - 3`.
- What a haul adds is a share of what the planet weighs (`FSatRules::Swallow`): an ordinary full line gives about 16% at first and
  a bit less later. Better hauls count with their square root, so one lucky haul never skips a planet.
- Prices are written in "what a full haul pays at that size" (`SatScale::Income`), loot per thing grows by `LootGrow` per tenfold,
  what it takes to knock something loose by `HeftGrow` (both per sector, `FSatData::Sector`). The Sack, stars, moons and machines
  close the gap in the loot, the Rod the one in strength. If one of the two curves is off by 10%, the end of a sector drags or runs away.
- How much a haul adds also differs per sector (`Grow`), because later trips start with better upgrades.
- Streak +2% for each slam in a row that did not tear (35 s to keep it).
- Each slam also shakes 1.2 seconds of machine output loose, times the root of the haul's multiplier.
- While nobody plays, machines work at half speed for up to 8 hours.
- Everything that depends on numbers lives in `Source/Saturn/Core` (`SatData.cpp`, `SatRules.cpp`, `SatSwing.h`). `Tools/fast.sh`
  lets test players play the real game about 25 times faster than the clock and prints a line about the balance for every minute.
  What to look for: hauls every 4 to 9 s that fill the line, `$` (loot per haul against the price scale) between 0.3 and 5, `power`
  (below 0.1 everything takes ten hits) between 0.2 and 3, one tenfold per minute.

## Resources

| id | name | colour | mostly from |
|---|---|---|---|
| ore | Ore | #F08A3C | rock |
| ice | Ice | #7FD6F2 | ice bodies |
| alloy | Alloy | #B9C0D9 | junk and metal |
| crystal | Crystal | #E85DB0 | crystal bodies |
| life | Life | #7CCB5B | living things |
| stardust | Stardust | #FFD25E | supernova (permanent) |
| pearl | Pearls | #FBE3E6 | contracts and feats, buys hats (permanent) |

Weird things give a bit of everything.

## Things in the sky

Bands: A = tiers 0-4, B = 5-9, C = 10-14, D = 15-19, E = 20-24.
Every species also exists as Golden (10x value) and Cosmic (rainbow, 40x), for the Almanac.
They come in shoals of the same kind that swing through together.

| id | name | class | band | special |
|---|---|---|---|---|
| petrock | Pet Rock | rock | A |  |
| potato | Space Potato | rock | B |  |
| snowman | Contact Binary | rock | C |  |
| moonlet | Stray Moon | rock | D |  |
| rogue | Rogue Planet | rock | E |  |
| hailstone | Hailstone, Large | ice | A | splinters |
| snowball | Dirty Snowball | ice | B | splinters |
| iceberg | Lost Iceberg | ice | C | splinters |
| frostmoon | Frost Moon | ice | D | splinters |
| icegiant | Ice Giant, Small | ice | E | splinters |
| satellite | Dead Satellite | metal | A | magnetic |
| fridge | Fridge, Contents Unknown | metal | A | explodes |
| roadster | Somebody's Convertible | metal | A | magnetic |
| booster | Spent Booster | metal | B | magnetic |
| station | Derelict Station | metal | C | magnetic |
| ironmoon | Iron Moon | metal | D | magnetic |
| dyson | Half a Dyson Sphere | metal | E | magnetic |
| geode | Geode | crystal | A | shatters |
| prism | Prism Cluster | crystal | B | shatters |
| diamond | Diamond in the Rough | crystal | C | shatters |
| glassmoon | Glass Moon | crystal | D | shatters |
| gemplanet | Diamond Planet | crystal | E | shatters |
| jelly | Moon Jelly | life | A | feeds the frenzy |
| manta | Void Manta | life | B | feeds the frenzy |
| whale | Star Whale | life | C | feeds the frenzy |
| tardigrade | Colossal Tardigrade | life | D | feeds the frenzy |
| turtle | World Turtle | life | E | feeds the frenzy |
| boot | Old Boot | weird | A | worth three |
| teapot | Russell's Teapot | weird | A | worth three |
| piano | Grand Piano | weird | B | worth three |
| duck | Rubber Duck | weird | C | worth three |
| slab | Suspicious Slab | weird | D | worth three |
| disco | Disco Planet | weird | E | worth three |

Whoppers: `halley` Halley's Comet, `ceres` Ceres, `pluto` Pluto, `mars` Mars, `saturn` Saturn.

## Sectors

| id | name | rule | whopper | sky |
|---|---|---|---|---|
| orbit | Low Orbit | a bit of everything | halley | deep teal and navy, warm horizon glow |
| rust | The Rust Belt | mostly rock and scrap, everything adds 30% more mass | ceres | burnt orange, umber, dusty gold |
| reef | Kuiper Reef | more living things, and they pay double | pluto | aquamarine, violet, sea-green |
| rapids | The Inner Rapids | things drift 50% faster, twice as much happens in the sky | mars | hot coral, magenta, sun-yellow |
| rings | The Rings | everything pays half as much again | saturn | cream and honey bands over midnight blue |

## Machines

Placed by hand, free to move. The number of plots grows with the planet. Neighbours are machines within 9 m.
One level per type (exponential cost), several copies per type.

| id | name | makes | neighbours |
|---|---|---|---|
| lighthouse | Lighthouse | home; holds the lure | unique, always there |
| drill | Drill | Ore | +30% per Crusher Bowl or Drill |
| crusher | Crusher Bowl | hauls landing in it pay x1.5 and up | |
| scrapper | Scrap Magnet | Alloy | +40% per Drill |
| condenser | Dew Catcher | Ice | +40% per Greenhouse, -50% next to a Kiln |
| kiln | Crystal Kiln | Crystal | +40% per Drill, +40% per Scrap Magnet |
| greenhouse | Greenhouse | Life | +50% per Dew Catcher, -50% next to a Kiln or Press |
| press | Gravity Press | Mass | +20% per different neighbour |
| autocaster | Autocaster | hooks small stuff by itself, mostly good for growing | wants 20 m between Autocasters |

## Star chart (per run) and Nebula (permanent)

Six constellations, eight stars each. About every second star is a new trick instead of a number: the Angler (line, boomerang,
skewer, whip, bolas), the Forge (quake, machines), the Shepherd (moons), the Magpie (greed, birds, jet boots), the Gardener
(frenzy, geysers, sheep), the Siren (what drifts past, bombs, lightning).
The Nebula is the permanent tree, bought with Stardust.

## Together

- Everybody swings a line of their own. Two hauls that meet in the air are Conkers: a shock wave, and frenzy for all.
- With every friend things get 30% heavier and the sky 75% fuller, and a haul adds less (1 / crew^0.9). The frenzy bar and the streak are shared.
- Everyone picks a trade: Angler, Engineer, Magpie, Stargazer. Each has an ability.
- The host's planet and save count. Guests keep their name, trade and hat.
- You can hook a friend. You can also drop thirty rocks on a friend. They get better.

## How it works over the network

- One listen server, up to four players. The host's game decides about money, catches and machines; each player walks and aims on their own computer and tells the host 30 times a second.
- Whoever swings decides what they hit and tells the host at once, so a slow line does not spoil the feeling. The host checks reach and
  strength and does the sums.
- Things in the sky are a number and a start time. Everybody computes the same path from them, so a full sky costs next to nothing.
- Three ways in: Steam (join code, works through routers), the finder on the local network (UDP 24790), or an address (UDP 24777).

## File conventions for art

One master material reads everything from the mesh, so every object is a single draw call per type:
- Vertex colour RGB = base colour (sRGB values), alpha = glow (0 none, 1 full emissive).
- UV0 = (roughness, metallic).
- Vertex colour exactly (1, 0, 1) = "team colour", replaced by the player's colour.
- Metres, Z up, **+X forward**.
