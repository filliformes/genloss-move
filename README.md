# GenLoss

Cassette wear and pump for [Ableton Move](https://www.ableton.com/move/), as an audio effect for
[Schwung](https://github.com/charlesvestal/schwung).

Tape drive, ageing, wow and flutter, hiss, crackle, dropouts, a pumping compressor and a filter at the very end of the chain.

## Install

It is not in the Schwung catalog yet. Open `http://move.local:7700`, go to Modules, then **Install Custom Module**: type `filliformes/genloss-move`,
or upload `genloss-module.tar.gz` from the [latest release](https://github.com/filliformes/genloss-move/releases/latest).

Requires Schwung 1.9.0 or later. On the Move it used 2 to 4 % of an audio block before its last review, which made it about a fifth heavier.

After an update, restart the Move: it keeps the version it has already loaded.

This is a first version: most presets and ranges were set by measurement and still have to be judged by ear.

## Controls

| Knob | Tape | Range | Drive | Range |
|---|---|---|---|---|
| 1 | Mix | dry to wet; also scales wow and flutter | Gain Type | Boost, Overdrive, Mello (warm tape: more bass, soft treble) |
| 2 | Tape Age | 0-60 years; past about 40, Drops and Snags can come in | Gain | 0-100 % |
| 3 | Noise | off, then about -90 to -28 dBFS | LP-BP-HP | sweep low-pass, band-pass, high-pass |
| 4 | Crackle | 0-100 % | Cutoff | 40 Hz-20 kHz, open |
| 5 | Wow | 0-100 % | Comp Level | -24 to +12 dB |
| 6 | Wow Speed | 0.2-3 Hz | Attack | 0.1-50 ms |
| 7 | Flutter | 0-100 % | Release | 40 ms-1 s |
| 8 | Flut Speed | 4-15 Hz | Sustain | pump depth; 0 = compressor off |

Page 3, **Settings**. At these defaults it changes nothing:

| | Knob | Range | Default |
|---|---|---|---|
| 1 | Noise Gate | On, Off; fades the hiss out after the sound stops | On |
| 2 | Spread | 0 = everything mono, like one tape track; 25 % = stereo as it came in, with mono noise; above, left and right wobble, fail and hiss apart | 25 % |
| 3 | Drops | On, Off; the dropouts of tape past 40 years | Off |
| 4 | Snags | On, Off; the pitch snags of tape past 40 years | Off |
| 5 | Dry Type | Clean, Chorus: Mix then blends in the same tape without its wobble | Clean |
| 6 | Classic | off, then a sample rate of 24 down to 1.5 kHz | off |
| 7 | Preset | 13 sounds: Default, Fresh Tape, Wide Drift, Ambient Noise, Old Mixtape, Worn Out, Big Pump, Seasick, Tape Chorus, Radio, Crunch, Old Sampler, Broken Deck. Sets every knob | Default |
| 8 | Randomize | rolls a new sound; keeps Mix, Comp Level, Noise Gate, Drops and Snags | |

On **Master FX**, a Schwung effect hears only Schwung's audio, not Move's own tracks.

Good to know:

- Closest to Mello's tape: Gain Type Mello, Gain at 40 %, Tape Age at 0. Tape Age then adds its own wear on top.
- To make it pump: raise Sustain. The filter comes last, so the kick can be filtered out and the music still pumps.
- The sound comes out 1.5 ms late, so that the limiter at the end can see a peak coming. Wow delays it a little more. With Mix at 0 and the filter open it is
  the untouched input, not late.
- LP-BP-HP around 10 % with Cutoff open is a low cut at about 35 Hz.
- Randomize has no undo: save what you like first.

## Build

    python -I scripts/gen_ui.py   # after a change to the parameter table
    tests/run.sh                  # needs Docker
    scripts/build.sh              # dist/genloss-module.tar.gz
    scripts/install.sh            # to move.local

## Credits

- [GenLoss for MPC](https://github.com/GreasyCratez/GenLoss) by GreasyCratez (MIT): tape EQ table, failure and random generators.
- [Mello](https://github.com/filliformes/mello-move) by Filliformes (MIT): its tape, saturation curves and filter method.
- Idea by Neuro.

GenLoss for Schwung is independent work. It is not GreasyCratez's GenLoss for MPC, and is not affiliated with or endorsed by the maker of any tape pedal.

MIT, Filliformes. See `LICENSE`.
