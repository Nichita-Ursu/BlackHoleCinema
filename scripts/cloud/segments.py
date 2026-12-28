import argparse
import os
from pathlib import Path

from cinema import HD, render, summary, verify_video

PARTS = range(6)
LENGTH = 150


def render_part(part, samples):
    path = Path(f"part-{part}.mp4")
    first = part * LENGTH
    _, seconds, rss = render(first, LENGTH, HD, samples, path)
    summary(f"### {path} · frames {first}–{first + LENGTH - 1} · {samples} samples\n\n"
            f"{seconds:.2f} s including encoding · {LENGTH / seconds:.3f} fps · "
            f"renderer peak RSS {rss:.1f} MiB · {path.stat().st_size / 2**20:.2f} MiB encoded")


def manifest(samples):
    directory = Path("parts")
    lines = ["ffconcat version 1.0"]
    for part in PARTS:
        path = directory / f"part-{part}.mp4"
        verify_video(path, part * LENGTH, LENGTH, HD, samples)
        lines.append(f"file '{path.name}'")
    (directory / "segments.ffconcat").write_text("\n".join(lines) + "\n", encoding="ascii")
    summary(f"Verified {len(PARTS)} segments in order, frames 0–{len(PARTS) * LENGTH - 1}, "
            f"{samples} samples per pixel.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("render").add_argument("part", type=int, choices=PARTS)
    commands.add_parser("manifest")
    args = parser.parse_args()
    samples = int(os.environ["SAMPLES"])
    if args.command == "render":
        render_part(args.part, samples)
    else:
        manifest(samples)
