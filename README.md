# YodoVoxAC10

A guitar amplifier effect for macOS (Apple Silicon), inspired by the clean chime and soft breakup of a small British ten-watt valve combo. VST3 and AU, with a custom Doornenbal Audio editor.

![YodoVoxAC10 editor](docs/images/editor.png)

**Version 0.12 is an original DSP design voiced against AC10C1 references.** Its priorities are clear clean tones, pick-sensitive edge-of-breakup and a usable progression into crunch. No third-party amp captures, impulse responses or brand artwork are bundled. This project is independent and unaffiliated with Vox.

## Choose the amp reverb

Use the menu beside **Before / After** to switch between **Original Reverb** (the existing Vox room) and **Princeton Spring** (the two-spring tank from [YodoPrinceton](https://github.com/johandoornenbal/YodoPrinceton)). The **Reverb** knob sets the amount for either model. New instances and older sessions start on Original Reverb. The host can automate the selection and saves it with the session. Changing amp presets leaves the model and routing in place.

Try **Chime**, **Princeton Spring**, **Before** and Reverb around 3, with Airwindows Mix at zero. Short muted notes bring out the spring attack. Before feeds the return through the Vox power stage and speaker. After lets the spring ring out behind the cabinet. The separate Airwindows section works with either model.

## Playing v0.12

The Gain dial now has a much gentler taper. Old Gain 1.5 is new Gain 4.0; old Chime (2.4) is about 5.0. The factory presets and older saved settings are translated to the new dial scale, and normalized host automation retains its previous meaning. Maximum gain is unchanged.

Start with **Chime** at zero input trim. Pick quietly, then strum hard. If chords break up too early, back off Input or switch to **Glassy clean**. For a leaner attack try **Just breaking**. **Warm edge** feeds more bass into the preamp and uses less Master. Match listening levels with Output before judging the difference.

Try **Tight edge** for a lean low end and a softer upper-mid peak. The preset turns Cabinet on for monitoring. Leave Cabinet on when loading an IR here. Turn it off if a separate plug-in handles the cabinet. The Tight edge switch works with any knob settings.

The new switch defaults off. The five v0.2 tones, existing parameter IDs and 16-sample latency are preserved. Keep a copy of v0.1 for exact recall, especially if you previously boosted Input to compensate for low drive.

## Tune your guitar

Play one string at a time and mute the others. The header shows the nearest note and cents relative to A4 = 440 Hz. Left is flat, right is sharp, and the marker turns teal within three cents. Click **Tuner** to hide it. It starts on when the editor opens and reads the dry input without muting or changing the amp.

## Choose a cabinet

**Built-in cabinet** remains the default. Click **Load IR...** or drag one mono or stereo WAV, AIFF or FLAC file onto the editor. Loading a valid impulse response turns Cabinet on. The reverb tumbler under the Reverb dial points left for **Before cab** and right for **After cab**. Click to flip it. Before is the default for both the built-in cabinet and loaded IRs. The position is saved in your project and stays put when you change presets. The Airwindows reverb stage stays after the cabinet and output trim. Use **IR Level** (-18 to +6 dB) to level-match loaded IRs after convolution. Double-click for 0 dB. It is saved in the project and retained while browsing files; it does not change the built-in cabinet or a bypassed cabinet.

- Load one IR, then click **Previous** or **Next** to audition the other compatible files in that folder. The buttons follow natural filename order (2 before 10), wrap at both ends and skip invalid files. Subfolders are excluded.
- Your session stores the original file path for browsing alongside the embedded audio. If the folder moves or you reopen a v0.5 session, use **Load IR...** once to reconnect browsing. The embedded sound still works.
- Use the **Cabinet IR** menu to switch between the built-in cabinet and the last loaded file. Loading another file replaces that slot. Changing amp presets keeps your selection.
- Untick **Cabinet** to bypass both choices. Use this when running a separate cabinet plug-in.
- Each instance saves the IR audio and selection in your DAW project. You can move the source file after saving. Only share sessions containing IRs you have permission to share.
- Use non-silent files up to 2 seconds and 8 MiB, from 8 to 384 kHz. Files are automatically resampled and energy-normalised. Leading silence is preserved. An invalid file leaves the current cabinet in place.

## Airwindows reverb after the amp

Choose one of four original Airwindows algorithms in the **Airwindows Reverb** selector. No extra plug-in is required.

| Algorithm | Character | Controls |
| --- | --- | --- |
| WoodenChest | Short resonant reflections | Select, Resonance, Mix |
| kWoodRoom | Compact wooden room | Regen, Derez, Filter, Early RF, Position, Mix |
| kRockstar2 | Larger performance hall | Regen, Position, DownRez, Distance, Mix |
| kGuitarHall2 | Guitar-oriented hall | Regen, Derez, Filter, Early RF, Position, Mix |

WoodenChest is still the default, with Select 0–16, Resonance 50% and Mix 0%.
For clean and edge-of-breakup tones, try WoodenChest at 8% Mix or one of the new reverbs at its 15% starting Mix. Lower the amp Reverb to hear the room separately.
Regen adjusts feedback; Derez/DownRez adjust the internal processing rate and texture; Filter, Early RF and Position shape the reflected sound. Distance adds the distance-dependent filtering in kRockstar2. Mix is a smoothed linear dry/wet blend: 0% is exact dry, 100% is fully wet.

Each algorithm has independent automatable settings saved with the DAW session.
Amp presets leave them alone. Switching models briefly fades through the dry signal and clears the destination network rather than preserving the old reverb tail indefinitely. The OUT meter measures the final blend.

## Dial in your guitar

1. **Set the recording level first.** Use the instrument or Hi-Z input. Play your hardest chords and aim for peaks around −12 dBFS as a starting point. Leave the plug-in Input at 0 dB. If the interface clips, turn down its gain.
2. **Listen to one signal path.** In REAPER, monitor the armed guitar track through the plug-in. Turn off direct monitoring if you also hear the dry guitar. Use Cabinet for headphones or monitors. If you load a speaker IR after the amp, switch Cabinet off.
3. **Find the clean limit.** Start on Chime with Reverb at zero. Alternate soft single notes and hard chords. Lower Input in 2 dB steps if everything crunches. Raise it in 2 dB steps if hard chords stay completely clean. Try Glassy clean for more headroom.
4. **Make breakup follow your picking.** Try Just breaking with the guitar volume at 7–8, then open it up for louder passages. Increase Master for more compression. Use Output to match the listening level after changing Gain or Master.
5. **Fine-tune with a chord.** If the low strings blur together, reduce Bass before increasing Treble. If the pick sounds sharp, lower Treble half a point. Add a little Reverb last and check the OUT meter again.

## Controls

Use a mono guitar DI or a stereo recorded signal. Set the interface to instrument/Hi-Z and avoid clipping it. Disable REAPER input monitoring on any duplicate dry path.

| Control | Function |
|---|---|
| Input | ±18 dB trim before the amp. Start at 0 dB. |
| Gain | Extended low-drive range: 4.0 now equals 1.5 on the pre-v0.10 dial; maximum drive is unchanged. |
| Bass / Treble | Broad frequency shaping before the nonlinear stages. |
| Master | Drives the power-stage approximation; unlike Output, it changes the sound. |
| Reverb | Room ambience before or after the cabinet, off at zero. |
| Output | Independent post-amp level; turn down if OUT reaches 0 dBFS. |
| Tight edge | Tightens bass before breakup and reduces asymmetric distortion. |
| Cabinet | Enable or bypass the selected built-in cabinet or IR. |
| IR Level | -18 to +6 dB trim for the loaded impulse response only, independent of amp Output. |

The six factory tones are actions in the drop-down, from **Glassy clean** and **Chime** through **Just breaking**, **Warm edge**, **British crunch** and **Tight edge**. They update the amp controls and are automatable. Custom knob positions are remembered in the DAW project. Double-click a knob to reset it, or type the value in its box.

Input meter shows the incoming signal before Input trim; output meter shows the final signal. Let your loudest strums remain comfortably below 0 dBFS on both meters. The amp stage uses fixed 4× oversampling with 16 samples of reported latency (about 0.33 ms at 48 kHz), not including interface/DAW buffering. Cabinet ON uses the selected cabinet. Reverb is an original simple digital room.

## Build, sign and install (Apple Silicon)

Close REAPER or other DAWs. Install Xcode Command Line Tools and CMake 3.22+:

```sh
xcode-select --install # if not already installed
brew install cmake   # if not already installed
git clone https://github.com/johandoornenbal/YodoVoxAC10.git
cd YodoVoxAC10
bash scripts/build-sign-install-mac.sh
```

This configures a native arm64 Release build, runs the DSP and JUCE wrapper checks, ad-hoc signs each bundle and installs:

- `~/Library/Audio/Plug-Ins/VST3/YodoVoxAC10.vst3`
- `~/Library/Audio/Plug-Ins/Components/YodoVoxAC10.component`

Restart REAPER and rescan plugins. Use the VST3 first; select the AU if desired. A downloaded and unpacked CI artifact can also be installed one bundle at a time:

```sh
bash scripts/build-sign-install-mac.sh --install-only "/path/to/YodoVoxAC10.vst3"
```

Other commands:

```sh
bash scripts/build.sh                           # compile / test only
bash scripts/install.sh                         # sign / install built bundles
bash scripts/uninstall.sh                       # remove these two per-user bundles only
bash scripts/build.sh -DJUCE_PATH=/path/to/JUCE   # local JUCE checkout
```

Optional overrides: `YODO_BUILD_DIR`, `YODO_JOBS`, `YODO_VST3_DIR`, `YODO_AU_DIR`. The build pins the JUCE 8.0.12 commit used by YodoInflator. CI on macOS builds VST3/AU and uploads signed bundles. No notarization is provided.

## DSP testing / NAM reference workflow

The amp engine can be built and tested independently of JUCE:

```sh
cmake -S . -B build-dsp -DYODO_BUILD_PLUGIN=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-dsp
ctest --test-dir build-dsp --output-on-failure
```

Without CMake:

```sh
mkdir -p build-dsp
c++ -std=c++20 -O2 -I Source tests/AmpChecks.cpp -o build-dsp/amp_checks
build-dsp/amp_checks
c++ -std=c++20 -O2 -I Source tools/AmpRender.cpp -o build-dsp/amp_render
```

See [NAM A2 reference and calibration workflow](docs/NAM_CALIBRATION.md) for a reproducible way to compare this engine with **locally obtained, authorized** NAM captures. This version does not contain a NAM runtime or load NAM captures in the plugin. The offline workflow measures harmonic response and can fit the existing controls against a local capture. Neither capture files nor measurements should be committed.

See [DSP design](docs/DSP.md) and [third-party notices](THIRD_PARTY.md). The source is initially GPLv3, following YodoInflator's setup.

