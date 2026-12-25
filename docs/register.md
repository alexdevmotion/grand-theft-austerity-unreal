# Register

What is missing, what needs permission, and what was changed on purpose. Sources and licences of everything that is here are in [provenance](provenance.md).

## Recordings

| What | Now | Needed |
| --- | --- | --- |
| „S-a dat apă!” and „Închide, că se duce!” | Two processed synthetic voices | Two actors |
| Lines of the four new story systems, the panels and most of București ’89 | Text only, as most of 1989 was in the original | Romanian recordings |
| Songs, stings and many effects | CC0 and synthetic replacements, plainer than the original game's | The original recordings can be imported locally, see [provenance](provenance.md). Publishing them needs another licence |
| 58 *Ce ne enervează* extracts | Left out of the repository and of every app. Captions exist | The owner's confirmation that the show's approval covers the remake. Use in promotion is a separate question |
| Engines | All 32 voices are built from eight CC0 recordings and synthesis | A recording of each car |
| Miliția radio in a pursuit | Three calls | More calls |

## Permissions

- Car makers' names and badges appear as in the original. The project has no licence from their owners.
- The Gemini recordings: the Gemini API terms contain no bar that we found. The Google APIs terms and the generative AI use policy were not read.
- The motion capture of walking and running comes from CMU. It is free for games, but may not be sold by itself.
- The show approved 58 recordings for the original game. Nobody has confirmed the remake or its promotion.

## Art, moves and features that are missing or a stand-in

### Story and București ’89

- „S-a dat apă!” and „Închide, că se duce!” are two processed synthetic voices, not actors.
- The lines of the four new systems and of the places you visit after the ending are captions without a recording.
- Neighbours without a model of their own share a body with somebody else in the cast.
- The campaign has not been played from start to end in one piece with a player's keys and stick. A script that moves Ilie between the places plays both endings whole. With the inputs alone, the city ending was reached from the bill in eight runs that each went on from the last checkpoint. Five long drives were cut to their last 45 m and the wanted stars were cleared twice, so losing the Milicia is unproven. The block ending was played this way from the Ministry gate on.
- The four new systems were played by scripts that move Ilie between places, not by a person who has to find them.
- The new rules have no balance test: nobody has judged whether the valve, the brake fault or the power cut are clear or fun.
- The queues, apartment 16, Unirea, the circus, the savings book, Ignat and the family portrait are tested by their rules and papers, not yet played in the finished city.

### Rules, jobs and night events

- The motorcade, the outer circuit, the video run and the rally have not been driven to their prize in the packaged city yet. The lost tapes and the PECO delivery have not been played there from start to end either. The table in `parity/jobs.md` says how far each one got.
- The packaged game crashed once during the rally, at a check in the engine's scene culling; `parity/jobs.md` has the details.
- An event pinned in the book of jobs sets the marker and the route, but its card is missing from the screen; the original shows one.
- No person has judged whether the time limits still feel fair with the new driving.
- Many gear ratios and tyre values are estimates, marked as such in the data of each car.
- The rally's ghost is a solid glowing car; the original's is see-through with scan lines.
- Eighteen people watch from the stands of the Luna Park ring; the original seats thirty.
- The rules library is built for Apple Silicon only.

### Driving and garage

- The bonnet and the boot stay shut on the garage turntable, because their meshes have no underside. The doors open.
- Dents are only seen. The shape that hits other things stays the shape of the new car.
- A lamp post or bench that a car knocks over takes no speed from the car.
- A lost wheel rolls away and nobody can pick it up. The repair puts a new one on.
- Rumble and the pad's stick curve were tested with recorded input. Nobody has held a pad.
- On the measured course the keyboard drives only four of the 17 sections. The pad model drives them all.

### The cars

- There is no engine bay, and the bonnet and boot lid have no underside, so both stay shut in the garage. Rear doors open only there, and no window winds down.
- On a rainy night with a cold engine the mist on the windscreen is too thick and looks blocky.
- The needles for fuel, temperature and pressure are painted on the dial and do not move, as in the original.
- Most cars share the same seat, door card and pedal shapes in their own colours and fabrics, so those are not true to each model.
- Sizes are the original game's, not the factory's: the Dacia 1300 has a wheelbase 8 cm too long. For the ROMAN, the DAC and the Lăstun we found no reliable figures to compare.
- We looked at the outside of all 32 vehicles in the packaged game, but at the driver's seat of the yellow Dacia only. The prize Dacia and the Miliția cruiser were checked only in Blender renders.

### People, movement and combat

- There is no swimwear, so people on the beach and in the water wear street clothes.
- Crawl and breaststroke are their own moves now, but Ilie lies too high in the water and keeps his backpack on.
- Rowing borrows the driving pose: the hands follow the oars and the body leans with them, but the knees do not bend (not seen in a picture yet).
- In the metro Ilie sits in the ordinary chair pose, nobody has checked it on a train seat, and there is no pose for holding a pole.
- Volleyball and the dance borrow punches, pushes and cheers.
- Boxing gloves and singlets and Ilie's hard hat are missing, and the work jacket from the rack is drawn as overalls.

### Traffic and Miliția

- Vehicles farther away than about 50 m are one rigid shape: their wheels do not turn and nobody sits in them.
- Trams and buses run on rails and lanes and cannot be pushed, damaged or taken.
- An arrest has no animation of its own. The officer raises his fists and the fine appears.
- The Miliția radio only calls out roadblocks: two recorded lines, one for each free side.
- Traffic and pursuits on the avenues outside the centre, by the sea and in the mountains passed tests without the engine. They have not been filmed in the game.
- The ten-minute run that counts red lights, collisions and jams passed without the engine. In the game it has run for a few minutes at a time.

### The world

- Trees, spruces, grass and most boulders are shapes grown by a script, not scans, and look plain up close.
- The clouds are the engine's sample clouds. Their cover does not change with the weather, only the light under them does.
- In the original, coloured paper falls in the dispatch office once the hot water runs. Here it does not.
- Fire and smoke are flat cards with a moving pattern.
- The blocks on the horizon are plain dark shapes without windows.
- Furniture and other things indoors keep the original's simple shapes under the new surfaces.
- Signs, posters and shop fronts are the original's own drawings, so the smaller ones turn soft up close.

### Metro, mountains and coast

- The volleyball court has no net and no lines yet. The match itself works.
- The bears' fur is smoother than in the original.
- Volleyball and sitting in the metro borrow other moves. The bow's right hand does not hold the string.
- Metro passengers are simple figures, not the cast.
- Dana and Mircea have the bodies of other people from the cast.
- The song at Disco Ring does not follow the volume of the music.
- Bread and cake from the village are paid for, but nothing puts them in the larder at home yet.
- The one-leu buses belong to the story area and are described there.

### Interface

- The picture does not soften by itself when the game slows down, as it did in the original. The player picks one of three presets or a render scale.
- Gamepad hints always show Xbox letters, also for other controllers.
- A screen reader finds nothing. The original's menus were web pages with labels, and these are drawn.
- Only the subtitles can be made larger. All other text has one size for each window height.
- On the handling course the mini-map still draws the streets of Bucharest.
- The sign that shows the open lane at a roadblock, the dodge and counter cues, the household ledger and Dad's savings book have only been seen in test prints, not in the running game.

## Different from the original on purpose

### Story and București ’89

- The campaign no longer stops at the final notice: it ends when you park at Scara B, the engine ticks as it cools, and the third floor shouts „S-a dat apă!”.
- Both endings leave marks you can visit: notices, the laundry line, the street fountains or the queue at the standpipe, and what people say at Scara B, the Ministry and the market.
- The riser cut in 1989 can be mended in the 1989 life with a spanner, a tub and the neighbours' help. In 2039 Ilie then finds his own name behind the panel, otherwise Anica's.
- The missing heat can be traced through eight manholes with gauges to one valve that was "temporary" in 1989. Turning it warms Scara B, and the dispatchers notice.
- After the escape the yellow Dacia pulls to the left. You find the fault with your hands and mend it on a neighbour's ramps in five steps, with two imperfect tyres to choose from.
- A neighbour who asks for a lift opens his staircase during the broadcast, and the power cut that follows leaves candles, a dead lift and a packed bus. All of it can be ignored.

### Rules, jobs and night events

- Prizes, fees, time limits, routes and scoring are the original's, and recordings of the original are replayed against them; only the points below differ.
- Driving is a new model with an engine, clutch, gearbox, differentials and tyres for each car, so the same time limits ask for different driving.
- The 31 cars and the Ministry van get their pace from documented weight, power and gearing; the original set acceleration, braking and grip as single numbers.
- In the ring Ilie blocks, parries and falls with the same body and moves as in the street, and the ring only keeps the score.
- The rules are rewritten in the Blood language as a library of their own; nothing in play should feel different because of it.

### Driving and garage

- The original sets how fast a car turns. Here only the forces at the tyres turn it, so a car can slide, lean, spin or roll over.
- Every car has an engine, clutch, gears and differential of its own. The wrong gear on a hill makes it slow down, and the gearbox can be manual.
- Rain, cobbles, gravel, snow and deep puddles each change the grip. In the original only loose ground beside the road did.
- No crash stops the engine. The original stalled it at zero integrity, here a wreck is slow and pulls to one side until T repairs it.
- Driving one corner into something solid at about 45 km/h or more can take that wheel off. The original keeps all four wheels in every crash.
- Steering, stability and braking aids move the driver's own controls and never push the car. Each one can be turned off.

### The cars

- 29 of the 34 meshes, which cover 32 vehicles and two editions, have a new body drawn from the original's measurements. The ARO 244, both lorries, the Estafette and the Ministry van keep the original's panels.
- Bonnets, boot lids and rear doors are separate parts on hinges. The original only opens the front doors.
- A bumper can fall off and lie in the road. In the original a loose bumper sags at one end.
- The rally Dacia 1310 A.C.R. has moulded bucket seats instead of box-shaped ones.
- The plate behind the A.C.R.'s stopwatch is shorter, because in the original it covers the names of three switches.
- Cassettes, cigarettes and newspapers lie in some cars. The original has none of them.

### People, movement and combat

- Ilie vaults low walls and climbs onto high ones, where the original only lets him jump.
- When he stands still behind a bonnet or a low wall and an officer aims at him, he ducks by himself and the shot stops there (an automatic test proves it for a wall, a bonnet has not been tried).
- Up to 72 passers-by are around you instead of 32, spread over the streets with a few in any one view, and some of them queue, sit, look at stalls or sweep.
- Passers-by remember for five minutes who hit them, while the original's calm down after a few seconds.
- Faces, eyes, lashes and hair were reworked for close-ups.
- The second punch of a combination is a cross instead of a hook, while speeds, timings, guard, parry and dodge keep the original's numbers.

### Traffic and Miliția

- The city has up to 190 vehicles in motion where the browser game had 31, and about 1,970 parked cars. The nearest twelve are full cars with an engine, damage and a driver to pull out.
- Damage to a car or a lamp post raises a star only if a driver, a passer-by or a patrol saw it. The browser game always raised it.
- Amber lasts two seconds instead of one, because a loaded truck could not stop in one.
- In a power cut the traffic lights go dark, drivers take turns at the junction and the trams stand still.
- A crash or a queue can close a lane for a while. Drivers go round it, and it never closes the way to a mission.
- Two officers walk a beat and a patrol car drives in the traffic before you have any stars. They join a chase that starts near them.

### The world

- By day the sun follows its real path over Bucharest on 22 December: up at about 7:50 and never higher than 22 degrees. In the evening it keeps the original's place instead, low over the mountains at the end of AFI's street from about 15:30 to 16:45, and is down by about 17:10. By the sea it is always 8 August, because the original has summer there.
- Windows are openings in the wall with a frame, curtains and a room behind the glass, where the original had them painted on.
- Roads, walls, wood and earth carry scanned surfaces under the original's colours, and its lavender walls are grey because real light does not need the tint.
- Street furniture falls as a solid body with its own weight, and a car needs enough energy to tear it loose: about 60 km/h for a tree, where the original asked for 25.
- Some 18,000 more things lie about on pavements and open ground: leaves and paper made by a script, and scanned tyres, crates, boxes and drums.
- In snowy weather the snow settles on roads, pavements and roofs.

### Metro, mountains and coast

- Only the 16 beach guests nearest to the player are there at once, out of 95 places, because each one is a full figure that can talk, walk and run away.
- Bears think in the shared simulation at a fixed rate, so they are equally quick at 30 and at 120 frames per second.
- The metro's line, the stage's clock and the bear warnings are drawn by the game's own HUD, as enamel signs and arcs.
- The lamps in a coach light the people and the platform outside it. The original has no lights there.
- In the metro E takes the seat you look at. In the original C sits down, but C changes the view here.

### Interface

- The keys and the gamepad buttons can be changed in the settings. If the new one is taken, the two controls swap.
- There are new settings for subtitle size, sound captions, field of view, camera shake, pressing instead of holding, driving aids and a manual gearbox.
- The book of street jobs also opens from the city map and from the pause menu, not only from the title.
- The title offers "Continue the day" when an outing was left unfinished.
- Photographs are saved as JPG files in the game's own folder. The original downloaded a PNG through the browser.
- Letters and papers follow the height of the window, so the HUD keeps its size on an ultra-wide screen and moves out to the corners.
