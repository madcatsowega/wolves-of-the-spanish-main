# ⚓ How *Wolves of the Spanish Main* Works (In Plain English)

*A jargon-free guide to the custom Storm-Voxel 3D engine, what makes it unusual on retro handheld hardware, and the clever tricks that make it run smoothly.*

[← Back to Main README](../README.md)

---

## First: Why Is This Impressive on an RS-97 Plus?

To appreciate what **Wolves of the Spanish Main** is doing, it helps to picture what’s inside the RS-97 Plus:

* It has a modest **660 MHz** main processor (roughly in the ballpark of a mid-2000s budget gadget) and **128 MB of RAM**.
* **It has NO 3D graphics card.** Unlike a smartphone, Nintendo Switch, or even a Sony PSP, there is no dedicated chip designed to draw 3D shapes, lighting, or depth. It only has a small 2D picture-copying chip and a hidden little helper processor that was originally intended just for decoding video files.

Normally, a handheld like this is happy running 16-bit SNES or Game Boy Advance games, and has to work hard just to emulate early PlayStation 1 titles. Yet **Wolves of the Spanish Main** runs a **built-from-scratch, open-world, destructible 3D pirate game** with rolling ocean waves, dynamic weather, glowing lights, marine wildlife, and a full orchestral soundtrack — with a complete "Lite" edition that fits in just **~268 KB**.

---

## What the Engine Can Actually Do

### 1. Destructible "LEGO-Style" 3D Ships
Instead of static 3D shells that simply swap to a pre-made "damaged" model when hit, all **11 ship classes** (from nimble 1-mast Sloops up to towering twin-deck Man-o'-Wars) are built out of thousands of tiny 3D building blocks — called **voxels** — made of distinct materials like oak planks, copper hulls, iron cannons, gold trim, glass cabin windows, and oil lanterns.

* **Real physical damage:** When a cannonball slams into a ship, it literally **blasts a crater out of the blocks**, leaving charred timber and glowing orange embers around the hole while wood splinters fly through the air.
* **Chain reactions:** You can snap masts clean off and watch them topple into the ocean, shred sails, spark deck fires, and punch waterline holes that make a ship permanently tilt (list) to one side before eventually sinking under the waves.
* **Living details:** Ships feature billowing sails painted with national or pirate emblems, fluttering pennants, tiny animated sailors moving on deck (whose count reflects your actual crew), flickering lanterns at night, and shimmering reflections in the water below.

### 2. A Real, Rolling 3D Ocean (Not a Flat Blue Floor)
Most retro 3D games fake water with a flat scrolling blue sheet. *Wolves of the Spanish Main* simulates **actual rolling 3D swells**:

* Every ship floats on **four virtual buoys** (front, back, left, right), so your vessel genuinely climbs waves, pitches over crests, and rolls with the storm.
* The water surface features moving ripples, lacy white seafoam on wave crests, sunlight glitter, curved foam wakes trailing behind ships, and towering water-geyser splashes when cannonballs miss.
* **Submerged coral reefs:** Around islands, the water turns glowing turquoise with visible coral shelves and breaking surf — and it affects gameplay. Shallow-draft ships like Sloops and Schooners skim right over reefs, while heavy Galleons and Man-o'-Wars scrape their hulls and slow down.

### 3. A Seamless Living Caribbean
* **A huge open world (`24 km × 16 km`):** Sail between **20 historical 1670 ports** and **12 uncharted cays** without loading screens. Islands feature distinct coastlines, distant mountain silhouettes on the horizon, stone star-forts, terracotta cottages, church steeples, wooden harbor piers, and red-and-white striped lighthouses with rotating night beams.
* **Marine life & discoveries:** Dolphins leap alongside your bow, humpback whales breach and spout in deep water, sharks circle sinking ships and wrecks, manta rays glide over shallows, flying fish dart across waves, and seabirds wheel over fishing shoals — all of which you can zoom in on and identify through a **3D brass spyglass**.

### 4. Dynamic 24-Hour Sky, Weather & "Hollywood" Glow
* **Continuous day/night & storm fronts:** The sun and moon smoothly arc across the sky through tropical noon, golden sunset (complete with sunbeams and lens flare), starry Milky Way nights, and roaring hurricanes with towering swells, driving rain, wind streaks, and forked lightning.
* **Soft corner shading:** Even though ships are built from blocks, the engine automatically darkens recessed corners and crevices so vessels look sculptural and grounded rather than flat and toy-like.
* **Glow ("Bloom"):** Bright things — ship lanterns at night, sunset glare, lighthouse beams, cannon muzzle flashes, burning embers, and lightning — cast a soft, warm cinematic halo into the air around them.

### 5. Dual-Layer Audio & Live Built-In Orchestra
* Plays a **10-track studio orchestral soundtrack** (compressed so it barely uses any CPU) *or* lets you switch live in the pause menu to a built-in **24-voice, 16-instrument virtual orchestra** (fiddles, concertina, strings, brass, harp, marimba, percussion, and concert-hall reverb) — all layered seamlessly under real-time ocean surf, wind, rain, creaking timber, and directional cannon booms.

---

## How It Runs So Well on Modest Hardware (The "Magic Tricks")

Pulling off modern-feeling 3D effects on a chip with **no 3D GPU** comes down to a handful of clever engineering shortcuts:

### 1. The "Three-Person Kitchen" (Using Every Hidden Chip)
Most software on the RS-97 Plus only uses the main processor, leaving the rest of the hardware asleep. *Wolves of the Spanish Main* turns the entire handheld into a synchronized three-worker assembly line:

1. **The Main Brain (660 MHz):** Runs the game world, ocean waves, AI, and physics, figures out where every 3D shape lands on screen, and paints the **top portion** of the frame.
2. **The Hidden Helper Brain (330 MHz AUX chip):** Custom bare-metal code wakes up the dormant video-decoder processor and puts it to work painting the **bottom portion** of the 3D screen *at the exact same time* — while also synthesizing all the ocean, cannon, and orchestral audio in between.
   * **Self-balancing:** If one brain finishes its half of the screen faster than the other, the engine automatically nudges the dividing line up or down by a slice so neither brain ever sits around waiting.
3. **The 2D Picture Chip (197 MHz GC200):** While it can't do 3D, it's great at stretching and blending flat images. The engine hands it the finished 3D frame and lets it handle smooth full-screen scaling and the soft glowing **bloom** halos around lights and explosions — taking virtually zero effort away from the main processors.

### 2. Smart "LEGO Merging" (Never Drawing Hidden Bricks)
If a game tried to draw all 6 sides of thousands of individual ship blocks every frame, a tiny handheld would crawl at a slideshow. Instead:

* Any block face touching another solid block (the hidden inside of the hull) is **never drawn at all**.
* Neighboring blocks of the same material are **stitched together into one big flat panel** — so instead of drawing 40 tiny oak squares along a hull side, the engine draws 1 rectangle.
* Ships are divided into small **8×8×8 cubes ("chunks")**. When a cannonball blasts a hole in the side of your ship, the engine *only* recalculates that one damaged cube instead of rebuilding the entire vessel.

### 3. Painting in Tiny "Pocket-Sized" Strips
On older handhelds, the biggest speed killer isn't doing math — it's waiting on slow main memory (RAM). Normally, drawing 3D requires checking a "depth map" in RAM for every single pixel to know whether a wave is in front of a ship or behind it.

* *Wolves of the Spanish Main* sidesteps this by painting the screen in **razor-thin 4-pixel-tall horizontal strips**.
* A single 4-pixel strip is so small that both its colors *and* its depth map fit completely inside the chip's tiny, ultra-fast built-in scratchpad memory (just **32 kilobytes** — smaller than a single smartphone thumbnail).
* The depth checking happens at full speed inside that pocket memory and **never has to make slow round-trips to main RAM**. Only the finished, painted strip gets sent straight out to the screen via a high-speed hardware conveyor belt (DMA).

### 4. Zero-Copy Hand-Offs & Smart Resolution Scaling
* **No wasted copying:** Both brains paint directly into a shared canvas that the 2D chip grabs immediately — no shuffling images back and forth.
* **Smart 3D resolution, razor-sharp UI:** By default, the 3D world renders at a sweet-spot `240×180` (with live options in the pause menu for a faster `200×150` mode or full `320×240`), and the 2D chip smoothly scales it up to fill the screen. Then the brass compass, spyglass, and nautical menus are drawn directly on top at crisp native resolution so text and gauges stay tack-sharp.

### 5. Ruthless Efficiency Everywhere Else
* **Whole-number math:** Once 3D shapes are positioned on screen, the actual pixel-painting on the helper brain uses pure fast integer math (no slow decimals), and skips back-facing surfaces or off-screen ship chunks immediately.
* **Dynamic breathing room:** During chaotic multi-ship cannon battles when smoke, water splashes, and flying splinters fill the screen, the engine quietly thins out distant background wildlife so combat stays smooth and responsive.

---

**In short:** *Wolves of the Spanish Main* takes a little retro handheld that was never supposed to run a modern-style 3D open-world game, wakes up every hidden piece of silicon inside it, and gets them working together like clockwork — delivering destructible voxel warships, real rolling oceans, glowing sunsets, coral reefs, breaching whales, and orchestral sea shanties right in your pocket.

[← Back to Main README](../README.md)
