# KONSEQUENT 73

A mono bass synthesizer (two-note paraphonic when you want it) by **swtdr34mz**, analogue-modelled for warm, heavy
basses: two oscillators with a continuous wave and an analog's slight wander, a sub oscillator, pink noise, a mixer that
saturates warmly past unity and can feed back into itself, a transistor-ladder filter with four slopes and MULTIDRIVE,
two looping DAHDSR envelopes, two mod busses, DUO mode, glide, an arpeggiator, a 64-step sequencer and a lush REVERB
(PLATE or CATHEDRAL, up to an endless HOLD).
VST3 for Windows, VST3 / AU for the Mac, VST3 / LV2 for Linux, and the MPC.

![KONSEQUENT 73](docs/panel.png)

## Download

[Releases](https://github.com/swtdr34mz-afk/Konsequent-37/releases) → the newest → **KONSEQUENT73-<version>-Windows.zip**,
**KONSEQUENT73-<version>-macOS.zip** or **KONSEQUENT73-<version>-Linux.tar.gz**.

## On the MPC

KONSEQUENT 73 also runs on Akai MPC standalone hardware (MPC XL, Live III and the 32-bit MPCs), built with Akai's MPC
Plugin SDK from the same engine: `mpc/` (its README: `mpc/plugin/README.md`). Six touch pages with large knobs:

| OSC | FILTER | AMP |
| --- | --- | --- |
| ![OSC](docs/mpc/1-osc.png) | ![FILTER](docs/mpc/2-filter.png) | ![AMP](docs/mpc/3-amp.png) |
| **MOD** | **ARP** | **SCREEN** (F6) |
| ![MOD](docs/mpc/4-mod.png) | ![ARP](docs/mpc/5-arp.png) | ![SCREEN](docs/mpc/6-screen.png) |
| **REVERB** (F6 again) | | |
| ![REVERB](docs/mpc/7-reverb.png) | | |

Download: the release's `KONSEQUENT73-<version>-mpc-sdk.zip`, its folder into `VST2 Plugins` on a drive of the MPC
(MPC OS 3.10.1 or later, Preferences → Enhancements (Beta) → Enable Enhancements and External Plugin Support), or
through the OpenMPC Installer.

## Installieren

- **Windows:** Zip entpacken, den Ordner `KONSEQUENT 73.vst3` nach `C:\Program Files\Common Files\VST3\` kopieren,
  in der DAW die Plugins neu einlesen. Hersteller: swtdr34mz.
- **Mac:** Zip entpacken. `KONSEQUENT 73.vst3` nach `~/Library/Audio/Plug-Ins/VST3/`, `KONSEQUENT 73.component`
  nach `~/Library/Audio/Plug-Ins/Components/` (Logic, Ableton als AU). Beim ersten Start meldet macOS ggf., dass der
  Entwickler nicht verifiziert ist: Systemeinstellungen → Datenschutz & Sicherheit → *Trotzdem öffnen*.
- **Linux:** `tar xzf KONSEQUENT73-Linux.tar.gz`; `KONSEQUENT 73.vst3` nach `~/.vst3/`, `KONSEQUENT 73.lv2` nach
  `~/.lv2/` (Bitwig, Reaper, Ardour). `KONSEQUENT 73` ist die Standalone-App (JACK oder ALSA).

## Bedienung

- **Regler:** ziehen (Shift: fein), Doppelklick: Grundwert, Mausrad. **Rechtsklick:** das Menü der DAW für diesen
  Parameter (MIDI Learn, Automation …).
- **Tooltips:** mit der Maus über einem Regler stehen bleiben: sein Name und eine Zeile, was er tut. Das **?** öffnet das Handbuch und schaltet die Tooltips aus und wieder an (für alle swtdr34mz-Plugins).
- **Drehschalter** (OCTAVE, SOURCE, PATTERN): ziehen oder Mausrad, eine Stufe pro Rast.
- **Taster mit Wert** (RANGE, OSC, TYPE, DEST …): klicken weiter, Shift-Klick zurück.
- **KNOB SHIFT** (zwischen den Hüllkurven): die vier Regler jeder Hüllkurve werden zu DELAY, HOLD, VEL AMT und
  KB TRACK (die Beschriftung leuchtet blau).
- **DUO MODE:** OSC 2 spielt eine eigene Note. KB CTRL: HI = OSC 2 die obere Taste, LO = die untere, OFF = OSC 2
  bleibt als Drone stehen (FREQUENCY dann ±3 Oktaven).
- **MOD 1 / MOD 2:** Quelle (TRI, SQR, SAW, RAMP, S+H oder EG/PGM), PITCH AMT (auf OSC 1, beide oder OSC 2),
  FILTER AMT, MOD AMT auf das Ziel unter DEST. Im EDIT-Feld unten: wie stark Mod-Rad, Velocity und Aftertouch den
  Bus skalieren (MOD 1 hört ab Werk aufs Mod-Rad), die PGM-Quelle und das PGM-Ziel.
- **ARPEGGIATOR:** ON, LATCH, RATE (oder SYNC zur DAW), RANGE −2…+2 Oktaven, BACK/FORTH, INVERT, PATTERN UP / DWN /
  ORDR / RND. **REC:** gespielte Tasten werden Schritte (bis 64), REST und TIE (unten im EDIT-Feld) fügen Pause und
  Bindung ein, CLEAR löscht. **SEQ** + ON spielt die Sequenz ab, eine Taste transponiert sie. Die Sequenz wird mit
  dem Projekt gespeichert.
- **REVERB** (unten, in der Mitte): ON schaltet ihn ein, SPACE wählt PLATE oder CATHEDRAL. DECAY ganz rechts = HOLD (die
  Fahne bleibt stehen), MODULATE lässt sie schweben, TONE macht sie dunkler oder heller, MIX ist der Anteil.
- **Fenstergröße:** an der Ecke ziehen; sie wird mit dem Projekt gespeichert, ein neues Fenster öffnet in der zuletzt
  benutzten Größe.
- **QUALITY** (oben rechts): ECO 1X, HIGH 2X (Standard), ULTRA 4X, MAX 8X, RENDER 8X – das Oversampling.
- **SAVE** speichert den Sound unter einem Namen (`Dokumente/KONSEQUENT 73/Presets`, eine `.k37` je Sound).

## The engine

- `dsp/konsequent.h` — the interface: one `ks_t` per plugin instance (no globals).
- `dsp/konsequent.c` — oscillators, mixer, ladder, MULTIDRIVE, envelopes, LFOs, glide, arpeggiator, sequencer.
- `dsp/params_data.c`, `dsp/params.c` — the parameters; `dsp/presets.c` — the factory sounds.

Test it: `cd tests && mkdir -p out && cc -O2 -o demo demo.c ../dsp/*.c -lm && ./demo`

Unofficial and independent: KONSEQUENT 73 is its own instrument, not made, endorsed or supported by any synthesizer
maker.

License: MPL-2.0.

## Phone remote

**PHONE** (in the bottom strip, after the formats): switch it on and scan the QR code with your phone (same Wi-Fi). The phone gets the filter, both envelopes, the mixer as faders, ARP / LATCH / GLIDE / DUO, arp rate, glide time, reverb, PANIC and the presets (< >).
Nothing to install; *New link* makes old codes stop working. Windows may ask once about network access: allow it for
private networks.
**EDIT** on the phone makes it your own page: hide controls, add any other control of the plugin, move and rename them, pick knob / fader / list and make your own tabs (saved on this computer; **DEFAULT** brings the original back).

