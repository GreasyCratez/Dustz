# Dustz

![Dustz](docs/screenshots/dustz.png)

The effects section of a turn-of-the-century phrase sampler, for Akai MPC, by GreasyCratez: two vinyl simulators, a
cassette simulator, a warm saturator and twelve more, on a small blue-and-silver sampler with a control deck beside it.
Effect, stereo in / out. All DSP and artwork is our own; no firmware, plug-ins, samples or graphics from any hardware
maker are used.

## The sampler (left side, on every page)

- **Pads 1 to 8** switch 303 VINYL, 404 VINYL, CASS TAPE, WARM SAT, LO-FI, COMP, TAPE ECHO and VERB. **The six small keys**
  switch FILTER + DRIVE, ISOLATOR, CHORUS, PHASER, SLICER and DOWNER. **HOLD** grabs a loop, **PITCH** shifts the pitch. Lit red = on. The
  hardware runs a few at a time; here all sixteen can be on together.
- **VOLUME** is the output. **CTRL 1 to 3** turn the first three controls of the effect you touched last; their names are
  printed under them, like the three knobs on the hardware.
- **The red digits** show the tempo, or the value you are turning. **The footswitch** at the bottom right is the
  bypass; its lamp is lit while the effects are on.

## The effects (right side)

| Page | Columns |
|---|---|
| VINYL | **303 VINYL** Comp, Noise, Wow Flut, Level. **404 VINYL** Freq, Noise, Wow Flut. **CASSETTE** Tone, Hiss, Age (0 to 60 years), Drive, Wow Flut, Catch (the tape sticks and lets go) |
| GRIT | **WARM SAT** Drive (up to 48 dB), EQ Low, EQ High, Level. **LO-FI** Rate, Bit, Filter, Balance. **COMP** Sustain, Attack, Ratio, Level. **FILTER + DRIVE** Cutoff, Resonance, Drive, Type |
| SPACE | **TAPE ECHO** Time, Intensity, Level, Heads. **REVERB** Time, Tone, Balance. **CHORUS** Mode, Noise, Balance. **PHASER** Depth, Rate, Reso |
| HANDS | **SLICER** Pattern, Rate, Depth, Flange. **DOWNER** Depth, Rate, Filter, Reso. **LOOPER** Length, Speed, Size. **PITCH** Pitch (two octaves either way, in semitones), Feedback (each repeat shifts again), Balance, 2nd Voice (Off, -24 to +12) |
| MASTER | **ISOLATOR** Low, Mid, High. Output, Mix, Order (dirt after or before the space effects), Noise When (Always / Playing). Record Speed (33 / 45 / 78), Sync, Tempo, Echo Sync, and the signal path drawn out |
| BENT | our addition, a circuit-bent main board: Skip, Warp, Motor, Spill, Burn, Clock, Bank, and Bend, which switches it all in |

Every column is one Q-Link column, top to bottom. 36 programs, three of them bent.

**The vinyl noise keeps running when nothing plays**, as on a record. Set Noise When to Playing if you do not want that.

## How it was designed

The controls, their ranges and what each effect is for follow the owner's manuals of hardware phrase samplers of that
kind. The tone curve of 303 VINYL (flat below 500 Hz, a hump near 1.4 kHz, a steep fall above about 9 kHz) follows
published measurements.

PITCH has two voices: a two-octave shifter with feedback and balance, and a fixed second voice. It is a delay-line
shifter that picks its splices by comparing waveforms, and adds a delay of roughly 10 to 45 ms to the shifted sound.

**Not measured, so ours:** the compressor's attack, release and ratio, the wow and flutter rates and the noise's
character are designed to behave as described. They were not compared with a hardware unit, so expect the same kind of
sound, not a sample-exact copy.

## Install

Copy the folder `GreasyCratez - VST - Dustz` into a `VST2 Plugins` folder at the top of an MPC drive. The MPC must run
MPC OS 3.10.1 or later with External plugins enabled (Preferences → Enhancements (Beta) → Enable Enhancements and External
Plugin Support).

On an **MPC Sample** it runs as a Knob FX (firmware 1.4.0 or later; MIDI Config → Dev Enhancements (Beta), then Custom
Plug-In Support), installed through its microSD card in SD Card Access mode. The six knobs there: Comp, Noise, Mix; with
SHIFT: WowFlut, WarmDrv, Cutoff.

## Status

0.1.0, tested on an MPC Key 61 (MPC OS 3.11). DSP tests, stress test, host_sim, level and wet checks, the validator and
the logo, Knob FX, preset and preview checks pass on a PC. host_sim gives one warning, for the vinyl noise in silence:
intended.

- CPU on the MPC is not measured. On a PC the programs take 1 to 3 % of a core and everything on at once about 5 to 8 %;
  the MPC's ARM core is several times slower, so stacking all sixteen will be heavy there.
- Not tried on an MPC Sample.

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf) ·
[Reddit u/GreasyCratez](https://www.reddit.com/user/GreasyCratez/),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez).

## Licence

MIT, see [LICENSE](LICENSE). Fonts under the SIL Open Font License and the DejaVu licence (`tools/fonts/`).

## Changes

* 0.1.0 (2026-12-22): first public release.
