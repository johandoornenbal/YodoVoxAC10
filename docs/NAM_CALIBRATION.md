# NAM A2 reference and calibration workflow

## Candidate references

Start with direct **amp-head** captures, not amp+cab captures, for a fair comparison of the amp itself.

- [Vox AC-10 by dickjonesify](https://www.tone3000.com/tones/vox-ac-10-752): twelve captures of the AC10C1, including AC10-CLEAN, AC10-Jangle and AC10-FatJangle.
- [VOX AC-10 Edge Of Breakup (DI) by poingg](https://www.tone3000.com/tones/vox-ac-10-edge-of-breakup-di-1715): warm breakup.
- [VOX AC-10 Pushed (DI) by poingg](https://www.tone3000.com/tones/vox-ac-10-pushed-di-1716): optional higher gain benchmark.

Use A2-Full when available; save the exact model and documented knob positions locally under `captures/`. These links are references to the original creators, not redistributed assets. The TONE3000 [terms](https://www.tone3000.com/terms) restrict redistribution; check the license of each individual model and keep models, measurements and any derived model weights out of the public repository. Seek the necessary permission before distributing a learned derivative. For v0.2, CLEAN, CleanER, Jangle, FatJangle-cleaner and FatJangle informed manual voicing. The independent WaveNet evaluation has not been verified against the upstream renderer. Treat the results as relative digital comparisons. The original reamp calibration and cabinet path are unconfirmed.

## Setup

Build Yodo's independent renderer (README) and build the upstream **NeuralAmpModelerCore** render utility in a separate directory. The pinned reference snapshot includes the A2 optimized WaveNet path:

```sh
git clone --recurse-submodules https://github.com/sdatkinson/NeuralAmpModelerCore.git
cd NeuralAmpModelerCore
git checkout 98e6836298529c130241c3a54fc990a2c841f3ec
git submodule update --init --recursive
CXX=clang++ cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target render -j 3
cd ../YodoVoxAC10
python3 -m venv .venv
source .venv/bin/activate
pip install -r tools/requirements.txt
```

The upstream command-line interface is `render MODEL INPUT.wav OUTPUT.wav`. Match the capture's expected sample rate (typically 48 kHz; check its metadata). The Yodo measurement script generates coherent sine bursts at six frequencies and three input levels, runs both renderers with identical samples, and reports the fundamental in dBFS, individual harmonic levels relative to it, and harmonic distortion up through the fifth harmonic. The analysis ignores settling at the beginning of each burst.

```sh
python tools/compare_capture.py \
  --nam-render ../NeuralAmpModelerCore/build/tools/render \
  --amp-render build-dsp/amp_render \
  --model "captures/AC10-CLEAN.nam" --preset clean --cabinet off \
  --rate 48000 --output measurements/clean.json --fit
```

Repeat with the Jangle and Edge Of Breakup DI captures and `--preset chime` or `--preset edge`. Use `--cabinet on` only if comparing to an amp+cab model. The probe levels are digital input peaks, not calibrated dBu. Input trim is held fixed during fitting to avoid trading it against gain. The optimizer fits gain, bass, treble, master and output; reverb is always off. It caps the gain search for clean/edge presets and never modifies project sources. Starting values and reported gain use the v0.10 dial scale (legacy gain 1.5 corresponds to 4.0). It predicts recommended existing knob settings, rather than producing a trained neural model.

For final voicing, compare a separate, original dry guitar take containing picking, strumming and low-level dynamics through both models, applying consistent cabinet filtering and loudness matching. Harmonic tables and least-squares fitting alone do not capture all the feel, compression, time variance or intermodulation behaviour. A capture-derived neural runtime is a separate development milestone and needs proper sample-rate conversion, input calibration, realtime tests and rights review.
