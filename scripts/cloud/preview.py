import csv
import subprocess
from pathlib import Path
from statistics import mean

from PIL import Image, ImageDraw, ImageFont

from cinema import FPS, HD, render, summary

OUT = Path("preview")
SMALL = (1280, 720)
STILLS = (15, 75, 150, 225, 300, 375, 450, 525, 600, 675, 750, 825, 885)
HD_STILLS = (225, 645, 855)
SAMPLES = 3


def font(size):
    try:
        return ImageFont.truetype("DejaVuSans.ttf", size)
    except OSError:
        return ImageFont.load_default(size=size)


def contact_sheet(tiles):
    # Frame 225 is rendered at both sizes; use its HD thumbnail in the timeline.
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
              "Still timings include renderer startup and RGB transfer. Motion includes encoding. "
              "RSS is the renderer's peak resident memory for each invocation.", ""]
    for height in (720, 1080):
        times = [row[6] for row in rows if row[4] == height and row[2] == 1]
        report.append(f"- {height}p, {len(times)} isolated frames: mean {mean(times):.3f} s, "
                      f"range {min(times):.3f}–{max(times):.3f} s")
    report.extend(["", "File | Start (s) | Frames | Size | Samples | Wall (s) | fps | Peak RSS (MiB)",
                   "---|---:|---:|---:|---:|---:|---:|---:"])
    for name, first, count, width, height, samples, seconds, fps, rss in rows:
        report.append(f"{name} | {first / FPS:.2f} | {count} | {width}×{height} | {samples} | "
                      f"{seconds:.3f} | {fps:.3f} | {rss:.1f}")
    markdown = "\n".join(report) + "\n"
    (OUT / "performance.md").write_text(markdown, encoding="utf-8")
    summary(markdown)


def main():
    OUT.mkdir(exist_ok=True)
    rows = []
    tiles = {}
    for size, frames, suffix in ((SMALL, STILLS, ""), (HD, HD_STILLS, "-hd")):
        for frame in frames:
            name = f"f{frame:03d}{suffix}.jpg"
            pixels, seconds, rss = render(frame, 1, size, SAMPLES)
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
    for index, frame in enumerate((0,105,135,149, 159,180,195,205, 238,255,278,299,
                                   320,335,412,449, 462,470,486,498, 512,546,575,599,
                                   611,634,657,693, 720,732,748,766, 780,798,813,839,
                                   850,867,882,899)):
        pixels, seconds, rss = render(frame, 1, (512,288), 2)
        tile = Image.frombytes('RGB',(512,288),pixels).resize((400,225),Image.Resampling.LANCZOS)
        x,y = (index%4)*400,(index//4)*246
        gate.paste(tile,(x,y))
        draw.text((x+6,y+226),f'{frame:03d}    {frame/30:.2f} s','#cfd5d9',font=label)
    gate.save(OUT / 'edits.jpg', quality=91, optimize=True)
    performance(rows)


if __name__ == "__main__":
    main()
