<div align="center">

# ⚓ Wolves of the Spanish Main
**An Original 3D Open-World Age-of-Sail Pirate RPG — Built Bare-Metal for the RS-97 Plus (Ingenic JZ4760B / RetroFW 2.4+)**

*Playable Alpha Tech Demo (`v0.2.5-alpha`)*

![Gameplay Demo](docs/demo.gif)

[![Platform](https://img.shields.io/badge/Platform-RS--97%20Plus%20(JZ4760B)-blue)](#tri-engine-jz4760b-architecture)
[![Audio](https://img.shields.io/badge/Audio-24--Voice%20AUX%20Synth%20%2B%2010--Track%20OST-gold)](#dual-mode-maritime-audio--24-voice-aux-synth)
[![Status](https://img.shields.io/badge/Status-Playable%20Tech%20Demo%20v0.2.5--alpha-orange)](#roadmap)

</div>

---

**Wolves of the Spanish Main** is an original open-world maritime pirate RPG inspired by *Sid Meier's Pirates!*, *Mount & Blade: Warband*, and *Sea Dogs* — engineered from scratch in C to push every silicon block of the **Ingenic JZ4760B** handheld (**660 MHz MIPS32 Core 0**, **330 MHz Bare-Metal AUX Coprocessor**, and **197 MHz Vivante GC200 2D GPU**).

> **Note:** This `v0.2.5-alpha` release is a **Playable Tech Demo** showcasing the custom 3D ocean/voxel/lighting engine, unified `24 km × 16 km` Caribbean open world, living marine ecology, dynamic 24-hour weather, multi-ship naval broadside combat, and dual-mode 10-track symphonic soundtrack. Deep RPG progression (Squadrons, Officers, Living Wars, Treasure Maps, Boarding Duels & Fortress Sieges) is actively in development for `v0.3.x–v0.6.x`.

---

## Screenshots

| Live 3D Sunset Title | Tropical Noon & Living Reefs |
| :---: | :---: |
| ![Title Screen](docs/screenshots/01_title_sunset.png) | ![Tropical Noon](docs/screenshots/02_tropical_noon.png) |

| Golden Sunset Broadside | Starlit Night & Lantern Glow |
| :---: | :---: |
| ![Golden Broadside](docs/screenshots/03_golden_broadside.png) | ![Starlit Night](docs/screenshots/04_starlit_night.png) |

| Hurricane Fleet Battle | 24 km Scrolling Overworld |
| :---: | :---: |
| ![Hurricane Battle](docs/screenshots/05_hurricane_battle.png) | ![Overworld](docs/screenshots/06_overworld_map.png) |

| 2.5× Crow's Nest Brass Spyglass | Captain's Pause & Audio Switcher |
| :---: | :---: |
| ![Brass Spyglass](docs/screenshots/07_brass_spyglass.png) | ![Captain's Pause](docs/screenshots/08_captains_pause.png) |

---

## Highlights (v0.2.5-alpha Tech Demo)

### 🌊 Custom Storm-Voxel 3D Engine
- **4-Wave Gerstner Ocean Surface:** Real physical wave heights & normals driving 4-point ship buoyancy, spring-damped pitch/roll, wind heel, subsurface crest scattering, Schlick Fresnel sky reflections, dynamic specular sun/moon glitter, lacy capillary foam, and submerged coral reef shoals.
- **Continuous 24-Hour Moving Sun & Moon + Gradual Storm Fronts:** Smooth Dawn → Tropical Noon → Golden Sunset → Starlit Night sky cycles with 3-octave sculpted cumulus clouds, twinkling constellations + Milky Way ribbon, lunar maria shading, crepuscular god-rays, sunset lens flare, lightning bolts, and distance-ramped squalls → hurricanes.
- **11 Destructible Voxel Ship Classes:** *Sloop, Schooner, Xebec, Brigantine, Fluyt, Bomb Ketch, Corvette, Frigate, Indiaman, Galleon,* and *Man-o'-War* — with real voxel hull holes, flying wood splinters, deck fires, snapping masts, billowing 3D cloth sails with national/pirate emblems, fluttering pennants, animated crew figures, lingering downwind gunsmoke banks, and 5-tier water-geyser cannon splashes.
- **5 Non-Circular Island Morphologies & Landmarks:** *Elongated Ridge, Horseshoe Crescent Bay, Twin-Peak Saddle, Fortified Citadel,* and *Coral Atoll* — crowned with sloped stone star-forts, pitched-roof colonial towns & church steeples, tapered red-and-white striped lighthouses with rotating night beams, wooden harbor piers with moored sloops, and basalt sea-stacks.

### 🗺️ Unified `24 km × 16 km` Living Caribbean
- **Zero-Teleport Seamless World:** Sail anywhere across 20 historical 1670 Caribbean ports + 12 uncharted cays (or generate brand-new **Uncharted Seas** random worlds) in 3D Direct-Sail, or press **`SELECT`** to smoothly switch into the `38×`-speed **Scrolling Top-Down Overworld** & **`Y` Strategic Parchment Map**.
- **World-Populated Persistent Ecology & Shallow-Draft Gameplay:**
  - **Submerged Coral Reefs:** Shallow-draft *Sloops/Schooners/Xebecs* skim safely over coral shelves while deep-draft *Galleons/Man-o'-Wars* (both player & AI!) scrape their keels and slow down.
  - **6 Migrating Deep-Ocean Humpback Whale Pods** (spouts, breaches, tail-fluke dives & rare Ambergris), **10 Coastal Dolphin Channel Pods** (bow-wave riding), **12 Persistent Fishing Banks** (slow down to cast nets), **14 Persistent Reef Shipwrecks & Open-Sea Flotsam Sites** (salvage gold, planks & cargo), wreck-circling shark fins, shallow-water manta rays, and flying fish — all identifiable from afar with your **`Y` 2.5× Brass Spyglass**.
- **8-Ship Tactical Naval Combat:** Round Shot, Chain Shot (rigging/masts), and Grape Shot (crew), Port/Starboard Broadside Aim Cameras, ballistic water aiming arcs, raking fire bonuses, enemy surrender/boarding, and Spyglass Hail Cards.

### 🎵 Dual-Mode Maritime Audio & 24-Voice AUX Synth (`COR7`)
- **Live Switcher in Pause Menu (`MUSIC SOURCE: STUDIO OST / AUX SYNTH`):**
  - **Studio OST (Full OPK):** All 10 dynamic maritime orchestral themes encoded at **22.05 kHz Stereo 4:1 IMA-ADPCM (`.adp`)**, mixed sample-locked with smooth crossfades directly atop real-time AUX ocean surf, rigging wind, storm rain, cannon thunder, and hull splinters.
  - **24-Voice 16-Instrument Bare-Metal AUX Synth (`COR7`, Built Into Every Build!):** Faithful 330 MHz JZ4760B hardware-synthesizer transcriptions of **all 10 tracks** — 100% pure 32-bit fixed-point integer math (zero FPU, zero divisions), linear-interpolated 16-bit Fourier wavetables, 2-pole State-Variable Resonant Filters, 3-oscillator detuned strings, tremolo strings, nylon flamenco guitar, mandolin, wooden marimba, pizzicato, concertina, brass swells, low tuba, 9-piece percussion (timpani, snare, bodhran, tambourine, castanets, cajon, cymbals, blacksmith anvil, bronze ship's bell), and true Stereo Schroeder Concert-Hall Reverb in `TCSM0`.

---

## Tri-Engine JZ4760B Architecture

| Silicon Unit | Role in *Wolves of the Spanish Main* |
|---|---|
| **660 MHz MIPS32 Core 0** | 4-wave Gerstner physics, 8-ship fleet AI, 24 km world simulation, 3D geometry transform/clip/binning, top bands rasterization, Studio OST `.adp` decode, and crisp `320×240` pixel-art HUD/UI. |
| **330 MHz Bare-Metal AUX (`COR7`)** | `13.4 KB` bare-metal firmware in 1-cycle `TCSM1` + `16 KB TCSM0` synth/reverb arena (`DMAGP1` + `VPUTLB`). Runs **bit-exact band-split 3D rasterization** in parallel with Core 0 AND synthesizes **22.05 kHz stereo maritime SFX + 24-voice symphonic music** under a `SCHED_IDLE` anti-idle guard. |
| **197 MHz Vivante GC200 GPU** | Zero-copy external DMA framebuffer upscale (`200×150` / `240×180` / `320×240` → `320×480` IPS) + hardware **9-Tap Gaussian Bloom** for blazing sunset horizons, glowing ship lanterns, lighthouse beams, and cannon muzzle flashes. |

---

## Installation (RS-97 Plus / RetroFW 2.4+)

Download one of the two `.opk` packages from the [**Releases**](../../releases) page and copy it to `/media/RETROFW/game/` on your SD card:
- **`wolves-of-the-spanish-main.opk`** (~30 MB) — Complete self-contained release with all **10 Studio OST tracks** + **24-Voice COR7 AUX Synth**.
- **`wolves-of-the-spanish-main-lite.opk`** (~268 KB) — Ultra-compact build featuring the **10-Track 24-Voice COR7 AUX Symphonic Synth** & full procedural SFX.

---

## Handheld Controls

| Button | 3D Direct-Sail & Combat | Scrolling Overworld (`SELECT`) |
|---|---|---|
| **D-Pad Left / Right** | Steer Ship *(or Pan Camera in Free-Look / Spyglass)* | Sail Compass Direction |
| **D-Pad Up / Down** | Raise / Furl Sails *(or Cannon Elevation in Aim Cam)* | Sail Compass Direction |
| **L / R** | Fire Port / Starboard Broadside | — |
| **A (`LCTRL`)** | Moor at Port / Board Surrendered Prize | Enter 3D / Moor at Port / Confirm |
| **B (`LALT`)** | Cycle Combat Target | Cancel / Sail Past |
| **X (`SPACE`)** | Cycle Camera *(Chase / Port Aim / Stbd Aim / Free-Look)* | Cycle Ammo / Quick Info |
| **Y (`LSHIFT`)** | Toggle **2.5× Crow's Nest Brass Spyglass** | Toggle **Full Strategic Parchment Map** |
| **SELECT (`ESC`)** | Switch to Scrolling Overworld | Drop into 3D Direct-Sail |
| **START (`RETURN`)** | **Captain's Pause Menu** *(Save, Res, Audio Source/Track, Weather, Bloom)* | **Captain's Pause Menu** |

---

## Building From Source

Requires the RetroFW 2.3/2.4 MIPS32 SDK (`mipsel-RetroFW-linux-uclibc-gcc`, `SDL2`, `libgc200`, `libjzaux`):

```bash
# 1. Build 330 MHz AUX firmware (verifies 0 MIPS32r2, 0 FPU, 0 DIV ops)
make aux-fw

# 2. Build RS-97 Plus binary & gzip-compressed OPKs (Full OST + Lite)
make opk

# 3. Build & run desktop headless visual showcase + animated demo-reel
make host
./build/spanish-main-host --showcase
./build/spanish-main-host --demo-reel
```

---

## Roadmap

- **`v0.2.x` (Current — Playable Tech Demo):** Storm-Voxel 3D Engine, 24 km Living Caribbean, Dynamic 24h Weather & Storms, Coral Reefs & Persistent Marine Ecology, 10-Track Studio OST + 24-Voice `COR7` AUX Synth.
- **`v0.3.x` — Captain's Career & Squadrons:** Named Tavern Officers, Captured Prize Ships sailing alongside you in 3D Squadrons, Governor Contracts, Top-10 Infamous Pirate Bounties, and Dynamic Wars & Blockades.
- **`v0.4.x` — Exploration & Mystery:** 4-Piece Parchment Treasure Maps, Uncharted Cay Expeditions, Ship Relics, Midnight Smuggling Runs, and Emergent Open-Sea Stories.
- **`v0.5.x–0.6.x` — Swashbuckling Climax:** Quarterdeck Cutlass Boarding Duels & Live 3D Coastal Fortress Sieges with Port Conquest.
