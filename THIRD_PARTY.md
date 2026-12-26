# Third-party notices

- [JUCE](https://github.com/juce-framework/JUCE) is fetched at commit `29396c22c93392d6738e021b83196283d6e4d850` (8.0.12), or supplied through JUCE_PATH. Consult the JUCE license and the included third-party notices for your distribution. The project follows the GPLv3 convention of YodoInflator.
- [NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore) is an optional external **offline reference renderer**, not linked into this plugin. Consult its own license and dependencies when building it.
- Python's NumPy and SciPy are optional measurement dependencies, not shipped with the audio plugin.
- No third-party captures, IRs, logos or audio are included. Vox and AC10 identify the inspiration only; no endorsement or affiliation is claimed.

## Airwindows reverb algorithms

Source adapted from [Chris Johnson’s WoodenChest](https://github.com/airwindows/airwindows/tree/master/plugins/WinVST/WoodenChest). The plug-in uses the stereo reflection network with a linear mix in place of Depth. Standalone dither and denormal noise injection are omitted.

The following DSP is also adapted from the original Airwindows VST sources, pinned to commit `2b01569fde968f0ff7cd6c8caa0cbb5bea7eff89`:

- [kWoodRoom](https://github.com/airwindows/airwindows/tree/2b01569fde968f0ff7cd6c8caa0cbb5bea7eff89/plugins/WinVST/kWoodRoom)
- [kRockstar2](https://github.com/airwindows/airwindows/tree/2b01569fde968f0ff7cd6c8caa0cbb5bea7eff89/plugins/WinVST/kRockstar2)
- [kGuitarHall2](https://github.com/airwindows/airwindows/tree/2b01569fde968f0ff7cd6c8caa0cbb5bea7eff89/plugins/WinVST/kGuitarHall2)

The processing networks are preserved, with the VST2 wrapper removed, fixed modulation RNG seeds and host-smoothed wet/dry mix. All four are covered by the MIT license below.

MIT License

Copyright (c) 2018 Chris Johnson

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

