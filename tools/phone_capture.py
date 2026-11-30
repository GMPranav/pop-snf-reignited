"""Screenshots a connected Android phone (reference captures), cropped to 16:9.

    python tools/phone_capture.py [--tap X Y] [--delay S] [--out FILE]
Needs Pillow and adb (set the ADB environment variable if it is not on PATH).
"""
import os
import shutil
import subprocess
import time
from PIL import Image

# adb from the ADB environment variable, else from PATH (Android platform-tools)
ADB = os.environ.get("ADB") or shutil.which("adb") or "adb"

def tap(x, y):
    print(f"Tapping ({x}, {y})...")
    subprocess.run([ADB, "shell", "input", "tap", str(x), str(y)], check=True)

def capture(out_path):
    subprocess.run([ADB, "shell", "screencap", "-p", "/sdcard/s.png"], check=True)
    raw_tmp = "ref_assets/screenshots/phone_raw.png"
    subprocess.run([ADB, "pull", "/sdcard/s.png", raw_tmp], check=True)
    
    img = Image.open(raw_tmp)
    w, h = img.size
    print(f"Raw image size: {w}x{h}")
    if w > h:
        crop_w = int(h * 16 / 9)
        offset_x = (w - crop_w) // 2
        cropped = img.crop((offset_x, 0, offset_x + crop_w, h))
    else:
        crop_h = int(w * 9 / 16)
        offset_y = (h - crop_h) // 2
        cropped = img.crop((0, offset_y, w, offset_y + crop_h))
        
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    cropped.save(out_path)
    print(f"Saved cropped ({cropped.size[0]}x{cropped.size[1]}) to {out_path}")

if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser()
    parser.add_argument("--tap", nargs=2, type=int, help="Tap x y before capturing")
    parser.add_argument("--delay", type=float, default=0.0, help="Delay in seconds after tap")
    parser.add_argument("--out", type=str, default="ref_assets/screenshots/phone_screen.png", help="Output file path")
    args = parser.parse_args()

    if args.tap:
        tap(args.tap[0], args.tap[1])
    if args.delay > 0:
        time.sleep(args.delay)
    capture(args.out)
