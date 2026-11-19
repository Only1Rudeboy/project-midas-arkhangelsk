#!/usr/bin/env python3
"""Image-diff gate for the headless screenshot tests.
compare.py <shot.bmp> <ref.png> [--diff out.png] [--min-psnr 30] [--max-mean 3.0]
compare.py --bless <shot.bmp> <ref.png>
PSNR + mean absolute difference over RGB; small tolerance because software GL
and the timing-driven animation are not bit-exact between runs."""
import sys, argparse
import numpy as np
from PIL import Image

ap = argparse.ArgumentParser()
ap.add_argument("shot"); ap.add_argument("ref")
ap.add_argument("--bless", action="store_true")
ap.add_argument("--diff")
ap.add_argument("--min-psnr", type=float, default=30.0)
ap.add_argument("--max-mean", type=float, default=3.0)
a = ap.parse_args()
img = Image.open(a.shot).convert("RGB")
if a.bless:
    img.save(a.ref); print("blessed", a.ref, img.size); sys.exit(0)
ref = Image.open(a.ref).convert("RGB")
if img.size != ref.size:
    print("FAIL: size %s != reference %s" % (img.size, ref.size)); sys.exit(1)
x = np.asarray(img, dtype=np.float64); y = np.asarray(ref, dtype=np.float64)
d = np.abs(x - y); mse = (d ** 2).mean(); mean = d.mean()
psnr = 99.0 if mse == 0 else 10 * np.log10(255.0 ** 2 / mse)
ok = psnr >= a.min_psnr and mean <= a.max_mean
print("%s: psnr %.2f dB (min %.1f), mean abs diff %.3f (max %.1f)" % ("PASS" if ok else "FAIL", psnr, a.min_psnr, mean, a.max_mean))
if not ok and a.diff:
    Image.fromarray(np.clip(d * 4, 0, 255).astype(np.uint8)).save(a.diff); print("diff image:", a.diff)
sys.exit(0 if ok else 1)
