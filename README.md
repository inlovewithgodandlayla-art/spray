# SPRAY – gun-triggered vocal stutter (VST3, Windows)

## Get the plugin (no coding, no compiler on your PC)
1. Create a free GitHub repo (e.g. `spray`) and upload EVERYTHING in this folder
   (including the hidden `.github` folder, `Source` folder, `CMakeLists.txt`).
2. Open the repo's **Actions** tab. The "Build SPRAY VST3" run starts automatically
   (or click it > **Run workflow**). Takes ~10-15 min the first time.
3. When it's green, open the run and download the **SPRAY-VST3-Windows** artifact. Unzip it.
   You get a folder named `SPRAY.vst3`.

## Install
1. Copy the whole `SPRAY.vst3` folder into `C:\Program Files\Common Files\VST3\`
2. FL Studio: **Options > Manage plugins > Find installed plugins** (Verify plugins).
3. Put SPRAY on a mixer insert that has your vocal on it.

## Use
- Hold **TRIGGER** (or hold any MIDI note routed to the plugin) to spray: the vocal is
  chopped and repeated at the **Trigger Rate** (synced to FL tempo), with a gunshot on every step.
  Release and the vocal returns to normal.
- **CHAOS** = how often slices re-grab, reverse, and how hard Saturation / Ricochet hit.
- Modes: **Saturation**, **Auto Pan** (rate/depth/shape), **Ricochet** (ping-pong echoes), **Pitch Drop** (repeats sink in pitch while held).
- Click the gun display for a **full spin**.
- Right-click any knob in FL > "Link to controller" works because every control is a real parameter.
- In FL, the trigger is automatable: record/automate the "Trigger" parameter to fire in time with your beat.
