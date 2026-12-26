# The DDD-1020 audio engine

Plain C++17 without JUCE, in two headers. Copy both to use the sound in another project (under the AGPLv3).

| File | What it holds |
|---|---|
| `Source/DelayEngine.h` | Two delay units (A, B), routing, LFOs, ducker, meters |
| `Source/DialMapping.h` | What the dials mean: level, feedback, LFO rate, range x factor, note sync, ratios, tap tempo |

`Source/Presets.h` holds the factory presets. Everything is in `namespace delay`.

## Using it

```cpp
#include "DelayEngine.h"
#include "DialMapping.h"

delay::Engine engine;                          // construct on the message thread: builds the quantiser table (a few ms, once)

void prepareToPlay (double fs, int)  { engine.prepare (fs); }   // allocates the delay memory (about 8 s per unit)
void reset()                         { engine.reset(); }        // clears echoes and filter states, no allocation

void processBlock (...)
{
    delay::Params p;                           // fill once per block from the parameters (see below)
    engine.setParams (p);                    // cheap; changes glide inside the engine (no zipper noise)
    for (int i = 0; i < n; ++i)
        engine.process (inL[i], inR[i], outL[i], outR[i]);      // one stereo frame
    const auto& m = engine.meters();         // input peaks (headroom lamps), LFO values (lamps), ducker activity
}
```

Run the plugin's audio callback with denormals flushed (`juce::ScopedNoDenormals`), as DDD-1020 does.

## Parameters (`delay::Params`)

| Field | Range and meaning | Mapping from a 0..10 dial (`DialMapping.h`) |
|---|---|---|
| `a`, `b` | per-unit settings, `delay::UnitParams` (below) | |
| `routing` | `Parallel`, `Serial`, `CrossFeedback`, `OpenFeedback` | `defaultTaps (routing, l, r, c)` gives the usual output taps |
| `tapL`, `tapR`, `tapC` | what each output plays: `TapOff`, `TapAMixPlus`, `TapAMixMinus`, `TapBMixPlus`, `TapBMixMinus`, `TapADirect`, `TapBDirect`, `TapAEffect`, `TapBEffect`; C is added to both sides at -3 dB | |
| `modMode` | `Separate`, `InPhase`, `OutPhase` (B runs on A's LFO) | |
| `duckAmount` | 0..1 | `percent * 0.01` |
| `duckThreshDb` | dB, -60..0 | |
| `duckReleaseMs` | ms, 20..2000 | |

`delay::UnitParams`:

| Field | Range and meaning | Mapping |
|---|---|---|
| `inputGain` | linear | `levelGain (dial)`: 7 = unity, 4 dB per step |
| `delayMs` | 0.5..4000 ms | `resolveDelayMs (range, factorDial, sync, bpm)`, or `ratioDelayMs (aMs, choice)` for a B that follows A |
| `clockFactor` | delay / range, 0.25..1 (sets the bandwidth and the centre of the modulation) | `clockFactorFor (delayMs, range)` |
| `feedback` | -1.1..+1.1 | `feedbackFromDial (dial)`: the measured S-curve |
| `filter` | -1 (low cut) .. 0 (off) .. +1 (high cut) | `dial * 0.1` |
| `modAmount` | 0..1 | `modAmountFromDial (dial)` |
| `modRateHz` | Hz | `modRateFromDial (dial)` |
| `direct`, `effect` | linear | `dial * 0.1` |

For a condensed plugin, fix the controls you leave out at sensible values (for example `routing = Parallel`, `modMode = Separate`, B mirrored from A), and keep the mapping functions for the ones you show, so the dials feel the same as in DDD-1020.

## Threading and real-time safety

- `prepare()` allocates; call it from `prepareToPlay` only.
- `setParams()`, `process()`, `reset()` and `meters()` do not allocate or lock; call them on the audio thread.
- The lookup table is built when the first `Engine` is constructed (thread-safe static initialisation).

## What the numbers are based on

They come from recordings of one SDD-1200 and from its LFO circuit. The engine reproduces the measured behaviour, not the individual components.

| Area | Behaviour |
|---|---|
| Memory | 12-bit mu-law companded quantiser. Noise follows the signal at about -45 dB; idle noise is about -115 dBFS |
| Level | Clipping starts at -17.9 dBFS with a soft knee to -14.5 dBFS. Second harmonic 0.14 % at -32.5 dBFS |
| Transients | A 1 ms burst loses about 9 dB when loud and 4 dB when quiet; 10 ms and longer pass. Every pass through the feedback loop takes off more |
| Bandwidth | A dip of 3.1 dB (FACTOR x1) to 1.8 dB (x0.25) around 8 kHz, a steep cutoff near 16 kHz, and -1.7 dB at 36 Hz |
| FEEDBACK | S-curve: 0.12 / 0.39 / 0.76 / 1.00 / 1.10 at dial 2 / 4 / 6 / 8 / 10, mirrored for negative values |
| LFO | Triangle, 0.036 Hz at dial 0, 1 Hz at 4, 4.8 Hz at 8, with a soft ceiling at 8 Hz |
| Modulation depth | The delay sweeps around a centre that moves with FACTOR, and the depth falls with a 6.6 Hz one-pole |

### FILTER, echo relative to the unfiltered path
Fitted per dial position with one first-order shelf (corner 1.43 kHz high cut, 1.47 kHz low cut): passband loss G0 and plateau depth P in dB.

| Dial | -10 | -8 | -6 | -4 | -2 | 0 | +2 | +4 | +6 | +8 | +10 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| G0 (dB) | -0.16 | -0.17 | -0.68 | -2.79 | -4.12 | 0 | -2.11 | -4.39 | -4.84 | -2.50 | -2.07 |
| Plateau (dB) | -20.1 | -20.1 | -18.2 | -11.6 | -4.8 | 0 | -1.0 | -3.9 | -7.8 | -21.1 | -21.6 |

The cut is fully developed by +8 / -8 (the last two steps of the dial do nothing more), and there is a broadband loss of up to 5 dB at the mid positions.
Dial positions between the measured ones are interpolated linearly in dB. The unit's detent had drifted slightly, so the ticks were not taken literally.
The fit reproduces all nine measured positions within 1 dB at 100 Hz / 1 kHz / 10 kHz.

### Left out on purpose

- **Tolerances of that one unit.** The LFOs of its two halves differ by about 70 % at the same dial position, and its delay times are 4 % long. The plugin uses the owner's manual's numbers.
- **The Hold / Trigger jack** (sampling).
