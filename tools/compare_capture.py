#!/usr/bin/env python3
"""Compare a local, authorized NAM capture against the analytic amplifier (v0.10 gain dial).
No downloads. The NAM Core render command is supplied by the user.
"""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile
import numpy as np
from scipy.io import wavfile
from scipy.optimize import least_squares

FREQUENCIES = (100, 220, 440, 880, 1760, 3520)
LEVELS = (-32, -20, -12)  # sine peak in dBFS
GAIN_TAPER_EXPONENT = 2.070434545

def gain_dial_from_legacy(gain):
    return 10 * (max(0, min(10, gain)) / 10) ** (1 / GAIN_TAPER_EXPONENT)

SETUPS = {
    "tight": [0, 4.1, 5, 5, 5.5, -11],
    "clean": [0, 1.1, 4.6, 5.7, 4.0, -2],
    "chime": [0, 2.4, 4.5, 5.5, 4.5, -6],
    "edge": [0, 4.1, 4.2, 5.4, 5.5, -10],
    "warm-edge": [0, 4.3, 8.5, 5.4, 4.1, -10],
    "crunch": [0, 8.0, 3.7, 5.2, 6.6, -12],
}
for setup in SETUPS.values():
    setup[1] = gain_dial_from_legacy(setup[1])
NAMES = ("input_db", "gain", "bass", "treble", "master", "output_db")

def probes(rate):
    # Silence between sustained tones allows coupling and envelope states to settle.
    gap, duration = round(.12 * rate), round(.30 * rate)
    fade = round(.015 * rate)
    t = np.arange(duration) / rate
    pieces, windows, start = [], [], 0
    for level in LEVELS:
        for hz in FREQUENCIES:
            sine = 10 ** (level / 20) * np.sin(2 * np.pi * hz * t)
            sine[:fade] *= np.linspace(0, 1, fade)
            sine[-fade:] *= np.linspace(1, 0, fade)
            pieces += [np.zeros(gap), sine]
            # Coherent 0.1 s window at these integer multiples of 10 Hz.
            a = start + gap + round(.17 * rate)
            windows.append((level, hz, a, a + round(.10 * rate)))
            start += gap + duration
    return np.concatenate(pieces), windows

def metrics(samples, rate, windows):
    rows = []
    for level, hz, start, end in windows:
        v = samples[start:end]
        if len(v) != end-start or not np.isfinite(v).all():
            raise ValueError("Invalid rendered signal")
        t = np.arange(len(v)) / rate
        mags = np.array([2 * abs(np.dot(v, np.exp(-2j*np.pi*hz*h*t))) / len(v)
                         for h in range(1, 6) if h*hz < rate/2])
        db = lambda x: float(20*np.log10(max(x, 1e-8)))
        fundamental = db(mags[0])
        harmonics = [db(a / max(mags[0], 1e-8)) for a in mags[1:]]
        rows.append(dict(input_dbfs=level, frequency_hz=hz, fundamental_dbfs=fundamental,
                         harmonic_dbc=harmonics, thd_percent=float(100*np.linalg.norm(mags[1:])/max(mags[0],1e-8))))
    return rows

def objective(reference, candidate):
    errors = []
    for a,b in zip(reference,candidate):
        errors.append((b["fundamental_dbfs"] - a["fundamental_dbfs"]) * 1.0)
        # Ignore near-noise-floor details; emphasize harmonic balance only if audible.
        errors.extend(.32*(max(-60,x)-max(-60,y)) for x,y in zip(b["harmonic_dbc"],a["harmonic_dbc"]))
    return np.asarray(errors)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--model", required=True, type=Path, help="Local authorized .nam capture")
    parser.add_argument("--nam-render", required=True, type=Path, help="Path to NAM Core render executable")
    parser.add_argument("--amp-render", required=True, type=Path, help="Path to Yodo amp_render executable")
    parser.add_argument("--rate", type=int, default=48000, help="Match the NAM training sample rate")
    parser.add_argument("--preset", choices=SETUPS, default="edge")
    parser.add_argument("--cabinet", required=True, choices=["on","off"], help="On for amp+cab captures, off for amp-only captures")
    parser.add_argument("--fit", action="store_true", help="Fit recommended existing controls, not train a neural model")
    parser.add_argument("--output", type=Path, required=True, help="Local JSON report")
    args = parser.parse_args()
    if args.model.suffix.lower() != ".nam" or not args.model.is_file():
        parser.error("--model must be an existing .nam file")
    if args.rate not in (44100,48000,88200,96000):
        parser.error("--rate must be 44100, 48000, 88200 or 96000")
    for p in (args.nam_render,args.amp_render):
        if not p.is_file(): parser.error(f"Executable not found: {p}")
    with tempfile.TemporaryDirectory(prefix="yodo-amp-") as directory:
        root=Path(directory)
        raw,wins=probes(args.rate)
        # Use identical quantized stimulus for both engines; avoid WAV reader ambiguity.
        pcm=np.rint(raw*32768).astype("<i2")
        wavfile.write(root/"probe.wav",args.rate,pcm)
        (pcm.astype(np.float32)/32768).astype("<f4").tofile(root/"probe.f32")
        subprocess.run([str(args.nam_render.resolve()),str(args.model.resolve()),
                        str(root/"probe.wav"),str(root/"reference.wav")],check=True)
        rate,ref=wavfile.read(root/"reference.wav")
        if rate!=args.rate or ref.ndim!=1 or len(ref)!=len(raw):
            raise ValueError("Expected mono, sample-synchronous reference WAV at requested rate")
        if np.issubdtype(ref.dtype,np.integer):
            ref=ref.astype(float)/(2**(np.iinfo(ref.dtype).bits-1))
        reference=metrics(ref,args.rate,wins)
        cabinet=1 if args.cabinet=="on" else 0
        def calculate(x):
            inp,gain,bass,treble,master,out=x
            values=[args.rate,inp,gain,bass,treble,master,0,out,cabinet]
            if args.preset=="tight":
                values.append(1)
            subprocess.run([str(args.amp_render.resolve()),str(root/"probe.f32"),str(root/"candidate.f32"),
                            *map(str,values)],check=True)
            data=np.fromfile(root/"candidate.f32",dtype="<f4")
            if len(data)!=len(raw): raise ValueError("Unexpected candidate length")
            return metrics(data,args.rate,wins)
        baseline=np.asarray(SETUPS[args.preset],dtype=float)
        candidate=calculate(baseline)
        result={"model":args.model.name,"sample_rate":args.rate,"cabinet":args.cabinet,
                "reference":reference,"preset":args.preset,"initial_controls":dict(zip(NAMES,baseline.tolist())),
                "candidate":candidate,"initial_weighted_error":float(np.sqrt(np.mean(objective(reference,candidate)**2)))}
        if args.fit:
            # Keep input calibration fixed; otherwise input trim and gain are degenerate.
            # Focus search on the low-to-medium drive region unless crunch is requested.
            hi_gain=10 if args.preset=="crunch" else gain_dial_from_legacy(7)
            def full(x): return np.r_[baseline[0],x]
            fit=least_squares(lambda x: objective(reference,calculate(full(x))),
                              baseline[1:],bounds=([0,0,0,0,-24],[hi_gain,10,10,10,6]),
                              max_nfev=35,diff_step=.015)
            fitted=calculate(full(fit.x))
            result.update(fitted_controls=dict(zip(NAMES,full(fit.x).tolist())),fitted_candidate=fitted,
                          fitted_weighted_error=float(np.sqrt(np.mean(objective(reference,fitted)**2))),
                          optimizer_converged=bool(fit.success))
        args.output.parent.mkdir(parents=True,exist_ok=True)
        args.output.write_text(json.dumps(result,indent=2)+"\n")
        print(f"Reference comparison saved to {args.output}")
        print(f"Initial weighted error: {result['initial_weighted_error']:.2f} dB")
        if args.fit: print(f"Fitted weighted error: {result['fitted_weighted_error']:.2f} dB")

if __name__=="__main__":
    main()
