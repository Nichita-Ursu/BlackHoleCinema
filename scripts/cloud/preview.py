import csv
import subprocess
import time
from pathlib import Path
from statistics import mean

from PIL import Image, ImageDraw, ImageFont

from cinema import FPS, HD, render, summary

OUT = Path("preview")
SMALL = (1280, 720)
STILLS = (15, 75, 150, 225, 300, 375, 450, 525, 600, 675, 750, 825, 885)
HD_STILLS = (75, 225, 375, 525, 645, 855)
SAMPLES = 3


def still(renderer, frame, size, samples):
    width, height = size
    start = time.perf_counter()
    renderer.stdin.write(f'{frame} {width} {height} {samples}\n'.encode('ascii'))
    renderer.stdin.flush()
    data = renderer.stdout.read(width * height * 3)
    elapsed = time.perf_counter() - start
    if len(data) != width * height * 3:
        raise RuntimeError(f'Incomplete still {frame}')
    memory = Path(f'/proc/{renderer.pid}/status').read_text()
    high = next(int(line.split()[1]) for line in memory.splitlines() if line.startswith('VmHWM:'))
    return data, elapsed, high / 1024


def font(size):
    try:
        return ImageFont.truetype("DejaVuSans.ttf", size)
    except OSError:
        return ImageFont.load_default(size=size)


def contact_sheet(tiles):
    # Where both sizes are available use the HD thumbnail in the timeline.
    sheet = Image.new("RGB", (1600, 64 + 338 * ((len(tiles) + 2) // 3)), "#0c1016")
    draw = ImageDraw.Draw(sheet)
    label = font(22)
    draw.text((16, 30), "BLACK HOLE CINEMA", "#ffffff", font=font(29), anchor="lm")
    draw.text((1584, 30), f"{FPS} fps   /   {SAMPLES} samples", "#a8b7ca", font=label, anchor="rm")
    for index, (frame, (thumb, height)) in enumerate(sorted(tiles.items())):
        x, y = 16 + (index % 3) * 528, 64 + (index // 3) * 338
        sheet.paste(thumb, (x, y))
        draw.text((x, y + 308), f"F{frame:03d}   /   {height}p", "#a8b7ca", font=label, anchor="lm")
        draw.text((x + 512, y + 308), f"{frame / FPS:.2f} s", "#ffffff", font=label, anchor="rm")
    sheet.save(OUT / "contact.jpg", quality=92, optimize=True, subsampling=0)


def performance(rows):
    with (OUT / "performance.csv").open("w", newline="", encoding="utf-8") as out:
        writer = csv.writer(out)
        writer.writerow(["file", "first_frame", "frames", "width", "height", "samples",
                         "wall_seconds", "fps", "renderer_peak_rss_mib"])
        writer.writerows(rows)
    report = ["### Preview performance", "",
              "Stills share the immutable mesh and sky tables. The first still includes their setup. "
              "Motion includes encoding. RSS is the peak resident memory so far per process.", ""]
    for height in (720, 1080):
        times = [row[6] for row in rows if row[4] == height and row[2] == 1]
        report.append(f"- {height}p, {len(times)} individual frames: mean {mean(times):.3f} s, "
                      f"range {min(times):.3f}–{max(times):.3f} s")
    report.append(f"- Estimated aggregate for 900 frames before encoding and setup: {900 * mean(times) / 60:.2f} runner-minutes.")
    report.extend(["", "File | Start (s) | Frames | Size | Samples | Wall (s) | fps | Peak RSS (MiB)",
                   "---|---:|---:|---:|---:|---:|---:|---:"])
    for name, first, count, width, height, samples, seconds, fps, rss in rows:
        report.append(f"{name} | {first / FPS:.2f} | {count} | {width}×{height} | {samples} | "
                      f"{seconds:.3f} | {fps:.3f} | {rss:.1f}")
    markdown = "\n".join(report) + "\n"
    (OUT / "performance.md").write_text(markdown, encoding="utf-8")
    summary(markdown)


def main():
    with subprocess.Popen(['build/cinema', 'batch'], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as renderer:
        preview(renderer)
        renderer.stdin.close()
        if renderer.wait():
            raise RuntimeError('Preview renderer failed')


def preview(renderer):
    OUT.mkdir(exist_ok=True)
    rows = []
    tiles = {}
    for size, frames, suffix in ((SMALL, STILLS, ""), (HD, HD_STILLS, "-hd")):
        for frame in frames:
            name = f"f{frame:03d}{suffix}.jpg"
            pixels, seconds, rss = still(renderer, frame, size, SAMPLES)
            rows.append((name, frame, 1, *size, SAMPLES, seconds, 1 / seconds, rss))
            image = Image.frombytes("RGB", size, pixels)
            image.save(OUT / name, quality=93, optimize=True, subsampling=0)
            tiles[frame] = (image.resize((512, 288), Image.Resampling.LANCZOS), size[1])
    contact_sheet(tiles)

    first, count = 636, 18  # 21.2–21.8 seconds
    movie = "motion.mp4"
    _, seconds, rss = render(first, count, SMALL, SAMPLES, movie)
    rows.append((movie, first, count, *SMALL, SAMPLES, seconds, count / seconds, rss))
    subprocess.run(['ffmpeg','-v','error','-y','-i',movie,'-vf',
                    'select=not(mod(n\\,3)),scale=640:360:in_color_matrix=bt709,tile=2x3',
                    '-frames:v','1','-q:v','2',str(OUT / 'motion.jpg')], check=True)
    # Extra handles on both sides of the edits reveal transient camera collisions
    # and show the portions of the travelling shots missed by the main stills.
    gate = Image.new('RGB',(1600,10*246),'#0c1016')
    draw = ImageDraw.Draw(gate)
    label = font(17)
    for index, frame in enumerate((0,105,135,149, 159,180,195,205, 238,259,292,299,
                                   343,386,429,449, 462,470,486,498, 512,534,580,599,
                                   611,634,657,693, 720,732,748,766, 780,798,813,839,
                                   850,867,882,899)):
        pixels, seconds, rss = still(renderer, frame, (512,288), 2)
        tile = Image.frombytes('RGB',(512,288),pixels).resize((400,225),Image.Resampling.LANCZOS)
        x,y = (index%4)*400,(index//4)*246
        gate.paste(tile,(x,y))
        draw.text((x+6,y+226),f'{frame:03d}    {frame/30:.2f} s','#cfd5d9',font=label)
    gate.save(OUT / 'edits.jpg', quality=91, optimize=True)
    performance(rows)


if __name__ == "__main__":
    main()
