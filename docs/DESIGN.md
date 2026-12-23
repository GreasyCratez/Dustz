# Dustz: design notes

Started 2026-12-22: the effects section of a turn-of-the-century phrase sampler as a small box of its own, on a wood
desk with control panels beside it like our pedals.

## Sources

- Owner's manuals of hardware phrase samplers: control layout, parameter lists and ranges.
- Published spectral measurements of the vinyl compressor's tone curve. Facts only: no code, coefficient table or
  sample comes from any unit or anybody else's emulation.
- No published attack, release, ratio, wow or noise measurements were found. Those are ours.

## Signal path (`src/dst_engine.h`)

in > FILTER > ISOLATOR > COMP > PITCH > [CHORUS > PHASER > SLICER > ECHO > REVERB] > [WARM > LO-FI > 303 > 404 > CASSETTE]
> DOWNER > LOOPER > out. ORDER swaps the two bracketed groups. BENT bends the record, the clock and the memory.

Measured by `tests/dsp_test.cpp` on this PC: 303 VINYL against 200 Hz: 1.4 kHz +2.8 dB, 5 kHz -0.9, 9 kHz -6, 14 kHz -24.
COMP 0 / 50 / 100 squeezes a 24.4 dB level difference to 18.7 / 8.0 / 2.4 dB. Wow at 100: 53 / 33 / 23 cents (303 / 404 / tape).

## PITCH

Pitch (two octaves up or down), Feedback, Balance, and a 2nd Voice as its fourth knob. Measured on sines from -24 to +24:
within 2 cents, level within 0.1 dB. The key took the footswitch's place under HOLD; the footswitch and lamp moved to the
strip along the bottom, and its touch area is the strip's whole right end. ISOLATOR moved from HANDS to the fifth page
(MASTER) so that PITCH has a column on HANDS.

## Skin

Our own model in Blender (`tools/render_box.py`, positions in `tools/face_geom.py`). Keys unlit in the plates; lit keys are cut
from the state 1 plate (`tools/skin_parts.py`). CTRL 1-3 are 48 knobs, three per effect, stacked in three places and enabled
by `IndexedEnabling/<effect>/16/<Select>`; the names under them are a 16-frame strip on the same hidden parameter. Touching any
control or key of an effect selects it. "303" and "404" are only effect names; no maker's name is on the skin.
