"""Records the level 1 intro on a connected Android phone and cuts reference frames from it.

Needs adb (set the ADB environment variable if it is not on PATH) and ffmpeg. The tap and crop coordinates are for a
2400x1080 screen.
"""
import os
import shutil
import subprocess
import time

# adb from the ADB environment variable, else from PATH (Android platform-tools)
ADB = os.environ.get("ADB") or shutil.which("adb") or "adb"

print("Starting screenrecord on phone...")
# Screenrecord on device for 30 seconds
rec_proc = subprocess.Popen([ADB, "shell", "screenrecord", "--time-limit", "30", "/sdcard/level1_intro.mp4"])

time.sleep(1.0)
print("Tapping Level 1 play button (1580, 490)...")
subprocess.run([ADB, "shell", "input", "tap", "1580", "490"])

print("Recording Level 1 intro sequence (waiting 28 seconds)...")
rec_proc.wait()
time.sleep(1.0)

print("Pulling recorded video...")
out_raw = "ref_assets/phone_level1_raw.mp4"
subprocess.run([ADB, "pull", "/sdcard/level1_intro.mp4", out_raw], check=True)

print("Cropping video to 16:9 with ffmpeg...")
out_cropped = "ref_assets/phone_level1_16x9.mp4"
cmd_crop = [
    "ffmpeg", "-y", "-i", out_raw,
    "-vf", "crop=1920:1080:240:0",
    "-c:v", "libx264", "-crf", "18", "-preset", "fast",
    out_cropped
]
subprocess.run(cmd_crop, check=True)

print("Extracting screenshots at 2 fps (every 0.5s)...")
os.makedirs("ref_assets/screenshots", exist_ok=True)
cmd_frames = [
    "ffmpeg", "-y", "-i", out_cropped,
    "-vf", "fps=2",
    "ref_assets/screenshots/phone_lvl1_f%03d.png"
]
subprocess.run(cmd_frames, check=True)

print("Level 1 capture complete!")
