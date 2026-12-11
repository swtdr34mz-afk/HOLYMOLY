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
- Presets: Init + 3 SIGNATURE (Glass Choir, Drift Cathedral, Sync Monster). Engine-Tests in `tests/engine_tests.cpp` (CI).

## Offen (vor „raus“)
1. Tom hört die Hörproben bzw. den Build → Feedback zum Klang einarbeiten.
2. Kalibrierung mit echter Hardware gegenprüfen, falls jemand einen Poly Evolver hat (C0PYC4T-Messung): Hüllkurven-Kurve, Cutoff-Hz-Tabelle, LFO-Kurve, Distortion-Kennlinie, Feedback-Schleifenverstärkung – das sind die unsichersten Werte.
3. Manual (homepage `tools/manuals/content.py`), Tooltip-Texte (`src/TipsText.h`, `ManualText.h` sind Platzhalter), Homepage-Karte (Kategorie Synths), Discord-Post – erst beim Release.
4. Studio-/Fader-Ansicht für DAW-User (Standard 2) – das Panel hat Auswahltasten wie das Original.
5. MPC-Version: noch nicht gebaut (`.github/mpc-off`).
6. CPU: 16 Stimmen ≈ 30 % eines (langsamen) Cloud-Kerns; ggf. weiter optimieren.

## Nächster Schritt
Toms Klang-Feedback zu den v2-Hörproben abwarten, dann Punkt 2–4.
