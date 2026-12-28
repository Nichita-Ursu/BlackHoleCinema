import hashlib

from cinema import HD, render, summary


def main():
    summary("### Frame 400 · 1920×1080 · 3 samples\n\n"
            "Run | Seconds | Peak RSS (MiB) | RGB24 SHA-256\n"
            "---:|---:|---:|---")
    hashes = []
    for run in (1, 2):
        pixels, seconds, rss = render(400, 1, HD, 3)
        if not any(pixels):
            raise ValueError(f"Frame 400 is entirely black on run {run}")
        digest = hashlib.sha256(pixels).hexdigest()
        hashes.append(digest)
        summary(f"{run} | {seconds:.3f} | {rss:.1f} | `{digest}`")
    if hashes[0] != hashes[1]:
        raise ValueError("Independent renders of frame 400 have different SHA-256 hashes")
    summary("\nBoth frames are complete, non-black and byte-identical.")


if __name__ == "__main__":
    main()
