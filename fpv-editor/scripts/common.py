"""Shared helpers: ffmpeg/ffprobe calls, encoder choice, fonts."""
import json
import os
import platform
import shutil
import subprocess
import sys

VIDEO_EXT = {".mp4", ".mov", ".m4v", ".mkv", ".avi", ".mts", ".lrv"}


def need(tool):
    path = shutil.which(tool)
    if not path:
        sys.exit(f"ERROR: '{tool}' not found in PATH. Run the fpv-setup skill (check_env.py).")
    return path


def run(cmd, **kw):
    return subprocess.run(cmd, check=True, **kw)


def probe(path):
    out = subprocess.run(
        [need("ffprobe"), "-v", "error", "-print_format", "json", "-show_format", "-show_streams", path],
        check=True, capture_output=True, text=True,
    ).stdout
    data = json.loads(out)
    v = next((s for s in data.get("streams", []) if s.get("codec_type") == "video"), None)
    if v is None:
        return None
    a = any(s.get("codec_type") == "audio" for s in data.get("streams", []))
    num, den = (v.get("avg_frame_rate") or v.get("r_frame_rate") or "30/1").split("/")
    fps = float(num) / float(den) if float(den) else 30.0
    dur = float(v.get("duration") or data.get("format", {}).get("duration") or 0)
    w, h = int(v["width"]), int(v["height"])
    rot = 0
    for sd in v.get("side_data_list", []) or []:
        if "rotation" in sd:
            rot = int(sd["rotation"])
    if abs(rot) in (90, 270):
        w, h = h, w
    tags = data.get("format", {}).get("tags", {})
    return {
        "duration": round(dur, 3), "fps": round(fps, 3), "width": w, "height": h,
        "codec": v.get("codec_name"), "pix_fmt": v.get("pix_fmt"), "has_audio": a,
        "bit_rate": int(data.get("format", {}).get("bit_rate") or 0),
        "creation_time": tags.get("creation_time"),
        "color_transfer": v.get("color_transfer"),
    }


def list_videos(folder):
    out = []
    for root, dirs, files in os.walk(folder):
        dirs[:] = [d for d in dirs if not d.startswith("_fpv") and not d.startswith(".")]
        for f in sorted(files):
            if os.path.splitext(f)[1].lower() in VIDEO_EXT and not f.startswith("._"):
                out.append(os.path.join(root, f))
    return sorted(out)


def _encoder_works(args):
    cmd = [need("ffmpeg"), "-v", "error", "-f", "lavfi", "-i", "testsrc2=size=1280x720:rate=30",
           "-t", "0.5", *args, "-f", "null", "-"]
    try:
        subprocess.run(cmd, check=True, capture_output=True, timeout=60)
        return True
    except Exception:
        return False


ENCODERS = {
    # name: (args, needs test)
    "hevc_nvenc": ["-c:v", "hevc_nvenc", "-preset", "p6", "-tune", "hq", "-rc", "vbr", "-cq", "20",
                   "-b:v", "0", "-tag:v", "hvc1"],
    "h264_nvenc": ["-c:v", "h264_nvenc", "-preset", "p6", "-tune", "hq", "-rc", "vbr", "-cq", "19",
                   "-b:v", "0"],
    "hevc_videotoolbox": ["-c:v", "hevc_videotoolbox", "-q:v", "65", "-tag:v", "hvc1"],
    "h264_videotoolbox": ["-c:v", "h264_videotoolbox", "-q:v", "65"],
    "libx264": ["-c:v", "libx264", "-preset", "medium", "-crf", "18"],
}


def pick_encoder(prefer=None):
    """Return (name, args). NVENC on the RTX PC, VideoToolbox on Mac, libx264 as last resort."""
    order = [prefer] if prefer else []
    order += ["h264_nvenc", "hevc_nvenc"] if platform.system() != "Darwin" else ["h264_videotoolbox"]
    order.append("libx264")
    for name in order:
        if name and name in ENCODERS and _encoder_works(ENCODERS[name]):
            return name, ENCODERS[name]
    sys.exit("ERROR: no working H.264 encoder in ffmpeg.")


def hwaccel_args():
    """Decode on the GPU when we can. 'auto' falls back to CPU by itself."""
    return ["-hwaccel", "auto"]


FONT_CANDIDATES = [
    r"C:\Windows\Fonts\arialbd.ttf", r"C:\Windows\Fonts\segoeuib.ttf", r"C:\Windows\Fonts\arial.ttf",
    "/System/Library/Fonts/Supplemental/Arial Bold.ttf", "/System/Library/Fonts/Helvetica.ttc",
    "/Library/Fonts/Arial Bold.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
]


def load_font(size):
    from PIL import ImageFont
    for p in FONT_CANDIDATES:
        if os.path.exists(p):
            try:
                return ImageFont.truetype(p, size)
            except OSError:
                pass
    try:
        return ImageFont.load_default(size=size)
    except TypeError:
        return ImageFont.load_default()


def fmt_t(sec):
    sec = max(0.0, float(sec))
    m, s = divmod(sec, 60)
    return f"{int(m)}:{s:04.1f}"
