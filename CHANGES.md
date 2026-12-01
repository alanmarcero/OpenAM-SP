# KONSEQUENT 73 (formerly KONSEQUENT 37) – changes

The newest first. To release a new version: raise the number in VERSION and put its notes here under
"## <the new number>", each point on one line (the notes go into the Discord post as they are). After the merge into main the release is made by itself (auto-release.yml), the
downloads are built into it, and the website and the Discord post follow.

## 0.7.1
- Fix: the window no longer opens larger than your screen. A fresh install (or a size kept from a bigger screen) now opens at most about 86 % of the screen wide and 78 % high, so the title bar and the resize corner stay in reach - e.g. in Cubase. (Thanks jptoojptoo for the report!)

## 0.7.0
- New name: KONSEQUENT 73 (formerly KONSEQUENT 37). Your projects and your saved sounds carry over; delete the old KONSEQUENT 37 plugin files after installing.
- New look: a graphite brushed-metal panel between teak cheeks, photorealistic knobs with coloured caps (each section its own colour), ice blue backlit buttons and displays.
- The sections now follow the signal: oscillators, mixer, filter, envelopes, then modulation, glide and arpeggiator.
- Dust and smudges now lie on the panel only, never over the knobs. The MPC version has the new look too.

## 0.6.4
<!-- no-announce -->
- A preset has a new name (same sound): FETTES BRETT.

## 0.6.3
- Fix: no more click at the start of legato notes (with the sustain pedal or overlapping keys) when their velocities differ - the new velocity now glides in over a few milliseconds.
- New: click the display to open the preset list - the factory sounds by category, your own under USER.

## 0.6.2
- Larger print on the panel: the knob and button legends, the values under the buttons and the switches' positions are easier to read, also on a 1080p screen.

## 0.6.1
<!-- no-announce -->
Fix: the phone remote connects at once - a phone browser's spare connections no longer hold it up, so no more scanning the QR code twice. The PHONE panel now says that Windows and the phone each ask once about network access.

## 0.6.0
New: TOOLTIPS. Hold the mouse over any knob, fader or button: its name and one line on what it does (the same words as in the new manual). New: the ? button: it opens the manual, and switches the tooltips off and on again (for all swtdr34mz plugins at once).

## 0.5.0
New: PHONE REMOTE. Click PHONE in the bottom strip, switch it on and scan the QR code with your phone (same Wi-Fi). The phone gets the filter, both envelopes, the mixer as faders, Arp / Latch / Glide / Duo, reverb, PANIC and the presets - nothing to install. Windows may ask once about network access: allow it for private networks.
New: your own phone page: tap EDIT on the phone to choose what is on it - hide controls, add any other control of the plugin, move and rename them, pick knob, fader or list and make your own tabs. Saved on this computer; DEFAULT brings the original page back.

## 0.4.2
<!-- no-announce -->
New: a Mac installer (.pkg). Double-click it and the VST3, the AU and the standalone app go into the right folders - no copying and no Terminal (xattr) step any more. The first time, macOS asks once: System Settings -> Privacy & Security -> Open Anyway. Under Customize you can leave parts out.
Based on the installer Adrian Dantas (github.com/adriandantas) built for HYDRATE - thank you!

## 0.4.1
- Easier to read: the window opens as large as your screen comfortably allows (it was 70 % of the panel, so the print was tiny), and the knobs' and buttons' names are a little larger. A size you set yourself is kept as before.

## 0.4.0
- New: section zoom. Click a section's name (MOD 2 or OSCILLATORS; a small magnifier shows under the mouse) and that section fills the window, sharp and fully playable - handy on small screens and laptops. The X, ESC, a click beside it or on its name again brings back the whole panel. (The MPC version stays as it is.)

## 0.3.0
- The bass sound: cleaner gain staging (the filter and MULTIDRIVE no longer squash every sound into a square: low DRIVE warms, high DRIVE growls), the oscillators wander a little as analog ones do and their edges are softer, the saw has an analog ramp's slight curve, the mixer has more headroom and a warm, slightly asymmetric saturation past unity, the ladder keeps more of its low end at high resonance, the filter's key tracking follows the glide, and the VCA rounds the peaks.
- All bass sounds revoiced: the note sounds where it is played (the sub oscillator under it, no longer over it), brighter, with soft note ends instead of clicks. 7 new ones: MOOG FAT, SUB PRESSURE, PUNCH FUNK, DIRTY GROWL, DEEP HOUSE, ROOT 12, DUB BASS.
- New: a lush REVERB where the scope was: two spaces (PLATE and CATHEDRAL), DECAY up to an endless HOLD, MODULATE, TONE, MIX. 4 sounds with it: SPACE LEAD, SHIMMER, PLATE KEYS, FROZEN.
- The panel looks like an instrument that gets played: dust, grease smudges and fingerprints, fine scratches, every knob a little different (its cap, its wear), rubber caps worn differently.
- The window keeps its size: with the project, and a new instance opens at the size last used.
- MPC: a REVERB page (F6 pressed again, after SCREEN), the same worn look on every page.

## 0.2.0
- KONSEQUENT 37 on the MPC (MPC XL, Live III and the 32-bit MPCs): the same engine as the VST3, six touch pages with large knobs (OSC, FILTER, AMP, MOD, ARP, SCREEN), the Q-Links on the page's knobs row by row, a SCREEN page with eight menu pages for the hidden parameters, the sequencer's 64 steps lit as they play.
- 12 new factory sounds (42 in all): DEEP PULSE, DUO BASS, RUBBER, DRIVEN LEAD, PORTAMENTO, VOWEL, GLASS DUO, TREMOLO KEYS, SEQ RUN, GATED PAD, ZAP, NOISE HAT.

## 0.1.0
- First version: two oscillators with a continuous wave (triangle – saw – square – narrow pulse), a sub oscillator, pink noise, mixer feedback, a ladder filter with 6/12/18/24 dB slopes and MULTIDRIVE, two looping DAHDSR envelopes, two mod busses, DUO mode, glide, an arpeggiator and a 64-step sequencer.
- VST3 for Windows, VST3 / AU / Standalone for the Mac, VST3 / LV2 / Standalone for Linux.
- 30 factory sounds.
