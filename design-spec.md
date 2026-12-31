# GenLoss: tape wear and pump for Schwung

Name **GenLoss**, id `genloss` (2026-12-30). The id is permanent once released.
`audio_fx`, API v2, MIT, author Filliformes. Folder: `genloss-move`.

**Request (Neuro):** cassette lo-fi like Mello, as an insert for a track or the master. Hiss from almost nothing to a lot, bandpass
filtering, and a compressor that pumps. Added later: noise that goes quieter than "quiet", adjustable wow speed, and a filter at the end
of the chain, possibly LP to BP. No reverb, delay or texturizer. Two pages, 16 knobs, "short 'n sweet".

## The pages

Neuro's 16 knobs, in his order.

| | Page 1: Tape | Range | Default | Page 2: Drive / Filter / Pump | Range | Default |
|---|---|---|---|---|---|---|
| 1 | Mix | 0-100 % | 100 | Gain Type | Boost, Overdrive, Mello | Boost |
| 2 | Tape Age | 0-60 years | 12 | Gain Level | 0-100 % | 0 |
| 3 | Noise | off, then -90 to -28 dBFS | 15 (-81) | Filter Shape | sweep LP > BP > HP | LP |
| 4 | Crackle | 0-100 % | 0 | Cutoff | 40 Hz-20 kHz | open |
| 5 | Wow | 0-100 % | 15 | Comp Level | -24 to +12 dB | 0 |
| 6 | Wow Speed | 0.2-3 Hz | 0.5 | Attack | 0.1-50 ms | 5 |
| 7 | Flutter | 0-100 % | 10 | Release | 40 ms-1 s | 200 |
| 8 | Flutter Speed | 4-15 Hz | 7 | Sustain | 0-100 % | 0 (off) |

One change to his list: the LP/BP/HP switch becomes a sweep on the same knob. LP with Cutoff fully open is the neutral position.

Page 3, Settings (2026-12-30), from the reference pedal's switches: Noise Gate, Spread, Drops, Snags, Dry Type, Classic, Preset, Randomize.
At the defaults the output is the same, sample for sample, as before these knobs existed (60000 blocks of random settings).

- **Spread**: the right side gets its own dropouts and snags (linear), and each side its own slow wander, up to 1.5 ms (squared, so 30 % is subtle). Mono in
  gives moving stereo, so the pedal's mono-in switch is not needed.
- **Dry Type, Chorus**: the dry part is the same tape standing still. The moving one runs 7 ms late, or it would flange. Mix 0 is then still tape, not the input.
  The two partly cancel at Mix 50 (first notch near 60 Hz, moving): 2 dB are given back.
- **Classic**: the sample-rate knob of the pedal's older mode, 24 to 1.5 kHz, after the dropouts and before the noise. Its filters are already on page 2.
- **Randomize**: 12 % of rolls have tape past 40 years; 200 rolls on a beat: -2.6 dB on average, lowest -8.7. It stops short of the narrowest band-pass, where a beat nearly vanished (-24 dB).
- **Drops, Snags**: off by default since the presets came; a set saved before the switches existed gets them on, as it sounded.
- **Preset**: 13 factory sounds (`src/engine/presets.h`), each setting all 22 knobs. 1 is the defaults, 3 (Wide Drift) and 4 (Ambient Noise) were made by ear on the Move. On a beat
  the level above 300 Hz stays between +1 and +5 dB of the input. State keeps the name as a label only: loading a set never reloads the preset over the
  knobs. The key is `preset` on purpose: Schwung keeps that one out of scenes, automation and Learn, and reads the other knobs again after it.
- **Switching** showed two ticks that turning a knob could already make: the low-pass came in empty when Cutoff left Open, and the makeup gain and the Chorus
  blend moved in steps of 16 samples. Fixed; held sounds are bit-identical (12 presets, 17 s each). `tests/probe.c`, "ticks".
- Left out: hum bypass (no hum here), and the switches that move knobs (Schwung's LFOs do it).

## Signal path

```
in -> Gain -> tape record (saturation) -> transport (wow, flutter, snags) -> age loss and dropouts
   -> + hiss, crackle -> Compressor -> Comp Level -> Mix -> Filter -> out
                                 ^ detector does not hear the added hiss
```

## What comes from where

Measured on 2026-12-30 at 44.1 kHz on a PC, with GenLoss 0.4.0 and Mello's own functions. Scripts: `tests/design-probe/`.

| Part | GenLoss | Mello | Choice |
|---|---|---|---|
| Hiss | -83 to -29 dBFS over its two ranges, always on or gated | -66 to -56 dBFS from Degrade 25 % to 100 %, only while sound plays | one knob, wider than both: off, then -90 to -28 dBFS |
| Wow | random, up to 95 cents peak, no speed knob | regular 0.4 Hz sine, 35 cents | both: regular when new, more random with Age |
| Flutter | random, 2 to 10 Hz, 20 cents peak, also moves level | regular 6.5 Hz plus noise, 25 cents | same blend, keeping the level wobble |
| Saturation | level stays within 1.7 dB, second harmonic only near the top | warm second harmonic from the start (MkII, Worn), up to 14 dB louder | Mello's curves with GenLoss's level matching |
| Tone | 12 machine EQs, treble edge from 15 kHz down to 2.7 kHz | bass bump, treble shelf; only Worn is clearly dark | GenLoss's EQs, stepped through by Age |
| Dropouts | 20 to 350 ms with ramps, plus pitch snags | one sample long: heard as a tick | GenLoss |
| Crackle | 3 to 17 per second, peaks near -13 dBFS | ticks tied to Degrade | new: neither is "soft, spaced" |
| Filter | resonant LP and HP, Classic mode only | 36 dB/octave LP and HP, no band-pass | Mello's slope, new LP > BP > HP sweep |
| Pump | none | limiter only: 0 dB reduction on a beat peaking at -6.6 dBFS | new, from the EHX Platform's rules |

## Decisions

**Age is the main macro.** It replaces GenLoss's Model, Saturate and Failure knobs, which are not in Neuro's list. Years glide through
the machine EQs without steps: reel, 4-track, personal player, VHS copies 1 to 3, decayed. Saturation goes from clean to Mello's MkII to Worn.
Dropouts and snags start only past about 40 years, so subtle settings never glitch. Range as on the SP-404MKII's Cassette Sim (0 to 60 years).

**Gain sits before the tape.** Boost pushes the tape harder, so it doubles as the missing Saturate knob. Overdrive is Mello's MkII tube curve
with its known DC fault corrected, and level matched. The Platform has its drive after the compressor; this is a deliberate change.

**Mix moves the wow with it.** Blending dry sound with a moving copy makes a comb: GenLoss at unity dry and moderate wow gave notches
around -18 dB. That is a chorus, wrong for a master insert. Here dry and wet share one tape transport, whose depth follows Mix. At 0,
with the filter open, the output equals the input exactly. The chorus trick is there on purpose only: Dry Type on page 3.

**Depth is in cents, separate from speed.** In GenLoss the depth is a delay time, so turning speed up would also deepen the pitch.

**Compressor: the Platform's rules.** Neuro's four knobs are the pedal's own main controls (Vol, Attack, Release, Sustain). From its manual:
threshold fixed at -35 dB, Sustain sets the **ratio**, both channels share one detector. Its limiter mode is left out. The manual credits pumping to
fast Release, so Sustain sets how deep the pump is and Release how fast it returns. Prototype on a 120 BPM kick with a pad:

| Setting | Gain movement per kick |
|---|---|
| Sustain 25 / 50 / 75 / 100 %, release 200 ms | 3.0 / 6.0 / 9.1 / 12.1 dB |
| Sustain 75 %, release 50 / 200 / 800 ms | 9.8 / 9.1 / 4.2 dB |
| Same, with the usual 90 Hz detector filter | 6.0 dB, so no such filter here |
| High-pass at 600 Hz, filter before / after the compressor | 0.0 / 9.1 dB |

The last row supports Neuro's wish for the filter at the end: the kick can be filtered out and the music still pumps.
Built: automatic makeup returns 0.9 of the reduction at -12 dBFS. Half, as first planned, made the beat 10 dB quieter at full Sustain;
now its loudness stays within 1 dB at every Sustain (release 200 ms). The manual gives no times in ms, so the ranges are ours.

**Hiss breathes.** Noise is added before the compressor but not heard by its detector, so it dips with each kick. The Noise Gate (On by
default) fades it out after the sound stops.

**Noise goes down to the limit of the hardware.** Equal knob steps are equal steps in dB (0.63 dB per 1 %), so the bottom is as easy to set as
the top: 1 % is -90 dBFS, 10 % -84, 25 % -75, 50 % -59, 100 % -28. GenLoss's quietest tested setting was -83 and Mello's -66. It stops at -90
because a Schwung effect outputs 16 bits: at -96 only a third of the samples are not zero, and hiss turns into scattered ticks. The
makeup gain is taken off the noise, so the knob means the same level at any Sustain.

**Filter last, as a sweep.** It comes after Mix, so it also cuts the dry sound and the hiss. One knob goes from LP (0 %) through BP (50 %, about
1.5 octaves wide) to HP (100 %): first the low edge rises, then the high edge opens. 36 dB/octave on both sides. Computed on pink noise at
300, 800 and 2500 Hz: at most 0.36 dB of change per 1 % step, no loss at the centre of the band. A type switch jumps 3 to 7 dB and
would click or need a fade. LP to BP alone would leave out HP, which his list asks for; the sweep holds all three.

## Left out

Tape stop, freeze, BENT, ramping, hum, the filters of Classic mode, and Mello's auto-wah (not among
the 16 knobs; a sweep leaves no slot for it), vibrato, rotary, delays and reverb.

## After the first feedback (0.2.0, 2026-12-30)

- **Noise and crackle are mono**, as at the end of a tape. Spread opens them, at the same loudness: at 100 % they are as wide as in 0.1.0.
- **Grit on bass with Sustain up, Gain at 0.** Not the detector: held bass is as clean at Sustain 100 as at 0. The makeup lifts the start of a spaced kick up
  to 15 dB over full scale before Attack has closed, and the safety curve clipped it, without anti-aliasing. Now a limiter with 1.5 ms of look-ahead holds
  the peaks at -0.9 dBFS. Energy above 800 Hz, Sustain 100, Attack 50 ms, against the same sound with nothing to clip: +18 to +20 dB before, +1 now.
  Tried and dropped: an instant limiter and a soft knee, 6 to 10 dB worse. Cost: 1.5 ms of delay, except at Mix 0 with the filter open.
- Still true: Sustain lifts what is quiet, so the tail of a lo-fi sample and its own grit come up by as much as 14 dB. That is the compressor.

- **Spread at 0 is fully mono** (0.3.0, second feedback: stereo from an effect before it still came through). The tape gets the middle of the two sides; the
  dry part of Mix keeps the input as it came. If this had been the default, adding GenLoss would turn a stereo track mono, so the old range now starts at 25 %:
  new = 25 + 0.75 x old. 25 % is the default and sounds as 0 did. State carries `"format":"2"`; older sets are converted when loaded.

## DSP review (2026-12-30, an independent reader plus our own probes)

Fixed, each with a case in `tests/probe.c` that fails on the engine before it. Held sounds are the same (13 presets, below a tenth of a 16-bit step), except
that a rumble under 30 Hz is gone.

| Fault | Before | After |
|---|---|---|
| Sustain turned down: its makeup left before the gain reduction | hole of 14 to 16 dB, up to 1.5 s | within 0.2 dB |
| Classic switched on again played its last old step | -20 to -53 dBFS out of silence | silent |
| A new copy ticked on its first samples | up to -25 dBFS (presets) | below -140 |
| Filter just off neutral: part filter, part plain sound = a notch | -14 dB at 16 kHz (Cutoff 98 %), -28 dB at 20 Hz (Shape 3 %) | flat |
| Gain, Mix, Age and Dry Type moved in steps of 16 samples | -40 dBFS at worst between presets | -50 |
| Two copies on two tracks made the same hiss and wobble | likeness 1.000 | 0.001 |
| Rounding in the 10 Hz high-pass: rumble below 30 Hz on new tape | -62 dBFS | -127 |
| Age jump with much Wow bent the pitch 400 cents; Mix 0 ticked on full-scale peaks; the library changed its loader's float mode | | limited; faded; linked apart |

Cost on a PC: 9.3 to 11.4 us per block at the defaults, 16.4 to 18.8 with everything on. Not measured on the Move.
Known and left: Overdrive at 100 % aliases (-29 dBc on a 5 kHz tone at -6 dBFS, -18 on 38-year tape); with Shape at HP, Cutoff does nothing above 87 %.

## Next to Mello (same tones through both, 300 Hz at -12 dBFS)

Without Gain Type Mello, only the saturation was close: Mello lifts 120 Hz by 5.6 to 7.5 dB (MkII, Worn) where Tape Age gives 1.5 to 2.7 and thins the
bass past 28 years, and its treble is a soft shelf (-2 dB MkII, -5 Worn) where Tape Age cuts. So it was added as the third Gain Type:

- Head bump, curve and treble of Mello's tape, from MkII at the bottom of Gain to Worn with full Saturation at the top. Same order as in Mello.
- At Tape Age 0 it is within 0.7 dB of Mello at 120 Hz, 0.3 dB of Worn in the treble at Gain 100, and its harmonics are within 5 dB. Tape Age still adds its own.
- Left behind: Mello's DC, and its loudness (8 to 15 dB up with Saturation). 1.5 dB is taken off because the bass makes beats louder.
- The clean 3rd-harmonic curves of M400 and M300 are not in GenLoss.

## Built and measured (2026-12-30, `tests/probe.c`)

- Wow needs room to swing, so it delays the sound: 1.4 ms on average at the default, 9 ms at 50 %, 28 ms at 100 % (0.5 Hz).
  Below about 0.4 Hz at full depth, the swing is held at 40 ms and gets shallower instead.
- Aliases at full Boost on a loud 5 kHz tone: -40 dB, against -27 for the same curve untreated.
- With everything on, 0.5 % of one core of the PC. This says little about the Move.

## Measured on the Move (2026-12-30, Schwung 1.12.0)

- The installed `.so` run outside Schwung: 48 us per block at the defaults, 84 with everything on (1.7 and 2.9 % of 2902 us); 79 and 120 with a cold cache.
- In Schwung, Master FX slot 4, Mix 0, tracks idle: 59 us average at the defaults, 77 with everything on, 124 at most. Overruns stayed at 29 per 15 s with and
  without it. Loaded and removed twice, state saved by Schwung.
- `adapter`, `fuzz` and the 12 `probe` cases pass there.
- Move logged 62 `audio-dropouts` lines while `tests/device.c` ran with its cold-cache pass, and none while GenLoss ran in Schwung. The test is the likely
  cause (not proven), so that pass is now opt-in.

## Not known yet

- Most ranges and presets by ear: they were set by measurement.
- The CPU of the reviewed version on the Move.
- On Master, a Schwung effect hears only Schwung's audio, not Move's own tracks.
- The catalog already has CHOWTape and TAPESCAM. The difference here is Age with real failures, the noise range and the pump.

## Sources and licences

- GenLoss 0.4.0 by GreasyCratez, MIT: tape EQ table, failure and random generators. Keep its copyright notice.
- Mello, MIT, Filliformes: saturation curves, DJ filter method.
- No code from Super Boum or Loopex: they are GPL-3.0.
- Manuals, for behaviour only: Chase Bliss Generation Loss MKII, EHX Platform, Roland SP-404MKII. No pedal names in the product.

## Done means

Engine in `src/engine/` with no host code, Schwung adapter in `src/dsp/`. Tests: Mix 0 with the filter open equals input, silence stays silent with the gate on, level
steady across Age and Gain, no clicks while sweeping any knob, the pump table reproduced, no NaN at extremes, state restored exactly.
