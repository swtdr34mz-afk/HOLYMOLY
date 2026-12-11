# HOLYMOLY – Stand (11.12.2026)

Polysynth im Geist des DSI Poly Evolver. PR #1 (`first-version`) ist ein Entwurf mit Label `hold`: **nichts releasen**, bis Tom „raus“ sagt.

## Fertig
- Panel: Keyboard-Layout ohne Tasten in drei Reihen (wie PROBLEM 6), Look B (Indigo/Rot) als Standard, A (Kobalt/Amber) im GLOBAL-Menü wählbar. Basis: TREEGONE-Look und -Renderer (`src/ui/Look.cpp`, `Render.cpp`, Themes 5/6).
- Engine v2 (`dsp/Engine.cpp`) exakt nach dem Signalfluss-Diagramm im Manual (S. 13):
  - DSP-Teil bei Host-Rate: Osc 3/4 (ungeglättet gelesen, 12 bit, aliasen wie die VS-Wellen), Rauschen, Input, Tuned Feedback, Delay-FB2
  - D/A → analoger Teil bei 2×: Osc 1/2 (BLEP, Pulse verschwindet an beiden Enden), Curtis-artige Ladder (Sättigung pro Stufe, keine Bass-Kompensation, 2-Pol ohne Selbstoszillation), VCA
  - A/D mit harter Grenze (CLIP-LED, Levels-Summe ~125 → Clip, wie im Manual/Guide)
  - Pan-Matrix → HPF (4-Pol, digital) → Distortion (digital, macht lauter, Gate links) → Tuned Feedback-Abgriff → Delay (16 bit, 1 s, 3 Taps, FB1/FB2) → Hack
  - Eichpunkte aus der Recherche: Env linear 99 ≈ 3 s, Env Amount 99 = ganzer Cutoff-Bereich, Key Amount 72 = 1 Halbton/Taste, LFO 0 = 0,033 Hz … 150 = 261 Hz, Saw/RevSaw/Square-LFO nur positiv (DSI), Delay 22–94 gestimmt (C7…C1), 150 = 1 s, Hack 14 = 2 bit, Feedback 60 = Karplus-Strong klingt, FM 12 = deutlich verbogen
- 95 eigene Wellen nach den bekannten Namen der Evolver/VS-Wellen an denselben Nummern (1 Sine, 2 Saw, 3 Square, 4 WmBell …). **Keine VS-Daten im Plugin.** Besitzer eines echten Evolver können Waveshape-Dumps (.syx, F0 01 20 01 0A) laden → ersetzen die Wellen (gespeichert in Documents/HOLYMOLY/Waves.syx).
- 4×16-Sequencer mit 14 Trigger-Modi, Reset/Rest, Clock Divide mit Swing, Clock Mod, Host-Sync, Tap Tempo.
- Evolver-.syx Programme Import/Export (Programm-, Edit-Buffer- und Namens-Dumps).
- Presets: Init + 3 SIGNATURE (Glass Choir, Drift Cathedral, Gravity Well – Tom: „perfekt“; ersetzt Sync Monster). Engine-Tests in `tests/engine_tests.cpp` (CI).
- Runde 2 (11.12.):
  - Notenfix wie TREEGONE (gemeinsame Note zweier Akkorde wird nicht abgeschnitten, Key-Mode-Wechsel bei gedrückten Tasten lässt nichts hängen).
  - VCM ab Werk 40 % (GLOBAL-Menü), FINISH-Endstufe (`dsp/Finish.h`: EQ + Exciter, der Bass/Linie/Akkorde erkennt, ~10–15 %, an im GLOBAL-Menü).
  - Hüllkurven exakt wie REEVES (Attack-Kondensatorkurve landet auf ihrer Zeit, −40 dB bei Decay/Release, Release ≥ 3 ms), Resonanz-Gesetz wie REEVES.
  - Werte in Einheiten (Hz/ms/s), Host-ähnlicher NaN-Test, Hüllkurven-Test.
  - STUDIO-Ansicht (`src/StudioView.cpp`, DR34MLESS-Stil; STUDIO-Taste unten rechts / PANEL im Studio, gespeichert), PHONE-Taste + ?, Section Zoom ab Werk aus (im ?), Controller/Automation im Display (ParamWatch), CLAP in allen Downloads, Mac-.pkg mit CLAP.
  - Potis mit weißem Strich (wie das Original, nicht Punkt).
  - Panel: Abnutzung je Regler/Taste, feinerer Lack, Tasten gleichmäßig.
  - Manual im Plugin (`ManualText.h`) und Tooltips für jeden Regler (`TipsText.h`, Namen über `tipName()`); der Homepage-Eintrag ist im Homepage-PR #100 (Branch `holymoly-manual`, Entwurf mit `hold`), Kopie in `docs/manual-entry.py`.

- Bug-Liste (11.12.): FL-Studio-Hänger beim Schließen (Phone-Server weckt sein accept selbst, keine statischen JUCE-Objekte), Knistern (alle stetigen Regler 15 ms geglättet, Test), Fenstergröße auch beim Schließen gespeichert, Regler drehen sich ganz (Abnutzung dreht mit), GUI-CPU (Studio-Display gecacht, Scope 15 fps), Schlafmodus ohne Noten (Test: 10 s Stille < 20 ms CPU).
- Easter Egg: die echte Unterschrift „Error Kit“ (aus Toms Foto, `res/autograph.png`), silberner Lackstift, fast weggewischt, unten rechts (statt des Maker-Tags; das Logo sitzt oben über HOLYMOLY).
- Hinweis: die Änderung in `swtd-remote/SwtdRemote.cpp` (stop() weckt accept) gehört auch in die gemeinsame Remote-Vorlage der anderen Plugins.

## Offen (vor „raus“)
1. Tom schaut Panel/Studio an (`docs/panel.png`, `docs/studio.png`) und gibt Feedback.
2. Homepage beim Release: PR #100 (Manual-Text) aus `hold` nehmen, Manual-Seite bauen (ManShot), Karte (Synths), Discord-Post.
3. Kalibrierung mit echter Hardware (C0PYC4T-Messung), falls jemand einen Poly Evolver hat.
4. MPC-Version: noch nicht gebaut (`.github/mpc-off`).

## Nächster Schritt
Toms Feedback zu GUI/Studio abwarten; dann „raus“ → `hold` entfernen, PR auf ready.
