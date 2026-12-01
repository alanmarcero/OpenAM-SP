# KONSEQUENT 73 for the MPC

The KONSEQUENT 73 synth as a plugin for Akai MPC standalone hardware: the same engine as the VST3, built with Akai's
MPC Plugin SDK. A two-note paraphonic analog-style synth: two oscillators morphing from triangle through saw and
square to narrow pulse, a sub oscillator, pink noise, mixer feedback, a ladder filter with 6/12/18/24 dB slopes and
MULTIDRIVE, two looping DAHDSR envelopes, two mod busses, DUO mode, glide, an arpeggiator and a 64-step sequencer, and
the 53 factory sounds.

Unofficial: not made, endorsed or supported by any synthesizer maker.

## Installieren (kurz auf Deutsch)

1. MPC OS **3.10.1 oder neuer**. Auf der MPC: **Preferences → Enhancements (Beta) → Enable Enhancements** und
   **External Plugin Support** einschalten.
2. Den Ordner **`swtdr34mz - VST - KONSEQUENT 73`** (aus dem Download `KONSEQUENT73-MPC.zip`) auf einen USB-Stick,
   eine SD-Karte oder das interne Laufwerk der MPC kopieren, in einen Ordner namens **`VST2 Plugins`** ganz oben auf
   dem Laufwerk. Oder über den **OpenMPC Installer**.
3. Die MPC neu starten. KONSEQUENT 73 steht dann im Plugin-Browser unter **External Plugins**.

Die MPC XL, Live III (64 Bit) und die 32-Bit-Geräte (X, X SE, Live, Live II, One, One+, Key 61, Key 37) nehmen
denselben Ordner; jedes Gerät lädt seine eigene Datei darin.

## Die Seiten

Sechs Funktionstasten, sieben Seiten (F6 zweimal: SCREEN, dann REVERB). Die Regler sind groß (für den Finger auf dem Touchscreen der Live III und XL):
ziehen oder mit dem Q-Link drehen, zweimal tippen öffnet den großen Regler der MPC (bei einer Auswahl die Liste).

| Taste | Seite | Q-Links (oben 13–16 … unten 1–4) |
| --- | --- | --- |
| **OSC** | Oszillator 1 und 2 (Octave, Wave, Frequency, Beat Freq, Hard Sync, KB Reset, Duo, KB Ctrl) und der Mixer (5 Pegel, je ein ON) | Wave 1, Wave 2, Frequency, Beat Freq · Osc 1, Sub, Osc 2, Noise · Feedback |
| **FILTER** | Cutoff (groß), Resonance, MultiDrive, EG Amt, KB Track, Slope und die Filter-Hüllkurve mit allen acht Reglern | Cutoff, Resonance, MultiDrive, EG Amt · A D S R · KB Track, Delay, Hold, Vel Amt · KB Track (Hüllkurve) |
| **AMP** | Amp-Hüllkurve mit allen acht Reglern, Glide, Output (Volume, Fine Tune, KB Octave) | A D S R · Delay, Hold, Vel Amt, KB Track · Glide, Volume |
| **MOD** | Mod 1 und Mod 2 nebeneinander: LFO Rate, Source, Pitch Amt (auf 1, beide, 2), Filter Amt, Mod Amt und Ziel | Mod 1: Rate, Pitch, Filter, Amt · Mod 2: Rate, Pitch, Filter, Amt |
| **ARP** | Arpeggiator (Rate, Gate, Swing, Clock Div, Pattern, Range, Sync, Back/Forth, Invert, On, Latch) und der Sequencer mit 64 Feldern, Rest, Tie, Clear | Rate, Gate, Swing |
| **SCREEN** (F6) | Ein großes Display mit acht Menüseiten für alles, was am Gerät im Menü steckt: Mod 1 und Mod 2 (Mod-Rad, Velocity, Aftertouch, PGM-Quelle und -Ziel, LFO KB Track), Mod-Ziele, Filter- und Amp-Hüllkurve (Exp Attack, Clock Div, Trig, Reset, Sync, Loop, Latch), Arp, Keys (Priority, Bend), Voice (Duo, Glide-Art), System (Quality) | Volume |
| **REVERB** (F6 nochmal) | Vier große Regler: Decay, Modulate, Tone, Mix; dazu On und Space (Plate, Cathedral) | Decay, Modulate, Tone, Mix |

Nicht auf einem Q-Link liegen absichtlich die Schalter mit Stufen (Octave, Source, Slope, Pattern, Clock Div …):
ein Q-Link, beim Spielen aus Versehen gedreht, soll nicht die Oktave springen lassen. Sie sind auf dem Bildschirm
mit dem Finger erreichbar.

Im **Program-Modus** (ohne Plugin-Seite) machen die Q-Links: 13–16 Cutoff, Resonance, MultiDrive, EG Amt;
9–12 Filter-Hüllkurve A D S R; 5–8 Amp-Hüllkurve A D S R; 1–4 LFO 1 Rate, Mod 1 Filter Amt, Glide, Volume.

**Der Sequencer**: PATTERN auf REC, dann Tasten spielen (jede ein Schritt, bis 64); REST und TIE fügen Pause und
Bindung ein, CLEAR löscht. PATTERN auf SEQ, ON (und LATCH): eine Taste startet die Sequenz und transponiert sie. Die
Felder zeigen die Länge und den Schritt, der gerade spielt. Die Sequenz wird mit dem Projekt gespeichert.

**QUALITY** (SCREEN → System): ECO 1X ist auf den 32-Bit-MPCs voreingestellt, HIGH 2X auf der XL und Live III.

Die Programme: die 53 Werkssounds der VST3 (Programm-Wechsel auf der MPC). Das Tempo kommt von der MPC.

## Licence

MPL-2.0. Fonts: Fira Sans and Anonymous Pro, SIL Open Font License.
