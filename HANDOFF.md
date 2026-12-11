# HANDOFF – HOLYMOLY

## Stand (11.12.2026)
- 1.1.0 released: HOLYMOLY mode (rote Taste HOLYMOLY + EDIT neben HOST SYNC, eigene Seite `DemonView` in StudioView.cpp, Knopf HOLYMOLY im STUDIO; Parameter am Ende angehängt, intern `P_DEMON`/`P_DM_*`/`dmodP`), Lampen-Spiegelung pro Pixel im lila Pulverlack (Look.cpp `makeGlint`, nur das Metall; der alte Lichtfleck `lampReflection` ist aus).
- Tests: jede Funktion des Modus einzeln (engine_tests).
- 1.1.1 (anderer Chat: HOST SYNC/Sequencer-Fix) – Windows-Build war rot (Upload-Fehler), neu gestartet.
- Homepage: Regel in tools/update_releases.py zeigt einen Release erst, wenn alle Plattform-Dateien da sind (PR #102). Manual mit HOLYMOLY mode (PR #103).

## Offen
- Nichts Dringendes. Optik: Tom mag die Spiegelung links; keine Texturen ändern, keine Lichtflecken über Sektionen.
