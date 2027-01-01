# RPMegaChopper gameplay: the baseline

How the original *RPMegaChopper* (`../RPMegaChopper/src`) plays, read from
its source, for the systems the sequel copies. Distances are in pixels and
speeds in pixels per frame (60 frames a second). "Landed height" is the
chopper's top when it sits on the ground (`GROUND_Y`); heights are measured
up from there.

Where the sequel departs from this on purpose, the last section says so.

## Hostages (`hostages.c`)

**Coming out.** A prison that has been breached lets one hostage out every
45 frames, at its door, but only while nobody stands within 8 px of the
doorway and a hostage slot is free. There are 16 slots and a hostage keeps
its slot while aboard, so at most 16 are out or aboard at once.

**Waiting.** Out of the prison a hostage walks to a waiting spot near it,
at 0.5 px/frame, and stands there waving.

**Seeing the chopper.** A hostage heads for the chopper's middle when the
chopper is **low** (its top within 64 px of landed height, flying or not)
and within 150 px. Otherwise it goes back to its waiting spot.

**Boarding.** When it arrives (within 8 px of the chopper's middle), it
climbs aboard if the chopper has landed, is within 12 px, and is not
crashing. A low hovering chopper draws a crowd underneath that waits for it
to land.

**Keeping apart.** A walking hostage stops if another stands or walks
within 12 px ahead of it in the direction it is going (hostages waving at
the home base don't count). So they line up instead of piling together.

**Crushing.** Coming down low (top within 14 px of landed height) but not
yet landed, and not holding *up*: any hostage under the chopper's middle,
within 8 px if the chopper faces the screen or 15 px if it faces sideways,
is killed.

**Unloading.** Landed in the home zone, the chopper lets one passenger off
every 30 frames, at its middle. Each runs for the home base door and is
saved the moment it gets there. The **last** one off stops at the door and
waves for 120 frames, then goes in. Only that one waves; the rest go
straight in.

**Animation.** A frame every 7 frames: running frames while walking, and
the two waving frames while standing still. The last one at the door
switches waving frames every 10 frames.

**Lost.** Shot (by the player's cannon, ±5 px wide, ±7 px tall), hit by a
falling tank shell, crushed, or aboard a chopper that goes down.

## Tanks (`tanks.c`, `ebullets.c`, `bomb.c`)

**When.** No tanks at all until 4 hostages are aboard or saved. Then every
prison's garage is filled with 2 tanks.

**Where from.** Only the prison nearest the chopper sends tanks, at most 2
on the map. Every 60 frames at most, it rolls one out from 320 px to the
left of the prison (if none of its tanks is on that side), else 320 px to
the right, but only if that spot is off screen (by 32 px).

**Moving.** 1 px/frame toward the chopper, but never more than 100 px from
its prison; stopped when within 4 px of being under the chopper; and
never within 45 px behind another tank. The turret points up-left, up or
up-right as the chopper is more than 20 px left, within 20 px, or more
than 20 px right.

**Leaving.** When another prison becomes the nearest, a tank goes back into
its own prison's garage (and can come out again later).

**Firing.** Only while on screen. Not for 20 frames after rolling out, and
for 30-60 frames after each shot; otherwise a 2% chance every frame. At most
2 shells in the air. The shell is aimed at a point 32 px above the
chopper's top, and leaves from the tank's middle at one of five angles,
picked from how steep that is:

| | up | steep | diagonal | shallow | low |
|---|---|---|---|---|---|
| speed across | 0 | 2.1 | 4.3 | 5.4 | 6.0 |
| speed up | 6.0 | 5.6 | 4.3 | 2.4 | 0.9 |

Gravity pulls shells down 0.125 px/frame each frame, so the steepest shot
climbs about 144 px and no higher: flying high is safe from tanks. A shell
hits the chopper within 12 px across and 8 px up or down of its middle, and
on its way down, close to the ground, it kills a hostage within 6 px.

**Destroying one.** The cannon does nothing to tanks. Only a bomb, and only
a bomb dropped from **more than 60 px** above landed height: such a bomb
falls to tank depth, where it destroys a tank within 20 px of the tank's
middle. Dropped lower, it bursts on the ground short of the tanks.

**Respawn.** A destroyed tank goes back into its prison's garage, and that
prison waits 300 frames (5 s) before sending another. Tanks never run out.

## Bombs (`bomb.c`)

Facing the screen, *fire* drops a bomb from the chopper's middle. One at a
time; each press drops one. It falls straight down at 3 px/frame (it does
not keep the chopper's speed), and bursts at the depth described above.
Bombs don't hurt hostages and don't open prisons (the cannon does that).

## The fighter jet (`jet.c`)

**When.** No jets until 24 hostages have come out of the prisons, and never
while the chopper is east of the safety line (about halfway between the
last prison and home). One jet at a time.

**Why.** Two timers, counted while no jet is out:
- **On the ground** more than 120 frames (2 s): from then on a 2% chance
  every frame of a **bomber**.
- **High up** (chopper's top within 75 px of the top of the screen) more
  than 240 frames (4 s): from then on a 2% chance every frame of a
  **fighter**.

Both timers reset when the jet comes, when the condition stops, and east of
the safety line.

**The run.** It comes in just off screen from a random side and flies
straight across at **4 px/frame**.
- The **bomber** flies 80 px above landed height. When the chopper is 68 px
  (±10) ahead of the jet's middle it lets go a bomb, which moves on at
  **2 px/frame** across and falls under gravity of **0.125 px/frame** each
  frame, starting from no speed down. It hits the chopper within 10 px of its
  middle, otherwise bursts on the ground.
- The **fighter** flies at the chopper's height. When the chopper is within
  100 px it fires one shot straight ahead at **6 px/frame**, which hits within
  10 px.

After its one attack the jet climbs away at 2 px/frame and is gone once off
screen. The cannon can shoot it down (within 12 px across, 8 px up or down,
of its middle). The jet itself doesn't collide with the chopper.

## The balloon (`balloon.c`)

**When.** One balloon, once 16 hostages have come out of the prisons.

**Appearing.** 64 px off screen to the left or right (a coin toss), but
never east of the safety line (then it tries the left), at 60 px above
landed height.

**Moving.** Toward the chopper's middle, 1 px/frame across and 0.5 up or
down, but never lower than 32 px above landed height, so it can't reach a
landed chopper. East of the safety line it turns back west.

**Hitting.** Touching the chopper (within 18 px both ways, middle to
middle) destroys both. Hit by the cannon (within 10 px across, 18 px up or
down, of its middle), it stops, drops (starting at 1 px/frame, gravity
0.125 px/frame each frame) and blows up on the ground.

**Respawn.** 300 frames (5 s) after it is destroyed, by either.

## Where the sequel departs on purpose

- **The controls:** the cannon and the bombs have a button each, and both
  work whichever way the chopper faces, and while it turns. (The original
  has one button: bombs facing the screen, the cannon facing sideways.) A
  press turns it all the way to the other side, in 16 frames, and it can be
  turned back halfway; it no longer stops facing the screen. Turning works in
  the air only, as in the original.
- **Flying backward** is half as fast (1.25 px/frame). Turned round at full
  speed, the chopper now slows to that; it used to keep its speed.
- **Four wait outside.** An opened prison lets four out. The rest stay inside
  until a chopper with room lands within 150 px of the door; then one comes
  out every 30 frames, never more than four at a time. (Opening the doors and
  coming back later emptied a prison at no risk.) Passengers no longer use up
  a slot: up to 12 can be out of the prisons, over the whole sector.
- **A limited load:** 60 rounds (held down, 7 s) and 8 bombs. On the helipad
  they come back at a round a frame and a bomb every 10 frames. A new chopper
  is full.
- **Crushing:** 12 px either side of the middle, in place of 8 facing the
  screen and 15 facing sideways.

- **Waiting spots:** the original sends each hostage to one of four spots
  near its prison by slot number, so they still bunch at the door. The
  sequel gives each of the four outside its own, 20 and 32 px either side of
  the door, the first ones out going furthest, so the doorway stays clear.
- **Keeping apart:** a hostage walking straight at another doesn't make it
  stop, so two can't freeze face to face.
- **Bombs open prisons** too, and the cannon still does.
- **Tanks don't twitch:** at the end of its leash a tank stops instead of
  turning back, and once parked under the chopper it stays put until the
  chopper is 12 px off. The turret swings with a little slack too.
- **The safety line is marked** by a border checkpoint with a second flag,
  halfway between the last prison and home.
- **The balloon** is a motorised barrage blimp (32x32) with a mine below
  it, facing the way it moves; its hit boxes are a little wider to match.
- **Tanks keep to their zone:** a prison sends its two tanks only once it
  has been opened and is the nearest, from just out of sight (300 px), on a
  schedule rather than the original's "4 hostages aboard" trigger: the
  first comes into view 8 s after the first prison you open is opened, 6 s
  at the second, 5 s at the third and fourth, the second tank 3 s later.
  Then, unlike the original, its tanks stay out in its zone (the prison
  +-200 px) for good: they patrol it slowly (+-140 px) until the chopper
  comes within 180 px, chase it (firing) but never past the zone's edge,
  and go back to patrolling 120 frames after losing it. So flying home from
  a far prison you pass the tanks of every zone you have opened. Every
  prison's tanks are tracked; only the two nearest the chopper move and
  show, and they swap in and out only out of sight. A destroyed tank goes
  back to its garage after 300 frames, to be rolled out again. Each time a
  tank comes into view it holds fire for 20 frames if the chopper is in the air
  (as the original, which counted from rolling out), so going by low draws
  fire, or for 120 if it is on the ground, and it only fires at a chopper within 120 px
  of it, so you see it coming and closing in before it shoots. A chopper on
  the ground is also told, 90 frames before one comes into view, and from
  which side.
- **Tank fire is aimed, and goes where the gun points:** while it chases, a
  tank tries eight launch angles (90 down to 20 degrees, all one speed), one
  a frame, in a quick simulation, and takes the one that reaches the
  chopper's height closest to where the chopper will be by then, leading its
  motion (wind and drafts included). Its gun turns there, a step every 2
  frames, allowing for how far both move meanwhile; it fires only once the gun has arrived, and the shell leaves from
  the gun's mouth. A chopper lower than the mouth, as on the ground, gets
  the one that comes back down closest to it: about 1.4 s in the air. Shells climb about 110 px at most, so a chopper with its top above
  about screen row 60 is out of reach, which is inside the jets' zone
  (above row 75): no height is safe from both. They fire more often than
  the original (2% a frame, as there, but after 24-48 frames' reload, not 30-59)
  with up to 3 shells in the air.
- **The bomber aims:** it works out how long its bombs take to fall to the
  chopper and how far they carry, and drops a stick of three, 16 px apart,
  centred on where the chopper will be. Each bursts on the ground and takes
  a chopper within 18 px that is on or near the ground. (The original
  dropped one bomb at a fixed lead.) Lifting off at the warning escapes.
- **The balloon** waits for 24 hostages out (not 16) and appears 128 px
  off screen (not 64).
- **Seeing the chopper:** a waiting hostage also comes when the chopper is
  low within 150 px of its own prison's door, not only of itself, so the
  ones waiting furthest out aren't left behind.
- **A longer world:** 4,608 px rather than 4,096, the extra between the
  last prison and home, with the border further east; tanks never roll
  out east of the border.
- **Blizzards** are new: now and then the far scenery whites out, snow
  blows across, and gusts push the chopper sideways (at full strength
  10/16 px/frame, gusting to 20/16: half its top speed) and, on another
  beat, up and down (up to 19/16 px/frame: holding *up* in the worst
  downdraft only just climbs).
- **The balloon at the border** backs off 80 px west before coming back,
  so it patrols along the line instead of hanging on it.
- **Jets** wait until the third prison has been opened (not 24 hostages
  out), and they are telegraphed: after 1.5 s up high (top above screen row 85) a warning to get low, a
  fighter from 3 s;
  when one is coming, "JET INBOUND!" and a reticle blinking for 1.5 s at
  the screen edge it will come from, at the height it will fly (locked
  when it sets off, so dropping away dodges it).
- **The cannon fires along the nose:** level, 16 degrees down or 9 up, the
  angles the chopper is drawn at.
- **The bar counts choppers in reserve,** without the one flying: 0 is the
  last chance.
- **The record** keeps how many people were saved in that game, too.
- **Sizes:** the sequel's chopper is 40x20, its tank 40x20, its jet 40x16,
  its balloon 16x32; distances "from the middle" use those.

## Level 2, the lakes: new enemies

The original had one level. The sequel's second sector (`src/level.c`
sets each level's pace) keeps the rules above but swaps the enemies:

- **Jeeps instead of tanks.** The same zones and schedule (7, 5, 4 and 4 s
  after each prison is opened), but they don't patrol: each drives to a
  post 140 px from its prison, on its side, and waits there, parked, until
  the chopper comes within 180 px. Then it chases (1.5 px/frame, never out
  of its zone), and goes back to its post 120 frames after losing it.
  Every bomb reaches them, whatever height it is dropped from (level 1's
  "only from high up" rule for tanks is off here). They fire bursts of three machine-gun rounds, 5 frames apart,
  from a gun that follows the chopper (8 angles, level to straight up),
  at where it will be, at 4 px/frame, which fly 25 frames (100 px),
  and only at a chopper within 100 px across and 100 px up. They hold fire
  after coming into view, and warn, as tanks do. The
  cannon kills one (anywhere on it, low over the ground), and so does any
  bomb. 10 points.
- **Rocket turrets instead of the balloon.** One stands on the roof of
  each prison, over the door, and is manned once that prison is opened: a
  32x24 launcher on a sandbag ring, its beacon blinking slowly. It aims
  low (35 degrees) or steep (65) at the chopper, and holds fire for 60
  frames each time it comes into view. Like level 1's jets, the launchers
  only go for a chopper up high, at the top of the jeeps' reach or above
  (its middle more than 76 px above a jeep: the two overlap by 24 px).
  After 30 frames up there, the nearest launcher on screen within 200 px
  across sends out a reticle ("MISSILE SITE TRACKING YOU - GET LOW!"),
  which sweeps onto the chopper at 4 px/frame each way, locks on, blinks
  for 24 frames with a warning tone (the beacon blinking fast), and the
  launcher fires. Getting low before then breaks the lock. The rocket
  leaves at 2.5 px/frame and steers for the chopper's middle for 60
  frames (changing speed by 1/8 px/frame each frame, at most 2.5 px/frame
  each way, the chopper's top speed), then flies straight and burns out
  after 150 frames. At most two in the air; 90 to
  150 frames' reload. The cannon or a bomb wrecks a launcher (25
  points), rebuilt after 15 s; the cannon also shoots rockets down (5
  points).
- **Worms instead of jets**, once two prisons are open. Landed away from
  home more than 90 frames, a 2% chance a frame that a worm starts
  tunnelling 150 px off, at 1.25 px/frame; it gives up after 240 frames.
  When it gets under the chopper's middle it bursts up for 56 frames and
  takes a chopper within 16 px that is low enough, and eats any hostage
  on foot within 16 px. Any bomb on its ridge,
  or the cannon while it is up, kills it (50 points).
- **Prisons roll vehicles out east** when the spot to the west is in view
  (the original waited), on every level.

## Level 3, the strait: thin ice

The numbers are in `src/foes3.c` and `levels[]` (`src/level.c`).

- **Uneven prisons.** 8, 12, 20 and 24 hostages, nearest to farthest: 64, as
  everywhere. The big ones take more than one trip.
- **Thin ice**, everywhere up to 80 px west of the border. A landed chopper
  loads the 64 px stretch it stands on: cracks after 2.5 s, worse ones
  after 4.5 s, each with a warning, and it breaks after 6.5 s. That takes the
  chopper, and every hostage on foot on the stretch. Off the ice, the load
  wears off at a third of the rate. Ice past the edge of the cracks is sound,
  so a hop of half a stretch is enough. The game remembers three stretches. A
  hole stays open for 8 s: landing in it is a crash, hostages stop at its edge,
  and none come out of a door it lies in front of. It freezes over cracked.
- **Hovercraft instead of tanks.** The same zones and posts as the jeeps, 6,
  5, 4 and 4 s after each prison is opened, and the jeeps' gun, but only for a
  low chopper: they fire within 64 px across and 50 px up to its middle, and
  the rounds fly 52 px. So 60 px above landed height is out of reach. They
  run at 1.75 px/frame, changing speed by only 1/16 px/frame each frame. For
  a chopper going by at more than 1.5 px/frame they make for a point ahead
  of it (96 px at its top speed), and overshoot when it turns back; under one
  that hovers or drifts they stop, and stay until it is 32 px off, so they can
  be bombed. The cannon or any bomb kills one. 20 points.
- **A gunship instead of jets**, once two prisons are open. After 1.5 s with
  the chopper 60 px or more above landed height, where the hovercraft can't
  reach, a warning says which side it comes from; it
  arrives 1 s later. It stays 112 px off to one side, facing the chopper, and
  follows its height at 0.8 px/frame (the chopper climbs at 1.25 and dives at
  1.75), never below row 128. Within 7 px of the chopper's height it fires
  three shots straight ahead, 8 frames apart, at 4.5 px/frame, then not
  for 70 frames. It leaves when the chopper has been below row 128 for 100
  frames, or crosses the border. Three cannon hits bring it down (10 points
  each, 100 for the last), or one bomb from above; flying into it destroys both.
  The next can come 15 s later.

## Level 4, the railway: a prison on a train

The numbers are in `src/foes4.c`. No vehicles: three prisons of 8, 16 and 24
hostages, nearest to farthest, each with a missile site, and a train with 16.

- **The train** comes out of the west tunnel (x 80) after 5 s, runs to the east
  one (x 3616, short of the border) at 1.5 px/frame, about 40 s, and comes back after
  15 s. Nothing destroys it. A bomb on the ground makes a crater in the track,
  one at a time; the train brakes over the last 48 px and stops short of it. A
  bomb on the engine stops it where it is. It stands for 20 s, the crater is
  mended and it goes on. It whistles leaving a tunnel, and 3 s before it sets off.
- **Its prison car** opens to a shot (within 12 px of the door's middle) or a bomb
  (20 px), only while it stands. Hostages get off only then, by the rule of four.
- **Run over:** moving, it destroys a chopper whose skids are lower than 6 px
  below its roof, and kills hostages on foot within 6 px of its front, so those
  beside it when it sets off are safe until it comes back. A chopper on the
  ground is warned at 360 px, 4 s.
- **Its gun** is the jeeps', for a chopper within 110 px across and 80 px up to
  its middle, with rounds that fly 116 px and 30 to 70 frames between bursts. A bomb puts it out
  for 10 s (25 points). In the last 3 s it blinks, there is a warning if it is in
  view, and it can be bombed again. It holds fire 2 s more for a landed chopper.
- **Missile sites**, manned from the start, for a chopper in the air at any
  height within 200 px. They hold fire for 40 frames after coming into view. The
  reticle closes at 5 px/frame, locks for 18 frames, and a level 2 rocket leaves straight for the
  chopper, but not while it is within 48 px across: at that range it
  hit before it could be seen. Then 60 to 100 frames' reload. The cannon or a bomb
  wrecks one (25 points), rebuilt after 10 s.
- **Searchlights**, six, between the prisons; the nearest to the middle of the
  screen is lit. It leans up to 31 degrees either way. It sees a chopper whose
  middle is more than 80 px up, and follows it, at 1.8 px/frame at the top of the
  sky. After 30 frames in the light, flak: a shell every 20 frames, 32 in the air,
  aimed where the chopper will be, the first 48 px to one side and each 16 px
  nearer. A burst within 14 px across and 12 up or down destroys the chopper. It goes on
  for 40 frames after the light loses it. The lamps can't be harmed.
- **Jets**, level 1's, once two prisons are open: a bomber for a chopper
  landed more than 2 s, which is otherwise safe beside a wrecked missile site, and a
  fighter for one up high for 3 s.

## Points and extra choppers, every level

Points are for people: 250 for each hostage home and 200 more when the sector
is clear. A prison is 100, once; enemies are 5 to 100 (README.md has them
all), as most come back in seconds. An extra chopper, to 9 at most, is for
every 40 hostages brought home in a game, never for points, so there is
nothing to be had by destroying the same tank again and again.

## Going round again

After the last level the game goes back to the first, harder each time
round: vehicles about a second sooner; jets, worms or gunships a prison
earlier; storms at full strength; ice that breaks in 4.9 s, and a gunship
every 9 s; a train at 1.75 px/frame that stands for 15 s.
