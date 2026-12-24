# Changes

## Unreleased

## 1.9
- MPE: the slide (CC 74) no longer shuts the filter on controllers that start it at 0 (like the Osmose). New MPE SLIDE menu: UP ONLY (new default, pressing only opens), AROUND KNOB (the old way, kept by older projects) or OFF, plus its depth.

## 1.8
- Turning a knob or automating it is smooth now: levels, effects and modulation amounts no longer move in small steps <!-- no-announce -->

## 1.7
- Windows: dragging the window's corner is smooth again. One picture is stretched, and drawn sharp the moment you stop. <!-- no-announce -->

## 1.6
- Windows: the open window needs less CPU while knobs move, by automation or MIDI. It looks the same as before. <!-- no-announce -->
- While you drag the window's corner the panel is only stretched, and drawn sharp again the moment you stop. <!-- no-announce -->

## 1.5
- MIDI Learn keeps the channel: the same CC on two channels can drive two controls (CH1 CC45 and CH2 CC45); CCs learned before still answer on every channel <!-- no-announce -->
- Fix: a knob turned with the mouse wheel just before the window closes no longer loses its automation in the DAW <!-- no-announce -->

## 1.4
- Fix: knobs and the mouse wheel send the DAW one clean automation move each (no stuck touch, no jagged curve); trackpad scrolling no longer races; the phone remote keeps the order of quick moves. <!-- no-announce -->

## 1.3
- The window opens again at once: the drawn panel is kept while the plugin is loaded instead of being drawn anew every time

## 1.2
- Windows: no longer needs the Visual C++ runtime installed – fixes the plugin not showing up in some DAWs (e.g. Ableton Live on Windows 10). <!-- no-announce -->

## 1.1.15
- Sound: VCM key follow - each voice card now also has its own slight tuning scale, spot on at middle C and a few cents sharp or flat towards the ends of the keyboard, like the expo converters of real voice cards. <!-- no-announce -->

## 1.1.14
- Look: the Ko-fi cup has a rim now. <!-- no-announce -->

## 1.1.13
- New: a small Ko-fi button beside the ? (and "Support me on Ko-fi" in its menu). <!-- no-announce -->
- New: the Mac app has its own icon. <!-- no-announce -->
- Fix: built with JUCE 8.0.15 (window under Wine). <!-- no-announce -->

## 1.1.12
- New: LFOs, the mod slots, envelope 3 and the controllers can now drive Seq Clock too (before only the sequencer lanes could): +100 makes the sequencer twice as fast, -100 half as fast - for swinging, speeding up or stumbling sequences

## 1.1.11
- Fix: a fast swipe on the phone remote could crash the DAW; a wrong key from one device no longer locks out your phone. <!-- no-announce -->
- Fix: program changes no longer click for a moment; MPE no longer switches itself on after a stuck note; MIDI Learn now writes clean automation; a project keeps its program by name. <!-- no-announce -->

## 1.1.10
- Fix: presets you moved or deleted (e.g. the Legacy folder) no longer come back on the next start or update. <!-- no-announce -->

## 1.1.9
- MIDI Learn in the plugin itself: right click on a control, "MIDI Learn", move a knob on your controller - works in every DAW (Ableton too) and the Standalone; "Forget MIDI" removes it; saved with the project <!-- no-announce -->

## 1.1.8
- Fix: in HOLYMOLY mode, SYNC 2>1 now works on every copy of oscillator 1 (each copy is synced to its own copy of oscillator 2)

## 1.1.7
- VCM now also sets each voice's filter resonance a touch apart, so every voice has its own fixed character for pitch, cutoff, resonance, envelope timing and level - like a real instrument, no random drift
- Osc Slop now defaults to 0: VCM gives the analog feel, Slop stays as an option for a free-running wander. Your saved programs and projects keep their setting

## 1.1.6
- SysEx import removed: this is an instrument of its own, not an emulator of the hardware. Programs you imported before stay with your own programs <!-- no-announce -->

## 1.1.5
- Fixed: old hover-tip texts could stay on screen over the panel after the tip faded out (Windows, e.g. Studio One) until the window was resized. <!-- no-announce -->

## 1.1.4
- HiDPI screens (Cubase on Windows at 150 % or 200 %): the window fits the screen, resize corner included <!-- no-announce -->

## 1.1.3
- MPE now switches itself on as soon as an MPE controller plays (or sends its MPE message) - no setting needed. The MPE switch still forces it on. <!-- no-announce -->

## 1.1.2
- Fix: OSC SLOP and the HOLYMOLY mode DRIFT are a slow analogue drift again, not a fast random pitch jitter (two oscillators together wobbled)

## 1.1.1
- Fix: the sequencer's modulation (noise, oscillator levels, any destination) now reaches every voice you play, not only the first one
- Fix: with HOST SYNC on, the sequencer no longer plays while the DAW is stopped - it waits and starts with the DAW's play, from the start of the bar (the standalone keeps its own clock)

## 1.1.0
- New: HOLYMOLY mode, a red switch next to HOST SYNC. Off, HOLYMOLY is the Evolver exactly as before. On: unison up to 8 copies per key with detune, drift and stereo spread, a wavefolder before the filter, a second distortion after it (Tube, Fold, Hard Clip, with drive and mix) and 8 more mod slots
- New: HOLYMOLY mode's own page (EDIT on the panel, HOLYMOLY in STUDIO)
- Look: the studio lamp now mirrors in the powder coat, worked out per pixel: a soft gleam by the logo where the bumps of the coat catch it

## 1.0.1
- Your own files (presets, settings) now live together in one main folder, Documents/swtdr34mz/<plugin>, instead of a folder per plugin directly in Documents. An existing folder moves in by itself on the first start. <!-- no-announce -->

## 1.0.0
- HOLYMOLY: the first version - an analog/digital hybrid polysynth in the spirit of the DSI Poly Evolver, 4, 8 or 16 voices.
- Two analog and two digital oscillators per voice (96 waves, FM and ring mod), a stereo Curtis-style low pass, tuned feedback, a three-tap delay, distortion, high pass and OUTPUT HACK.
- The 4 x 16 step sequencer, 4 LFOs, 3 envelopes, 4 mod slots and 7 fixed controllers.
- STUDIO view: everything on one screen - the filter and the envelopes to drag, the steps to draw.
- Loads and saves Evolver .syx programs; waveshape dumps from a real Evolver replace the waves.
- VCM (each voice its own analog character), MPE, the phone remote, a manual and tooltips built in.
- Windows VST3 and CLAP, Mac VST3, AU, CLAP and Standalone with installer, Linux VST3, LV2, CLAP and Standalone.
