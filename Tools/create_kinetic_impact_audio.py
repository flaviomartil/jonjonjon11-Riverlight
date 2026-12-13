"""Render and verify Riverlight's original Kinetic Courtyard contact cues.

Run with ordinary Python from the project checkout:
    python -B Tools/create_kinetic_impact_audio.py render Saved/KineticImpactWav
    python -B Tools/create_kinetic_impact_audio.py verify Saved/KineticImpactWav

Optional separate import into the project:
    Set RIVERLIGHT_KINETIC_AUDIO_SOURCE to the absolute WAV directory and run
    this script via the pinned UnrealEditor-Cmd -run=pythonscript -script=...
    The four SoundWaves go to /Game/Riverlight/Audio/KineticCourtyard.
    Remove the environment variable after importing. Files and assets are
    created only when explicitly requested and existing names are preserved.
"""

import argparse
from dataclasses import dataclass
import json
import math
import os
from pathlib import Path
import random
import struct
import wave


SAMPLE_RATE = 48_000
SAMPLE_WIDTH = 2
FULL_SCALE = 32_767
ASSET_DIR = "/Game/Riverlight/Audio/KineticCourtyard"
IMPORT_SOURCE_VARIABLE = "RIVERLIGHT_KINETIC_AUDIO_SOURCE"


@dataclass(frozen=True)
class Cue:
    name: str
    milliseconds: int
    peak_dbfs: float
    seed: int
    # Frequency in Hz, initial amplitude, decay in seconds.
    modes: tuple[tuple[float, float, float], ...]
    noise_band_hz: tuple[float, float]
    noise_gain: float
    noise_decay: float

    @property
    def frames(self):
        return SAMPLE_RATE * self.milliseconds // 1_000


CUES = (
    # Dry, high rim and almost no body so a guard is readable at low levels.
    Cue("SW_KineticGuard", 82, -13, 7001,
        ((217, .24, .017), (517, .26, .012), (981, .17, .008)), (640, 3420), 1.05, .009),
    # A quick centered tap with a small cloth edge.
    Cue("SW_KineticLight", 105, -12, 7002,
        ((152, .45, .022), (407, .22, .016), (701, .13, .009)), (340, 2530), .86, .014),
    # A lower and longer contact with a less sharp high end.
    Cue("SW_KineticMedium", 147, -10, 7003,
        ((108, .55, .034), (247, .26, .026), (479, .13, .012)), (210, 1880), .97, .019),
    # A restrained floor thud with a short stone and dust tail.
    Cue("SW_KineticDownward", 224, -8, 7004,
        ((66, .65, .053), (144, .24, .032), (297, .16, .016)), (135, 1410), 1.09, .031),
)


def one_pole(frequency):
    return 1.0 - math.exp(-math.tau * frequency / SAMPLE_RATE)


def synthesize(cue):
    rng = random.Random(cue.seed)
    lower, upper = (one_pole(cutoff) for cutoff in cue.noise_band_hz)
    dc_coefficient = one_pole(22)
    low = high = dc = 0.0
    waveform = []
    attack_frames = int(0.001 * SAMPLE_RATE)
    release_frames = int(0.011 * SAMPLE_RATE)
    for frame in range(cue.frames):
        t = frame / SAMPLE_RATE
        grit = rng.uniform(-1.0, 1.0)
        low += lower * (grit - low)
        high += upper * (grit - high)
        impact = sum(
            gain * math.sin(math.tau * frequency * t) * math.exp(-t / decay)
            for frequency, gain, decay in cue.modes
        )
        mixed = impact + cue.noise_gain * (high - low) * math.exp(-t / cue.noise_decay)
        dc += dc_coefficient * (mixed - dc)
        fade_in = min(frame / attack_frames, 1.0)
        fade_out = min((cue.frames - 1 - frame) / release_frames, 1.0)
        waveform.append((mixed - dc) * fade_in * fade_out)
    level = FULL_SCALE * 10 ** (cue.peak_dbfs / 20)
    scale = level / max(map(abs, waveform))
    return [round(value * scale) for value in waveform]


def render(directory):
    existing = [directory / f"{cue.name}.wav" for cue in CUES if (directory / f"{cue.name}.wav").exists()]
    if existing:
        raise FileExistsError(f"Choose a fresh output directory. Existing contact sound: {existing[0]}")
    directory.mkdir(parents=True, exist_ok=True)
    for cue in CUES:
        samples = synthesize(cue)
        with (directory / f"{cue.name}.wav").open("xb") as target:
            with wave.open(target, "wb") as wav:
                wav.setnchannels(1)
                wav.setsampwidth(SAMPLE_WIDTH)
                wav.setframerate(SAMPLE_RATE)
                wav.writeframes(struct.pack(f"<{len(samples)}h", *samples))


def verify(directory):
    results = []
    for cue in CUES:
        source = directory / f"{cue.name}.wav"
        with wave.open(str(source), "rb") as wav:
            metadata = (wav.getnchannels(), wav.getsampwidth(), wav.getframerate(), wav.getnframes(), wav.getcomptype())
            expected = (1, SAMPLE_WIDTH, SAMPLE_RATE, cue.frames, "NONE")
            if metadata != expected:
                raise ValueError(f"{source} has WAV parameters {metadata}. Expected {expected}.")
            samples = struct.unpack(f"<{cue.frames}h", wav.readframes(cue.frames))
        peak = max(map(abs, samples))
        nonzero = sum(value != 0 for value in samples)
        if peak >= FULL_SCALE or nonzero < cue.frames // 2 or samples[0] != 0 or samples[-1] != 0:
            raise ValueError(f"{source} has clipping, a silent body, or a discontinuous endpoint.")
        peak_dbfs = 20.0 * math.log10(peak / FULL_SCALE)
        final_millisecond = max(map(abs, samples[-SAMPLE_RATE // 1_000:]))
        if abs(peak_dbfs - cue.peak_dbfs) > .04 or final_millisecond > peak * .011:
            raise ValueError(f"{source} missed its peak target or end fade.")
        results.append({
            "name": cue.name,
            "duration_ms": cue.milliseconds,
            "sample_rate_hz": SAMPLE_RATE,
            "bit_depth": SAMPLE_WIDTH * 8,
            "channels": 1,
            "peak_dbfs": round(peak_dbfs, 3),
            "nonzero_samples": nonzero,
            "last_ms_peak": final_millisecond,
        })
    return results


def import_unreal(source):
    import unreal

    verify(source)
    library = unreal.EditorAssetLibrary
    for cue in CUES:
        if library.does_asset_exist(f"{ASSET_DIR}/{cue.name}"):
            raise FileExistsError(f"Existing SoundWave preserved: {ASSET_DIR}/{cue.name}")

    tasks = []
    for cue in CUES:
        task = unreal.AssetImportTask()
        properties = {
            "filename": str(source / f"{cue.name}.wav"),
            "destination_path": ASSET_DIR,
            "destination_name": cue.name,
            "automated": True,
            "replace_existing": False,
            "replace_existing_settings": False,
            "save": False,
        }
        for key, value in properties.items():
            task.set_editor_property(key, value)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

    imported = []
    for cue, task in zip(CUES, tasks):
        paths = task.get_editor_property("imported_object_paths")
        path = f"{ASSET_DIR}/{cue.name}.{cue.name}"
        if list(paths) != [path]:
            raise RuntimeError(f"Expected {path} from the WAV factory. Imported {list(paths)}.")
        sound = library.load_asset(path)
        if not isinstance(sound, unreal.SoundWave):
            raise RuntimeError(f"{path} was not imported as a SoundWave.")
        imported.append(sound)
    for sound in imported:
        if not library.save_loaded_asset(sound, only_if_is_dirty=False):
            raise RuntimeError(f"Could not save {sound.get_path_name()}.")
        unreal.log(f"Riverlight kinetic audio imported {sound.get_path_name()}")


def main():
    source = os.environ.get(IMPORT_SOURCE_VARIABLE)
    if source:
        source_dir = Path(source)
        if not source_dir.is_absolute():
            raise ValueError(f"{IMPORT_SOURCE_VARIABLE} must use an absolute WAV directory.")
        import_unreal(source_dir)
        return

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("render", "verify"))
    parser.add_argument("directory", type=Path, help="Directory for the four mono WAV sources.")
    args = parser.parse_args()
    if args.action == "render":
        render(args.directory)
    print(json.dumps(verify(args.directory), indent=2))


if __name__ == "__main__":
    main()
