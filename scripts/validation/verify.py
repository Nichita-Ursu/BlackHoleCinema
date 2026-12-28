"""Check the muxed master and publish a compact report from its decoded frames."""

import argparse
import csv
import json
import math
import os
import subprocess
import tempfile
import time
from fractions import Fraction
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

FPS, SECONDS, RATE = 30, 30, 48_000
FRAMES = FPS * SECONDS
JOINS = range(150, FRAMES, 150)
# The retreat continues through the last join. Allow the final near-static hold.
FREEZE_CHECK_END = 858
FADE = math.ceil(28.87 * FPS)
SILENCE = round(25.2 * RATE)
STILLS = (15, 75, 150, 225, 300, 375, 450, 525, 600, 675, 750, 825, 885)
PREVIEW = (1280, 720)
RASTER = (480, 270)


class Report:
    def __init__(self, directory):
        self.directory = directory
        directory.mkdir(parents=True, exist_ok=True)
        self.lines = []
        self.errors = []

    def check(self, passed, message):
        if not passed:
            self.errors.append(message)

    def publish(self, elapsed):
        result = 'FAIL' if self.errors else 'PASS'
        lines = [f'## Encoded master: {result} ({elapsed:.1f} s to verify)', '']
        lines.extend(f'- **Error:** {error}' for error in self.errors)
        text = '\n'.join(lines + self.lines) + '\n'
        (self.directory / 'report.md').write_text(text, encoding='utf-8')
        print(text, flush=True)
        if path := os.getenv('GITHUB_STEP_SUMMARY'):
            with Path(path).open('a', encoding='utf-8') as out:
                print(text, file=out)


def run(*command):
    # Both programs run at log level 'error'. Some decoder errors still exit 0.
    process = subprocess.run(command, capture_output=True, text=True)
    if process.returncode or process.stderr.strip():
        raise RuntimeError(f'{command[0]} exited {process.returncode}: {process.stderr[:1500]}')
    return process.stdout


def probe(movie, report):
    info = json.loads(run(
        'ffprobe', '-v', 'error', '-err_detect', 'explode', '-threads', '4',
        '-show_entries', 'stream:format=format_name,start_time,duration:'
        'frame=media_type,pts,nb_samples,pkt_size,width,height,pix_fmt,color_range,'
        'color_space,color_primaries,color_transfer', '-of', 'json', movie))
    container = info['format']
    report.check('mp4' in container['format_name'].split(','), 'Expected an MP4 container')
    report.check(Fraction(container['start_time']) == 0 and Fraction(container['duration']) == SECONDS,
                 f"Container start {container['start_time']} s, duration {container['duration']} s; expected 0–30 s")

    streams = {s['codec_type']: s for s in info['streams']}
    if len(info['streams']) != 2 or set(streams) != {'video', 'audio'}:
        raise ValueError('Expected exactly one video track and one audio track')
    expected = {
        'video': dict(codec_name='h264', width=1920, height=1080, pix_fmt='yuv420p',
                      color_range='tv', color_space='bt709', color_primaries='bt709',
                      color_transfer='bt709', avg_frame_rate='30/1', r_frame_rate='30/1'),
        'audio': dict(codec_name='aac', sample_rate='48000', channels=2, channel_layout='stereo'),
    }
    for kind, stream in streams.items():
        for field, wanted in expected[kind].items():
            report.check(stream.get(field) == wanted,
                         f'{kind} {field}: expected {wanted}, got {stream.get(field)}')
        tick = Fraction(stream['time_base'])
        duration = stream['duration_ts'] * tick
        report.check(stream['start_pts'] == 0 and duration == SECONDS,
                     f"{kind} start PTS {stream['start_pts']}, duration {duration} s; expected 0–30 s")

        # Decoded presentation order handles B-frames and the AAC priming edit.
        frames = [f for f in info['frames'] if f['media_type'] == kind]
        rate = FPS if kind == 'video' else RATE
        position = 0
        first_bad = None
        for i, frame in enumerate(frames):
            pts = frame.get('pts')
            if first_bad is None and (pts is None or pts * tick * rate != position):
                first_bad = (f'{kind} frame {i}: PTS {pts} at {tick} s/tick; '
                             f'expected {position}/{rate} s')
            position += 1 if kind == 'video' else frame['nb_samples']
        report.check(first_bad is None, first_bad)
        if kind == 'video':
            report.check(position == FRAMES, f'Expected 900 decoded frames, got {position}')
            report.check(int(stream.get('nb_frames', position)) == FRAMES,
                         'Container video frame count differs from 900')
            for key in ('width', 'height', 'pix_fmt', 'color_range', 'color_space',
                        'color_primaries', 'color_transfer'):
                for i, frame in enumerate(frames):
                    if key in frame and frame[key] != stream.get(key):
                        report.errors.append(f'Video {key} changes to {frame[key]} at frame {i}')
                        break
        else:
            # The last AAC access unit can decode beyond the exact MP4 edit end.
            report.check(0 <= position - SECONDS * RATE < 1024,
                         f'Unexpected decoded audio length: {position} samples/channel')

    # The final five seconds of digital silence use almost no AAC packet bytes.
    # Measure the occupied part of the score to assess the encoder's 256k target.
    video, audio = streams['video'], streams['audio']
    audio_tick = Fraction(audio['time_base'])
    active = [f for f in info['frames'] if f['media_type'] == 'audio' and 0 <= f['pts'] * audio_tick < 25]
    kbps = 8 * sum(int(f['pkt_size']) for f in active) / 25_000
    report.check(abs(kbps - 256) <= 25.6, f'AAC measured {kbps:.1f} kb/s over 0–25 s; expected 256 ±10%')
    report.lines.extend([
        f"- {movie.name} · {movie.stat().st_size / 2**20:.2f} MiB · {container['duration']} s",
        f"- {video['codec_name']} · {video['width']}×{video['height']} · {video['pix_fmt']} · "
        f"{video.get('color_range')} / {video.get('color_space')} · {video['avg_frame_rate']} fps · "
        f"{int(video['bit_rate']) / 1e6:.2f} Mb/s",
        f"- {audio['codec_name']} · {audio['sample_rate']} Hz · {audio.get('channel_layout')} · "
        f"{kbps:.1f} kb/s in 0–25 s ({int(audio['bit_rate']) / 1000:.1f} kb/s overall)",
        '- PTS checked against every presentation frame and every decoded audio block, starting at zero.',
    ])


def decode(movie, work):
    # Share the video decoder between the luma scan and the RGB stills. Never
    # synthesize/drop frames or resample the sound to repair a defective input.
    select = '+'.join(f'eq(n,{i})' for i in STILLS)
    raw = ['-fps_mode', 'passthrough', '-c:v', 'rawvideo', '-threads:v', '1', '-f', 'rawvideo']
    run('ffmpeg', '-nostdin', '-v', 'error', '-xerror', '-err_detect', 'explode',
        '-threads', '4', '-filter_threads', '1', '-i', movie,
        '-map', '0:v:0', '-vf', f'scale={RASTER[0]}:{RASTER[1]}:flags=area:in_range=tv:out_range=tv,'
        'format=yuv420p,extractplanes=y', *raw, work / 'luma.raw',
        '-map', '0:v:0', '-vf', f"select='{select}',scale={PREVIEW[0]}:{PREVIEW[1]}:flags=lanczos:"
        'in_color_matrix=bt709:in_range=tv:out_range=full,format=rgb24', *raw, work / 'stills.raw',
        '-map', '0:a:0', '-c:a', 'pcm_f32le', '-f', 'f32le', work / 'audio.raw')


def previews(work, report):
    sheet = Image.new('RGB', (1600, 64 + 338 * math.ceil(len(STILLS) / 3)), '#0c1016')
    draw = ImageDraw.Draw(sheet)
    try:
        font = ImageFont.truetype('DejaVuSans.ttf', 22)
    except OSError:
        font = ImageFont.load_default()
    draw.text((16, 18), 'BLACK HOLE CINEMA     /     ENCODED MP4     /     1080p30', '#ffffff', font=font)
    with (work / 'stills.raw').open('rb') as raw:
        for i, frame in enumerate(STILLS):
            image = Image.frombytes('RGB', PREVIEW, raw.read(math.prod(PREVIEW) * 3))
            image.save(report.directory / f'f{frame:03d}.jpg', quality=91, optimize=True)
            x, y = 16 + (i % 3) * 528, 64 + (i // 3) * 338
            sheet.paste(image.resize((512, 288), Image.Resampling.LANCZOS), (x, y))
            draw.text((x, y + 296), f'F{frame:03d}    /    {frame / FPS:.2f} s', '#c1cee0', font=font)
        report.check(not raw.read(1), 'More than 13 preview frames decoded')
    sheet.save(report.directory / 'contact.jpg', quality=89, optimize=True)


def db(level):
    return f'{20 * math.log10(level):.2f}' if level > 0 else '-inf'


def sound(work, report):
    pcm = np.fromfile(work / 'audio.raw', dtype='<f4').reshape(-1, 2)
    length = SECONDS * RATE
    if not length <= len(pcm) < length + 1024 or not np.isfinite(pcm).all():
        raise ValueError(f'Invalid float PCM: {len(pcm)} samples/channel, expected {length} plus AAC padding')
    pcm = pcm[:length]
    levels = np.abs(pcm)
    peak = levels.max(axis=0)
    tail = levels[SILENCE:].max()
    report.check(peak.max() < 1, f'Decoded audio clips: peak {db(peak.max())} dBFS')
    report.check(tail <= 1e-5, f'Audio after 25.2 s exceeds -100 dBFS: {db(tail)} dBFS')
    active = np.flatnonzero(levels.max(axis=1) > 1e-4)
    last = active[-1] / RATE if len(active) else 0
    report.check(24.9 <= last <= 25.2, f'Last audio above -80 dBFS at {last:.5f} s; expected near 25 s')
    seconds = levels[:25 * RATE].reshape(25, RATE, 2).max(axis=1)
    report.check(seconds.min() > 1e-4, 'Missing audio on at least one channel for a second before 25 s')
    report.lines.extend([
        f'- {length:,} stereo samples on the timeline · {RATE // FPS} per picture frame · '
        f'L/R sample peaks {db(peak[0])} / {db(peak[1])} dBFS',
        f'- Last sample above -80 dBFS at {last:.5f} s · peak from 25.2 s to end: {db(tail)} dBFS',
    ])
    report.lines.extend(['', '### Cue windows', '',
                         'Peak of the decoded mix from each picture cue through the following 80 ms.', '',
                         'Cue | Time (s) | Picture frame | Peak (dBFS)', '---|---:|---:|---:'])
    for cue,at in [('Pressure',8.32),('Alarm',8.43),('Jet',11.2),('Jet',12.7),('Jet',14.1),
                   ('Mast',15.55),('Arc',16.2),('Coolant',16.4),('Arc',17.7),('Arc',19.25),
                   ('Joint',20.35),('Joint',21.3),('Joint',22.15),('Shutdown',22.4)]:
        start = round(RATE * at)
        near = levels[start:start+round(.08*RATE)].max()
        report.check(near > 1e-4, f'Unexpected silence at {cue} {at:.2f} s')
        report.lines.append(f'{cue} | {at:.2f} | {math.ceil(at*FPS)} | {db(near)}')
    report.lines.append('')
    blocks = pcm.reshape(FRAMES, RATE // FPS, 2)
    return levels.reshape(FRAMES, -1).max(axis=1), np.sqrt(np.mean(blocks * blocks, axis=(1, 2)))


def picture(work, report, peak, rms):
    y = np.fromfile(work / 'luma.raw', dtype=np.uint8).reshape(-1, math.prod(RASTER))
    if len(y) != FRAMES:
        raise ValueError(f'FFmpeg decoded {len(y)} frames; expected 900')
    mean, high = y.mean(axis=1), y.max(axis=1)
    delta, changed, lit = np.zeros((3, FRAMES))
    for i, frame in enumerate(y):
        lit[i] = np.mean(frame > 20)
        if i:
            diff = np.abs(np.subtract(frame, y[i - 1], dtype=np.int16))
            delta[i], changed[i] = diff.mean(), np.mean(diff >= 4)

    # Limited-range black is Y=16. Preserve dark images with sparse highlights.
    black = (high <= 18) | ((mean <= 16.2) & (lit < 0.00003) & (high <= 28))
    early = np.flatnonzero(black[:FADE])
    report.check(not len(early), f'{len(early)} black frames before the fade; first indices: {early[:10]}')
    report.check(mean[-1] <= 17 and lit[-1] <= 0.001, 'The final frame did not fade to black')

    # A hard duplicate or six consecutive nearly still intervals in a moving
    # shot are defects. Reset at each edit and allow the final hold and fade.
    moving = np.arange(FRAMES) < FREEZE_CHECK_END
    moving[::150] = False
    still = moving & (delta < 0.05) & (changed < 0.0005)
    edges = np.flatnonzero(np.diff(np.r_[False, still, False]))
    for start, end in edges.reshape(-1, 2):
        if end - start >= 6 or np.any(delta[start:end] == 0):
            report.errors.append(f'Frozen picture at frames {start - 1}–{end - 1}')

    with (report.directory / 'frames.csv').open('w', encoding='utf-8', newline='') as out:
        writer = csv.writer(out)
        writer.writerow(['frame', 'seconds', 'mean_y', 'max_y', 'pct_y_gt20', 'mean_abs_delta_y',
                         'pct_delta_ge4', 'audio_peak_dbfs', 'audio_rms_dbfs'])
        for i in range(FRAMES):
            writer.writerow([i, f'{i / FPS:.6f}', f'{mean[i]:.3f}', high[i], f'{100 * lit[i]:.3f}',
                             f'{delta[i]:.4f}', f'{100 * changed[i]:.3f}', db(peak[i]), db(rms[i])])
    report.lines.extend([
        f'- {len(y)} frames scanned at {RASTER[0]}×{RASTER[1]} · mean Y before fade: '
        f'{mean[:FADE].min():.2f} to {mean[:FADE].max():.2f} · freeze checks through F{FREEZE_CHECK_END - 1}',
        f'- Fade: mean Y at F{FADE - 1} / F885 / F899: {mean[FADE - 1]:.2f} / {mean[885]:.2f} / {mean[-1]:.2f}',
        '', '### Segment joins', '',
        'Mean absolute luma change in limited-range codes. Before and after are medians of five '
        'adjacent transitions. Change at the edit is reported without a jump threshold.', '',
        'Frames | Time | Before | Join | After | Pixels changing by ≥4 | Audio peak across pair (dBFS)',
        '---|---:|---:|---:|---:|---:|---:',
    ])
    for i in JOINS:
        report.lines.append(f'{i-1} → {i} | {i / FPS:.2f} s | {np.median(delta[i-5:i]):.3f} | '
                            f'{delta[i]:.3f} | {np.median(delta[i+1:i+6]):.3f} | '
                            f'{100 * changed[i]:.2f}% | {db(peak[i-1:i+1].max())}')
    report.lines.extend(['', 'See `frames.csv` for synchronized picture and audio levels, '
                         '`contact.jpg` and the 13 individual 720p stills for visual review.'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('movie', type=Path)
    parser.add_argument('report', type=Path)
    args = parser.parse_args()
    start = time.monotonic()
    report = Report(args.report)
    try:
        probe(args.movie, report)
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            decode(args.movie, work)
            previews(work, report)
            peak, rms = sound(work, report)
            picture(work, report, peak, rms)
    except (OSError, RuntimeError, ValueError, KeyError, TypeError, ZeroDivisionError) as exc:
        report.errors.append(f'{type(exc).__name__}: {exc}')
    report.publish(time.monotonic() - start)
    if report.errors:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
