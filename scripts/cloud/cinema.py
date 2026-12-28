"""Measure individual renderer processes and stream multi-frame runs to FFmpeg."""

import json
import os
import subprocess
import time
from pathlib import Path

FPS = 30
HD = (1920, 1080)
TIMESCALE = 30000


def summary(markdown):
    print(markdown, flush=True)
    if path := os.getenv("GITHUB_STEP_SUMMARY"):
        with Path(path).open("a", encoding="utf-8") as out:
            print(markdown, file=out)


def frame_tag(first, count, samples):
    return f"BlackHoleCinema first={first} count={count} samples={samples}"


def verify_video(path, first, count, size, samples):
    # Decode in presentation order. Packet order can differ when x264 uses B-frames.
    expected = {
        "codec_name": "h264", "width": size[0], "height": size[1],
        "pix_fmt": "yuv420p", "color_range": "tv", "color_space": "bt709",
        "color_primaries": "bt709", "color_transfer": "bt709",
        "avg_frame_rate": f"{FPS}/1", "time_base": f"1/{TIMESCALE}",
        "nb_read_frames": count,
    }
    probe = subprocess.run([
        "ffprobe", "-v", "error", "-select_streams", "v:0", "-count_frames",
        "-show_entries", f"stream={','.join(expected)}:frame=pts,key_frame:format_tags=comment",
        "-of", "json", path,
    ], capture_output=True, text=True)
    if probe.returncode or probe.stderr:
        raise RuntimeError(f"Cannot decode {path}: {probe.stderr}")
    info = json.loads(probe.stdout)
    stream = info["streams"][0]
    for field, value in expected.items():
        # ffprobe serializes some numeric fields (including frame counts) as strings.
        if str(stream.get(field)) != str(value):
            raise ValueError(f"{path}: expected {field}={value}, got {stream.get(field)}")
    if info["format"]["tags"].get("comment") != frame_tag(first, count, samples):
        raise ValueError(f"{path}: wrong source frame range or sample count")
    frames = info["frames"]
    pts = [frame.get("pts") for frame in frames]
    if pts != [i * (TIMESCALE // FPS) for i in range(count)] or not frames[0]["key_frame"]:
        raise ValueError(f"{path}: invalid starting keyframe or non-sequential timestamps")
    print(f"Verified {path}: frames {first}–{first + count - 1}, {count} frames at {FPS} fps")


def render(first, count, size, samples, movie=None):
    """Return (still bytes or None, wall seconds, renderer peak RSS in MiB)."""
    width, height = size
    if samples < 1 or count < 1 or (movie is None and count != 1):
        raise ValueError("Expected positive samples and either one still or a movie")
    command = ["build/cinema", str(first), str(count), str(width), str(height), str(samples)]
    print(" ".join(command), flush=True)
    pixels = None
    start = time.perf_counter()
    with subprocess.Popen(command, stdout=subprocess.PIPE) as renderer:
        if movie is None:
            pixels = renderer.stdout.read()
        else:
            subprocess.run([
                "ffmpeg", "-hide_banner", "-loglevel", "warning", "-nostdin", "-xerror", "-y",
                "-f", "rawvideo", "-pixel_format", "rgb24", "-video_size", f"{width}x{height}",
                "-framerate", str(FPS), "-i", "pipe:0", "-an",
                "-vf", "scale=in_range=full:out_range=tv:out_color_matrix=bt709",
                "-c:v", "libx264", "-threads:v", "4", "-crf", "17", "-preset", "medium",
                "-pix_fmt", "yuv420p",
                "-color_range", "tv", "-colorspace", "bt709", "-color_primaries", "bt709",
                "-color_trc", "bt709", "-video_track_timescale", str(TIMESCALE),
                "-metadata", f"comment={frame_tag(first, count, samples)}",
                "-movflags", "+faststart", movie,
            ], stdin=renderer.stdout, check=True)
        # Linux wait4 gives the peak of this child alone, excluding FFmpeg and earlier renders.
        _, status, usage = os.wait4(renderer.pid, 0)
        renderer.returncode = os.waitstatus_to_exitcode(status)
        if renderer.returncode:
            raise subprocess.CalledProcessError(renderer.returncode, command)
    seconds = time.perf_counter() - start
    peak_mib = usage.ru_maxrss / 1024
    print(f"{seconds:.3f} s, {count / seconds:.3f} fps, renderer peak RSS {peak_mib:.1f} MiB")
    if movie is not None:
        verify_video(movie, first, count, size, samples)
    elif len(pixels) != width * height * 3:
        raise ValueError(f"Frame {first}: wrong RGB24 byte count ({len(pixels)})")
    return pixels, seconds, peak_mib
