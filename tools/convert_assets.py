#!/usr/bin/env python3
"""
Hill Climb Racing - Asset Converter & Preprocessor
Extracts assets from original APK or directory, converts textures into PSP-native POT
swizzled .tex format (RGBA8888 and RGBA5551), downscales oversized textures (>512),
and copies audio, fonts, and shaders to the canonical assets directory.
"""

import os
import sys
import struct
import zipfile
import shutil
import argparse
import io
import subprocess
import wave
import tempfile
import plistlib
import re
from PIL import Image

PSP_TEX_MAGIC = b'PSPT'
FORMAT_RGBA5650 = 0
FORMAT_RGBA5551 = 1
FORMAT_RGBA4444 = 2
FORMAT_RGBA8888 = 3

def parse_plist_rect(val):
    if not val:
        return []
    nums = [int(float(n)) for n in re.findall(r"[-+]?\d*\.?\d+", str(val))]
    return nums

def extract_frame_from_atlas(atlas_png_path, plist_path, target_frame_name, out_png_path):
    if not (os.path.isfile(atlas_png_path) and os.path.isfile(plist_path)):
        return False
    try:
        with open(plist_path, "rb") as f:
            pl = plistlib.load(f)
    except Exception as e:
        print(f"Warning: Failed to parse plist {plist_path}: {e}")
        return False

    frames = pl.get("frames", {})
    if not frames:
        return False

    chosen_frame_key = None
    if target_frame_name in frames:
        chosen_frame_key = target_frame_name
    else:
        for k in frames.keys():
            if target_frame_name.lower() in k.lower():
                chosen_frame_key = k
                break
    if not chosen_frame_key:
        return False

    finfo = frames[chosen_frame_key]
    frame_str = finfo.get("frame") or finfo.get("textureRect")
    rotated = finfo.get("rotated", False) or finfo.get("textureRotated", False)
    source_size_str = finfo.get("sourceSize") or finfo.get("spriteSourceSize")
    source_color_rect_str = finfo.get("sourceColorRect") or finfo.get("spriteColorRect")
    offset_str = finfo.get("offset") or finfo.get("spriteOffset")

    if not frame_str:
        return False

    f_nums = parse_plist_rect(frame_str)
    if len(f_nums) < 4:
        return False
    fx, fy, fw, fh = f_nums[0], f_nums[1], f_nums[2], f_nums[3]

    try:
        atlas_img = Image.open(atlas_png_path).convert("RGBA")
    except Exception as e:
        print(f"Warning: Failed to open atlas image {atlas_png_path}: {e}")
        return False

    if rotated:
        crop_box = (fx, fy, fx + fh, fy + fw)
    else:
        crop_box = (fx, fy, fx + fw, fy + fh)

    cropped = atlas_img.crop(crop_box)
    if rotated:
        cropped = cropped.transpose(Image.ROTATE_90)

    final_img = cropped
    if source_size_str:
        ss_nums = parse_plist_rect(source_size_str)
        if len(ss_nums) >= 2:
            sw, sh = ss_nums[0], ss_nums[1]
            if sw > 0 and sh > 0:
                final_img = Image.new("RGBA", (sw, sh), (0, 0, 0, 0))
                paste_x, paste_y = 0, 0
                if source_color_rect_str:
                    cr_nums = parse_plist_rect(source_color_rect_str)
                    if len(cr_nums) >= 4:
                        paste_x, paste_y = cr_nums[0], cr_nums[1]
                elif offset_str:
                    off_nums = parse_plist_rect(offset_str)
                    if len(off_nums) >= 2:
                        ox, oy = off_nums[0], off_nums[1]
                        paste_x = (sw - fw) // 2 + ox
                        paste_y = (sh - fh) // 2 - oy
                final_img.paste(cropped, (paste_x, paste_y), cropped)

    os.makedirs(os.path.dirname(out_png_path), exist_ok=True)
    final_img.save(out_png_path, "PNG")
    print(f"[ATLAS] Successfully extracted '{chosen_frame_key}' to {out_png_path} ({final_img.size[0]}x{final_img.size[1]})")
    return True

def extract_sleigh_sprite_from_atlas(atlas_png_path, plist_path, out_png_path):
    if not (os.path.isfile(atlas_png_path) and os.path.isfile(plist_path)):
        return False
    try:
        with open(plist_path, "rb") as f:
            pl = plistlib.load(f)
    except Exception as e:
        print(f"Warning: Failed to parse plist {plist_path}: {e}")
        return False

    frames = pl.get("frames", {})
    if not frames:
        return False

    all_keys = list(frames.keys())
    print(f"[ATLAS] Sleigh candidate frames in {plist_path}: {all_keys}")

    # Prioritize body/chassis/sleigh without runner/ski/reindeer/circle
    def sleigh_score(k):
        kl = k.lower()
        if "reindeer" in kl or "circle" in kl or "runner" in kl or "ski" in kl or "leg" in kl:
            return -100
        score = 0
        if "sleigh" in kl:
            score += 50
        if "small" in kl or "body" in kl or "chassis" in kl or "hull" in kl:
            score += 30
        return score

    sorted_candidates = sorted(all_keys, key=sleigh_score, reverse=True)
    chosen_frame_key = sorted_candidates[0] if sorted_candidates and sleigh_score(sorted_candidates[0]) > -50 else None
    if not chosen_frame_key:
        chosen_frame_key = next(iter(frames.keys()))

    print(f"[ATLAS] Selected frame for sleigh: '{chosen_frame_key}'")

    finfo = frames[chosen_frame_key]
    frame_str = finfo.get("frame") or finfo.get("textureRect")
    rotated = finfo.get("rotated", False) or finfo.get("textureRotated", False)
    source_size_str = finfo.get("sourceSize") or finfo.get("spriteSourceSize")
    source_color_rect_str = finfo.get("sourceColorRect") or finfo.get("spriteColorRect")
    offset_str = finfo.get("offset") or finfo.get("spriteOffset")

    if not frame_str:
        return False

    f_nums = parse_plist_rect(frame_str)
    if len(f_nums) < 4:
        return False
    fx, fy, fw, fh = f_nums[0], f_nums[1], f_nums[2], f_nums[3]

    try:
        atlas_img = Image.open(atlas_png_path).convert("RGBA")
    except Exception as e:
        print(f"Warning: Failed to open atlas image {atlas_png_path}: {e}")
        return False

    if rotated:
        crop_box = (fx, fy, fx + fh, fy + fw)
    else:
        crop_box = (fx, fy, fx + fw, fy + fh)

    cropped = atlas_img.crop(crop_box)
    if rotated:
        cropped = cropped.transpose(Image.ROTATE_90)

    final_img = cropped
    if source_size_str:
        ss_nums = parse_plist_rect(source_size_str)
        if len(ss_nums) >= 2:
            sw, sh = ss_nums[0], ss_nums[1]
            if sw > 0 and sh > 0:
                final_img = Image.new("RGBA", (sw, sh), (0, 0, 0, 0))
                paste_x, paste_y = 0, 0
                if source_color_rect_str:
                    cr_nums = parse_plist_rect(source_color_rect_str)
                    if len(cr_nums) >= 4:
                        paste_x, paste_y = cr_nums[0], cr_nums[1]
                elif offset_str:
                    off_nums = parse_plist_rect(offset_str)
                    if len(off_nums) >= 2:
                        ox, oy = off_nums[0], off_nums[1]
                        paste_x = (sw - fw) // 2 + ox
                        paste_y = (sh - fh) // 2 - oy
                final_img.paste(cropped, (paste_x, paste_y), cropped)

    os.makedirs(os.path.dirname(out_png_path), exist_ok=True)
    final_img.save(out_png_path, "PNG")
    print(f"[ATLAS] Successfully extracted '{chosen_frame_key}' to {out_png_path} ({final_img.size[0]}x{final_img.size[1]})")
    return True

def convert_audio_to_wav(data_or_path, dst_wav_path, target_rate=22050):
    """Converts input audio (bytes or file) to 16-bit PCM mono WAV at target_rate."""
    os.makedirs(os.path.dirname(dst_wav_path), exist_ok=True)
    temp_input = None
    if isinstance(data_or_path, (bytes, bytearray)):
        with tempfile.NamedTemporaryFile(suffix=".ogg", delete=False) as tf:
            tf.write(data_or_path)
            temp_input = tf.name
        src_path = temp_input
    else:
        src_path = data_or_path

    success = False
    temp_wav = dst_wav_path + ".tmp.wav"
    try:
        # 1. Try ffmpeg if available
        cmd = ["ffmpeg", "-y", "-i", src_path, "-ar", str(target_rate), "-ac", "1", "-c:a", "pcm_s16le", dst_wav_path]
        res = subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if res.returncode == 0 and os.path.exists(dst_wav_path) and os.path.getsize(dst_wav_path) > 44:
            success = True
    except Exception:
        pass

    if not success:
        try:
            # 2. Try oggdec if available
            cmd = ["oggdec", "-o", temp_wav, src_path]
            res = subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            if res.returncode == 0 and os.path.exists(temp_wav):
                with wave.open(temp_wav, "rb") as r:
                    nchannels = r.getnchannels()
                    sampwidth = r.getsampwidth()
                    framerate = r.getframerate()
                    nframes = r.getnframes()
                    raw = r.readframes(nframes)
                
                # Convert to mono 16-bit
                samples = []
                fmt = "<h" if sampwidth == 2 else "<b"
                step = sampwidth * nchannels
                for i in range(0, len(raw), step):
                    ch_sum = 0
                    for ch in range(nchannels):
                        val = struct.unpack_from(fmt, raw, i + ch * sampwidth)[0]
                        ch_sum += val
                    samples.append(int(ch_sum / nchannels))
                
                # Resample to target_rate if needed
                if framerate != target_rate and len(samples) > 1:
                    ratio = float(target_rate) / float(framerate)
                    new_len = int(len(samples) * ratio)
                    resampled = []
                    for ni in range(new_len):
                        src_idx = ni / ratio
                        i0 = int(src_idx)
                        i1 = min(i0 + 1, len(samples) - 1)
                        frac = src_idx - i0
                        s = int(samples[i0] * (1.0 - frac) + samples[i1] * frac)
                        resampled.append(s)
                    samples = resampled
                
                with wave.open(dst_wav_path, "wb") as w:
                    w.setnchannels(1)
                    w.setsampwidth(2)
                    w.setframerate(target_rate)
                    out_bytes = struct.pack(f"<{len(samples)}h", *samples)
                    w.writeframes(out_bytes)
                success = True
        except Exception:
            pass
        finally:
            if os.path.exists(temp_wav):
                try: os.remove(temp_wav)
                except Exception: pass

    if temp_input and os.path.exists(temp_input):
        try: os.remove(temp_input)
        except Exception: pass

    if not success:
        print(f"  [WARNING] Could not decode/convert {os.path.basename(src_path)} to 22050Hz WAV (no ffmpeg/oggdec).")
    return success

def next_pot(x):
    p = 1
    while p < x:
        p <<= 1
    return p

def swizzle_image(data_bytes, width, height, bytes_per_pixel=4):
    """Swizzles an image for PSP hardware GE (16 bytes by 8 lines blocks)"""
    out = bytearray(len(data_bytes))
    block_width = 16 // bytes_per_pixel  # in pixels (4 for 8888, 8 for 5551)
    block_height = 8                     # in pixels
    
    num_blocks_x = width // block_width
    num_blocks_y = height // block_height
    
    dst_offset = 0
    for by in range(num_blocks_y):
        for bx in range(num_blocks_x):
            for y in range(block_height):
                src_x = bx * block_width
                src_y = by * block_height + y
                src_offset = (src_y * width + src_x) * bytes_per_pixel
                chunk = data_bytes[src_offset:src_offset + 16]
                out[dst_offset:dst_offset + 16] = chunk
                dst_offset += 16
    return bytes(out)

def extract_upgrade_icon_silhouette(img, out_size=128):
    """Extracts the crisp dark silhouette from an HCR MainMenuUpgrade*.png card (white card +
    translucent bottom strip) into a clean white/silver RGBA silhouette centered on a transparent canvas."""
    img = img.convert("RGBA")
    w, h = img.size
    px = img.load()

    # Locate the opaque white card body rows, excluding the translucent bottom shadow/label strip
    solid_rows = [y for y in range(h) if px[w // 2, y][3] >= 200 and px[min(10, w - 1), y][3] >= 200]
    if not solid_rows:
        return img
    card_top = min(solid_rows) + 2
    card_bot = max(solid_rows) - 2

    out_raw = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    opx = out_raw.load()
    min_x, max_x, min_y, max_y = w, -1, h, -1

    # Convert dark/gray ink on white card -> crisp white/silver alpha silhouette
    for y in range(card_top, card_bot + 1):
        for x in range(2, w - 2):
            r, g, b, a = px[x, y]
            if a < 180:
                continue
            lum = 0.299 * r + 0.587 * g + 0.114 * b
            if lum >= 224.0:
                continue
            # Smooth ramp: lum<=120 -> full opacity bright white; lum 120..224 -> crisp AA silver
            alpha = (224.0 - lum) / (224.0 - 125.0)
            if alpha > 1.0:
                alpha = 1.0
            elif alpha < 0.0:
                alpha = 0.0
            ai = int(round(alpha * 255.0))
            if ai < 12:
                continue
            # Preserve subtle two-tone depth (e.g. TireSize rear gray wheel vs front black wheel)
            shade = 248 if lum < 120.0 else int(round(205.0 + 43.0 * alpha))
            opx[x, y] = (shade, shade, min(255, shade + 4), ai)
            if ai >= 64:
                if x < min_x: min_x = x
                if x > max_x: max_x = x
                if y < min_y: min_y = y
                if y > max_y: max_y = y

    if max_x < min_x or max_y < min_y:
        return out_raw

    cropped = out_raw.crop((min_x, min_y, max_x + 1, max_y + 1))
    cw, ch = cropped.size
    target_inner = int(round(out_size * 0.84))
    scale = float(target_inner) / float(max(cw, ch))
    nw = max(1, int(round(cw * scale)))
    nh = max(1, int(round(ch * scale)))
    resample = getattr(Image, "Resampling", Image).LANCZOS if hasattr(Image, "Resampling") else Image.ANTIALIAS
    resized = cropped.resize((nw, nh), resample)

    canvas = Image.new("RGBA", (out_size, out_size), (0, 0, 0, 0))
    canvas.paste(resized, ((out_size - nw) // 2, (out_size - nh) // 2), resized)
    return canvas


def generate_garage_ui_assets(out_dir="assets"):
    """Generates crisp 4x-supersampled (LANCZOS) PSP-POT RGBA8888 UI textures for the garage:
    - ui-icon-circle.png/.tex  (64x64): smooth recessed dark graphite circular pedestal with metallic rim
    - ui-psp-icons.png/.tex   (256x32): 5 slots (32x32 each): Cross, Circle, D-Pad, L, R
    - ui-round-fill.png/.tex   (32x32): smooth white rounded-rect 9-slice fill (r=6px)
    - ui-round-border.png/.tex (32x32): smooth white rounded-rect 9-slice outline (r=6px, 1.5px stroke)
    """
    from PIL import ImageDraw, ImageFont
    os.makedirs(out_dir, exist_ok=True)
    resample = getattr(Image, "Resampling", Image).LANCZOS if hasattr(Image, "Resampling") else Image.ANTIALIAS

    def _load_bold_font(px_size):
        candidates = [
            "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
            "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
            "/usr/share/fonts/truetype/freefont/FreeSansBold.ttf",
        ]
        for c in candidates:
            if os.path.isfile(c):
                return ImageFont.truetype(c, px_size)
        return ImageFont.load_default()

    # 1. ui-icon-circle (256x256 -> 64x64 LANCZOS)
    S = 256
    circ = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    px = circ.load()
    cx, cy = (S - 1) * 0.5, (S - 1) * 0.5
    outer_r = 118.0
    rim_in_r = 109.0
    inner_r = 105.0
    for y in range(S):
        dy = y - cy
        for x in range(S):
            dx = x - cx
            d = (dx * dx + dy * dy) ** 0.5
            if d > outer_r + 1.5:
                continue
            # Smooth AA outer alpha
            alpha = max(0.0, min(1.0, (outer_r + 0.75 - d) / 1.5))
            if alpha <= 0.0:
                continue
            ny = dy / outer_r  # -1 top, +1 bottom
            if d >= rim_in_r:
                # Metallic beveled outer rim (lighter top, darker bottom)
                lit = 0.5 - 0.5 * ny
                v = int(round(78 + 72 * lit))
                px[x, y] = (v, v + 2, min(255, v + 6), int(round(alpha * 255)))
            elif d >= inner_r:
                # Crisp dark inner bevel crease
                px[x, y] = (14, 16, 20, int(round(alpha * 255)))
            else:
                # Deep recessed graphite radial well + soft top inner shadow
                r_norm = d / inner_r
                base = 34.0 + 10.0 * (0.5 + 0.5 * ny) - 10.0 * (r_norm ** 2.2)
                # Subtle top inner AO
                if ny < -0.25 and r_norm > 0.65:
                    base -= 9.0 * ((r_norm - 0.65) / 0.35) * ((-ny - 0.25) / 0.75)
                v = max(14, min(62, int(round(base))))
                px[x, y] = (v, v + 2, v + 6, 255)
    circ64 = circ.resize((64, 64), resample)
    circ_png = os.path.join(out_dir, "ui-icon-circle.png")
    circ64.save(circ_png, "PNG")
    convert_image_to_tex(circ_png, os.path.join(out_dir, "ui-icon-circle.tex"), FORMAT_RGBA8888, swizzle=True)

    # 2. ui-psp-icons (1024x128 -> 256x32 LANCZOS, 5 slots of 32x32)
    ss = 4
    slot_ss = 32 * ss  # 128
    sheet = Image.new("RGBA", (256 * ss, slot_ss), (0, 0, 0, 0))
    d = ImageDraw.Draw(sheet)
    f_lr = _load_bold_font(62)

    def _draw_button_disc(slot_idx, rim_rgb):
        ox = slot_idx * slot_ss
        d.ellipse([ox + 10, 10, ox + 118, 118], fill=(*rim_rgb, 255))
        d.ellipse([ox + 16, 16, ox + 112, 112], fill=(24, 28, 34, 255))
        # Subtle top glossy inner arc
        d.ellipse([ox + 22, 18, ox + 106, 82], fill=(42, 48, 58, 120))
        d.ellipse([ox + 20, 20, ox + 108, 108], outline=(60, 68, 78, 90), width=2)

    # Slot 0: Cross (blue-white X dead center)
    _draw_button_disc(0, (125, 148, 178))
    ox = 0
    cx0, cy0, arm, lw = ox + 64, 64, 24, 10
    d.line([(cx0 - arm, cy0 - arm), (cx0 + arm, cy0 + arm)], fill=(120, 190, 255, 255), width=lw)
    d.line([(cx0 - arm, cy0 + arm), (cx0 + arm, cy0 - arm)], fill=(120, 190, 255, 255), width=lw)
    d.line([(cx0 - arm, cy0 - arm), (cx0 + arm, cy0 + arm)], fill=(238, 246, 255, 255), width=6)
    d.line([(cx0 - arm, cy0 + arm), (cx0 + arm, cy0 - arm)], fill=(238, 246, 255, 255), width=6)

    # Slot 1: Circle (red-white O dead center)
    _draw_button_disc(1, (175, 125, 125))
    ox = 1 * slot_ss
    d.ellipse([ox + 38, 38, ox + 90, 90], outline=(255, 110, 110, 255), width=10)
    d.ellipse([ox + 40, 40, ox + 88, 88], outline=(255, 232, 232, 255), width=5)

    # Slot 2: D-Pad (clean 3D rounded cross)
    ox = 2 * slot_ss
    d.rounded_rectangle([ox + 44, 14, ox + 84, 114], radius=12, fill=(138, 146, 158, 255))
    d.rounded_rectangle([ox + 14, 44, ox + 114, 84], radius=12, fill=(138, 146, 158, 255))
    d.rounded_rectangle([ox + 49, 19, ox + 79, 109], radius=8, fill=(44, 50, 58, 255))
    d.rounded_rectangle([ox + 19, 49, ox + 109, 79], radius=8, fill=(44, 50, 58, 255))
    # Highlight arrows
    d.polygon([(ox + 64, 24), (ox + 56, 36), (ox + 72, 36)], fill=(225, 232, 240, 255))
    d.polygon([(ox + 64, 104), (ox + 56, 92), (ox + 72, 92)], fill=(225, 232, 240, 255))
    d.polygon([(ox + 24, 64), (ox + 36, 56), (ox + 36, 72)], fill=(225, 232, 240, 255))
    d.polygon([(ox + 104, 64), (ox + 92, 56), (ox + 92, 72)], fill=(225, 232, 240, 255))
    d.ellipse([ox + 54, 54, ox + 74, 74], fill=(30, 34, 40, 255))

    # Slots 3 & 4: Rounded metallic L and R shoulder keycaps
    for s_idx, ch in ((3, "L"), (4, "R")):
        ox = s_idx * slot_ss
        d.rounded_rectangle([ox + 12, 20, ox + 116, 108], radius=22, fill=(158, 166, 178, 255))
        d.rounded_rectangle([ox + 17, 25, ox + 111, 103], radius=17, fill=(40, 46, 54, 255))
        d.rounded_rectangle([ox + 20, 27, ox + 108, 60], radius=12, fill=(68, 76, 88, 140))
        bb = d.textbbox((0, 0), ch, font=f_lr)
        tw, th = bb[2] - bb[0], bb[3] - bb[1]
        tx = ox + (slot_ss - tw) * 0.5 - bb[0]
        ty = (slot_ss - th) * 0.5 - bb[1]
        d.text((tx, ty), ch, font=f_lr, fill=(240, 244, 250, 255))

    sheet32 = sheet.resize((256, 32), resample)
    psp_png = os.path.join(out_dir, "ui-psp-icons.png")
    sheet32.save(psp_png, "PNG")
    convert_image_to_tex(psp_png, os.path.join(out_dir, "ui-psp-icons.tex"), FORMAT_RGBA8888, swizzle=True)

    # 3. 9-slice rounded rect fill & border (128x128 -> 32x32 LANCZOS, r=6px @ 1x)
    rs = 32 * ss  # 128
    r_px = 6 * ss  # 24
    rf = Image.new("RGBA", (rs, rs), (0, 0, 0, 0))
    ImageDraw.Draw(rf).rounded_rectangle([0, 0, rs - 1, rs - 1], radius=r_px, fill=(255, 255, 255, 255))
    rf32 = rf.resize((32, 32), resample)
    rf_png = os.path.join(out_dir, "ui-round-fill.png")
    rf32.save(rf_png, "PNG")
    convert_image_to_tex(rf_png, os.path.join(out_dir, "ui-round-fill.tex"), FORMAT_RGBA8888, swizzle=True)

    rb = Image.new("RGBA", (rs, rs), (0, 0, 0, 0))
    ImageDraw.Draw(rb).rounded_rectangle([2, 2, rs - 3, rs - 3], radius=r_px - 2, outline=(255, 255, 255, 255), width=6)
    rb32 = rb.resize((32, 32), resample)
    rb_png = os.path.join(out_dir, "ui-round-border.png")
    rb32.save(rb_png, "PNG")
    convert_image_to_tex(rb_png, os.path.join(out_dir, "ui-round-border.tex"), FORMAT_RGBA8888, swizzle=True)

    # 4. White silhouette copy of icon-restart.png (preserves alpha, RGB -> pure white 255,255,255)
    restart_src = os.path.join(out_dir, "icon-restart.png")
    if os.path.exists(restart_src):
        rimg = Image.open(restart_src).convert("RGBA")
        _, _, _, ralpha = rimg.split()
        white_rgb = Image.new("RGB", rimg.size, (255, 255, 255))
        rwhite = Image.merge("RGBA", (*white_rgb.split(), ralpha))
        rw_png = os.path.join(out_dir, "ui-icon-restart.png")
        rwhite.save(rw_png, "PNG")
        convert_image_to_tex(rw_png, os.path.join(out_dir, "ui-icon-restart.tex"), FORMAT_RGBA8888, swizzle=True)
    print(f"[UI] Generated ui-icon-circle, ui-psp-icons, ui-round-fill, ui-round-border, ui-icon-restart in {out_dir}")


def convert_image_to_tex(img_data_or_path, dst_path, target_format=FORMAT_RGBA8888, swizzle=True):
    """Converts a PNG image (file path or bytes) to PSP .tex format"""
    if isinstance(img_data_or_path, (bytes, bytearray)):
        img = Image.open(io.BytesIO(img_data_or_path))
    else:
        img = Image.open(img_data_or_path)

    img = img.convert('RGBA')
    orig_w, orig_h = img.size

    # Handle textures > 512: Downscale with aspect ratio preservation (NOT silent cropping)
    if orig_w > 512 or orig_h > 512:
        scale = 512.0 / max(orig_w, orig_h)
        new_w = max(1, int(round(orig_w * scale)))
        new_h = max(1, int(round(orig_h * scale)))
        resample_filter = getattr(Image, 'Resampling', Image).LANCZOS if hasattr(Image, 'Resampling') else Image.ANTIALIAS
        img = img.resize((new_w, new_h), resample_filter)
        print(f"  [RESIZE] {os.path.basename(dst_path)} downscaled from {orig_w}x{orig_h} to {new_w}x{new_h} to fit PSP 512 max")
        orig_w, orig_h = new_w, new_h

    # Ensure POT dimensions; min 16 width and 8 height for swizzle blocks
    pot_w = max(16, min(512, next_pot(orig_w)))
    pot_h = max(8, min(512, next_pot(orig_h)))

    # Create POT canvas
    pot_img = Image.new('RGBA', (pot_w, pot_h), (0, 0, 0, 0))
    base_name = os.path.basename(dst_path).lower()
    allow_tile = any(k in base_name for k in ('surface', 'sky-bg', 'mars-bg', 'progressbar'))
    if allow_tile and orig_w < pot_w and (pot_w % orig_w) == 0 and orig_h == pot_h:
        for x_off in range(0, pot_w, orig_w):
            pot_img.paste(img, (x_off, 0))
        orig_w = pot_w
    else:
        pot_img.paste(img, (0, 0))
    raw_pixels = pot_img.tobytes()

    # Zero RGB on fully transparent pixels (a == 0) to eliminate bilinear color bleed halos
    # (e.g. sky-bg-night.png has 55.3% transparent pixels containing non-zero RGB garbage)
    clean_pixels = bytearray(raw_pixels)
    for i in range(0, len(clean_pixels), 4):
        if clean_pixels[i + 3] == 0:
            clean_pixels[i] = 0
            clean_pixels[i + 1] = 0
            clean_pixels[i + 2] = 0
    raw_pixels = bytes(clean_pixels)

    if target_format == FORMAT_RGBA5551:
        bpp = 2
        # Convert 32bpp RGBA to 16bpp A1R5G5B5 (little-endian for PSP)
        short_array = bytearray(pot_w * pot_h * 2)
        idx = 0
        for i in range(0, len(raw_pixels), 4):
            r = raw_pixels[i] >> 3
            g = raw_pixels[i+1] >> 3
            b = raw_pixels[i+2] >> 3
            a = 1 if raw_pixels[i+3] > 128 else 0
            val = (a << 15) | (b << 10) | (g << 5) | r
            struct.pack_into('<H', short_array, idx, val)
            idx += 2
        pixel_bytes = bytes(short_array)
    elif target_format == FORMAT_RGBA4444:
        bpp = 2
        # Convert 32bpp RGBA to 16bpp A4B4G4R4 (little-endian for PSP GE)
        short_array = bytearray(pot_w * pot_h * 2)
        idx = 0
        for i in range(0, len(raw_pixels), 4):
            r = raw_pixels[i] >> 4
            g = raw_pixels[i+1] >> 4
            b = raw_pixels[i+2] >> 4
            a = raw_pixels[i+3] >> 4
            val = (a << 12) | (b << 8) | (g << 4) | r
            struct.pack_into('<H', short_array, idx, val)
            idx += 2
        pixel_bytes = bytes(short_array)
    else: # FORMAT_RGBA8888
        bpp = 4
        pixel_bytes = raw_pixels

    final_bytes = swizzle_image(pixel_bytes, pot_w, pot_h, bpp) if swizzle else pixel_bytes

    # Header: magic(4), orig_w(2), orig_h(2), pot_w(2), pot_h(2), fmt(2), swizzle(2) = 16 bytes
    header = struct.pack('<4sHHHHHH', PSP_TEX_MAGIC, orig_w, orig_h, pot_w, pot_h, target_format, 1 if swizzle else 0)

    os.makedirs(os.path.dirname(dst_path), exist_ok=True)
    with open(dst_path, 'wb') as f:
        f.write(header)
        f.write(final_bytes)

    return orig_w, orig_h, pot_w, pot_h, target_format, len(header) + len(final_bytes)

def get_target_format(filename, cli_format):
    if cli_format == "5551":
        return FORMAT_RGBA5551
    elif cli_format == "8888":
        return FORMAT_RGBA8888

    # auto mode:
    fname = os.path.basename(filename).lower()

    # Garage and stage preview icons, coins, and canisters use RGBA5551 to preserve PSP RAM
    if fname.startswith("car-icon-") or fname.startswith("stage-icon-") or "coin" in fname or "gas" in fname:
        return FORMAT_RGBA5551

    # Explicit glow/particle/thruster textures use RGBA4444 (checked before vehicle_keywords)
    particle_alpha_keywords = [
        "thruster", "flame", "skirtpart", "-light", "smoke"
    ]
    if any(k in fname for k in particle_alpha_keywords):
        return FORMAT_RGBA4444

    # High-detail vehicle body and wheel components in RGBA8888
    vehicle_keywords = [
        "car.png", "tire.png", "car-", "bike-", "-tire", "wheel", "tank-", "tractor",
        "driver-", "reindeer-", "hovercraft", "propeller", "passanger", "passenger"
    ]
    if any(k in fname for k in vehicle_keywords):
        return FORMAT_RGBA8888

    # Smooth-alpha / gradient textures use RGBA4444 (16bpp with 4-bit smooth alpha instead of 1-bit cutout)
    smooth_alpha_keywords = [
        "font", "lava", "slime", "cloud", "snow", "-surface", "light", "mud",
        "leaf", "mist", "water", "star", "fire", "haunted.png", "haunted-bg.png", "skeleton.png",
        "workshop-out.png", "package.png", "package_green.png"
    ]
    if any(k in fname for k in smooth_alpha_keywords) or fname.startswith("rain"):
        return FORMAT_RGBA4444

    # Crisp 8-bit alpha for Night starfield, fade gradient, moon craters, Northpole bg & sign, Vampire cape (eliminates 1-bit cutout / 4-bit banding)
    if fname in ("sky-bg-night.png", "lowres-sky-bg-night.png", "sky-bg-night-fade.png",
                 "moon-halloween.png", "moon-northpole.png", "northpole-bg.png", "sign-northpole.png",
                 "haunted-cape.png"):
        return FORMAT_RGBA8888

    # Clean monochrome silver/white garage upgrade silhouettes (smooth 8-bit alpha, no white square artifacts)
    if fname.startswith("mainmenuupgrade") and "-pressed" not in fname:
        return FORMAT_RGBA8888

    # High-detail props
    if fname in ["antenna.png", "bridgewoodblock.png"]:
        return FORMAT_RGBA8888

    # Default: 5551 for opaque terrain ground fills and simple icons
    return FORMAT_RGBA5551

def should_skip_apk_asset(rel_path):
    """Skip non-game ad SDK, webview, and metadata files from source APK/assets."""
    base = os.path.basename(rel_path).lower()
    if base.startswith("getjar") or base.startswith("rewards") or base.startswith("jquery"):
        return True
    return base in ("errormessage.html", "config.ini")


def process_assets(apk_path=None, assets_dir=None, out_dir="assets", format_mode="auto", swizzle=True, convert_audio=True, convert_music=True):
    print("==================================================")
    print("   Hill Climb Racing: Asset Preprocessing Pipeline")
    print("==================================================")
    print(f"Output directory: {out_dir}")
    print(f"Format mode:      {format_mode}")
    print(f"Swizzling:        {'Enabled (PSP GE)' if swizzle else 'Disabled (Linear)'}")
    print(f"Audio conversion: {'Enabled (16-bit PCM 22050Hz)' if convert_audio else 'Disabled'}")

    os.makedirs(out_dir, exist_ok=True)
    manifest = []
    processed_count = 0
    audio_count = 0

    if apk_path:
        print(f"Source APK:       {apk_path}")
        if not os.path.isfile(apk_path):
            raise FileNotFoundError(f"APK file not found: {apk_path}")

        with zipfile.ZipFile(apk_path, 'r') as z:
            namelist = z.namelist()
            # Filter assets
            asset_entries = [f for f in namelist if f.startswith("assets/") and not f.endswith("/")]
            if not asset_entries:
                # If no assets/ prefix, try top-level files
                asset_entries = [f for f in namelist if not f.endswith("/")]

            for entry in asset_entries:
                rel_path = entry[len("assets/"):] if entry.startswith("assets/") else entry
                if should_skip_apk_asset(rel_path):
                    continue
                dst_path = os.path.join(out_dir, rel_path)
                data = z.read(entry)

                if entry.lower().endswith(".png"):
                    tex_path = os.path.splitext(dst_path)[0] + ".tex"
                    png_path = os.path.splitext(dst_path)[0] + ".png"
                    # Also write .png for PC compatibility
                    os.makedirs(os.path.dirname(png_path), exist_ok=True)
                    with open(png_path, "wb") as pf:
                        pf.write(data)
                    fmt = get_target_format(entry, format_mode)
                    ow, oh, pw, ph, fcode, fsize = convert_image_to_tex(data, tex_path, target_format=fmt, swizzle=swizzle)
                    manifest.append({
                        "file": rel_path,
                        "tex": os.path.splitext(rel_path)[0] + ".tex",
                        "orig": f"{ow}x{oh}",
                        "pot": f"{pw}x{ph}",
                        "format": "RGBA8888" if fcode == FORMAT_RGBA8888 else ("RGBA4444" if fcode == FORMAT_RGBA4444 else "RGBA5551"),
                        "size": fsize
                    })
                    processed_count += 1
                elif entry.lower().endswith((".ogg", ".wav", ".mp3")):
                    os.makedirs(os.path.dirname(dst_path), exist_ok=True)
                    with open(dst_path, "wb") as f:
                        f.write(data)
                    if convert_audio:
                        is_music = any(m in entry.lower() for m in ["bgmusic", "music", "jinglebells"])
                        if is_music and not convert_music:
                            pass
                        else:
                            wav_path = os.path.splitext(dst_path)[0] + ".wav"
                            if convert_audio_to_wav(data, wav_path):
                                audio_count += 1
                    processed_count += 1
                else:
                    os.makedirs(os.path.dirname(dst_path), exist_ok=True)
                    with open(dst_path, "wb") as f:
                        f.write(data)
                    processed_count += 1

    elif assets_dir:
        print(f"Source Directory: {assets_dir}")
        if not os.path.isdir(assets_dir):
            raise FileNotFoundError(f"Assets directory not found: {assets_dir}")

        for root, _, files in os.walk(assets_dir):
            for f in sorted(files):
                src_path = os.path.join(root, f)
                rel_path = os.path.relpath(src_path, assets_dir)
                if should_skip_apk_asset(rel_path):
                    continue
                dst_path = os.path.join(out_dir, rel_path)

                if f.lower().endswith(".png"):
                    tex_path = os.path.splitext(dst_path)[0] + ".tex"
                    png_path = os.path.splitext(dst_path)[0] + ".png"
                    # Preserve/copy .png for PC
                    if src_path != png_path:
                        os.makedirs(os.path.dirname(png_path), exist_ok=True)
                        shutil.copy2(src_path, png_path)
                    fmt = get_target_format(f, format_mode)
                    ow, oh, pw, ph, fcode, fsize = convert_image_to_tex(src_path, tex_path, target_format=fmt, swizzle=swizzle)
                    manifest.append({
                        "file": rel_path,
                        "tex": os.path.splitext(rel_path)[0] + ".tex",
                        "orig": f"{ow}x{oh}",
                        "pot": f"{pw}x{ph}",
                        "format": "RGBA8888" if fcode == FORMAT_RGBA8888 else ("RGBA4444" if fcode == FORMAT_RGBA4444 else "RGBA5551"),
                        "size": fsize
                    })
                    processed_count += 1
                elif f.lower().endswith((".ogg", ".wav", ".mp3")):
                    if src_path != dst_path:
                        os.makedirs(os.path.dirname(dst_path), exist_ok=True)
                        shutil.copy2(src_path, dst_path)
                    if convert_audio:
                        is_music = any(m in f.lower() for m in ["bgmusic", "music", "jinglebells"])
                        if is_music and not convert_music:
                            pass
                        else:
                            wav_path = os.path.splitext(dst_path)[0] + ".wav"
                            if convert_audio_to_wav(src_path, wav_path):
                                audio_count += 1
                    processed_count += 1
                else:
                    if src_path != dst_path:
                        os.makedirs(os.path.dirname(dst_path), exist_ok=True)
                        shutil.copy2(src_path, dst_path)
                    processed_count += 1

    # T-131b: Extract sleigh chassis & reindeer team sprites from atlas/sleigh.plist if available
    sleigh_png = os.path.join(out_dir, "car-sleigh.png")
    sleigh_tex = os.path.join(out_dir, "car-sleigh.tex")
    atlas_png = os.path.join(out_dir, "atlas", "sleigh.png")
    atlas_plist = os.path.join(out_dir, "atlas", "sleigh.plist")
    if extract_sleigh_sprite_from_atlas(atlas_png, atlas_plist, sleigh_png):
        fmt = FORMAT_RGBA8888
        ow, oh, pw, ph, fcode, fsize = convert_image_to_tex(sleigh_png, sleigh_tex, target_format=fmt, swizzle=swizzle)
        manifest.append({
            "file": "car-sleigh.png",
            "tex": "car-sleigh.tex",
            "orig": f"{ow}x{oh}",
            "pot": f"{pw}x{ph}",
            "format": "RGBA8888",
            "size": fsize
        })
        processed_count += 1
    for r_frame in ["reindeer-torso.png", "reindeer-head.png", "reindeer-leg-up.png", "reindeer-leg-low.png"]:
        dst_png = os.path.join(out_dir, r_frame)
        dst_tex = os.path.splitext(dst_png)[0] + ".tex"
        if extract_frame_from_atlas(atlas_png, atlas_plist, r_frame, dst_png):
            ow, oh, pw, ph, fcode, fsize = convert_image_to_tex(dst_png, dst_tex, target_format=FORMAT_RGBA8888, swizzle=swizzle)
            manifest.append({
                "file": r_frame,
                "tex": os.path.splitext(r_frame)[0] + ".tex",
                "orig": f"{ow}x{oh}",
                "pot": f"{pw}x{ph}",
                "format": "RGBA8888",
                "size": fsize
            })
            processed_count += 1

    # Extract all required frames from vehicle & prop atlases into assets/ + .tex
    atlas_extractions = [
        ("car-hippievan", FORMAT_RGBA8888, [
            "car-hippievan-chassis.png", "car-hippievan-cockpit.png",
            "car-hippievan-frontdoor.png", "car-hippievan-frontpiece.png",
            "car-hippievan-lamp.png", "car-hippievan-leftdoor.png",
            "car-hippievan-rightdoor.png", "car-hippievan-mirror.png",
            "car-hippievan-roof.png", "car-hippievan-tire.png",
        ]),
        ("passenger-hippie", FORMAT_RGBA8888, [
            "passenger-hippie-head.png", "passenger-hippie-body.png",
            "passenger-hippie-arm.png", "passenger-hippie-hand.png",
            "passenger-hippie-leg.png", "passenger-hippie-hair.png",
        ]),
        ("screwfinger", FORMAT_RGBA8888, [
            "screwfinger-drillcover.png", "screwfinger-drillcover_bg.png",
            "screwfinger-screw-f0.png", "screwfinger-screw-f1.png",
            "screwfinger-screw-f2.png", "screwfinger-screw-f3.png",
            "screwfinger-screw-f4.png", "screwfinger-screw-f5.png",
            "screwfinger-screw-f6.png", "screwfinger-screw-f7.png",
        ]),
        ("box", FORMAT_RGBA5551, [
            "box-cardboard.png", "box-wooden.png",
        ]),
        ("factorybelt", FORMAT_RGBA5551, [
            "factoryline.png", "factoryline-end.png", "factoryline-wheel.png",
        ]),
        ("package", FORMAT_RGBA5551, [
            "package.png", "package_green.png",
        ]),
        ("haunted", FORMAT_RGBA4444, [
            "haunted-house.png", "haunted-bridge.png", "haunted-mist.png",
            "haunted-pumpkin1.png", "haunted-tree-branch0.png", "bat0.png",
        ]),
        ("skeleton", FORMAT_RGBA5551, [
            "skeleton-head.png", "skeleton-body.png",
        ]),
    ]
    for atlas_name, fmt, frames_to_extract in atlas_extractions:
        a_png = os.path.join(out_dir, "atlas", f"{atlas_name}.png")
        a_plist = os.path.join(out_dir, "atlas", f"{atlas_name}.plist")
        for frame_target in frames_to_extract:
            dst_png = os.path.join(out_dir, frame_target)
            dst_tex = os.path.splitext(dst_png)[0] + ".tex"
            if extract_frame_from_atlas(a_png, a_plist, frame_target, dst_png):
                ow, oh, pw, ph, fcode, fsize = convert_image_to_tex(dst_png, dst_tex, target_format=fmt, swizzle=swizzle)
                manifest.append({
                    "file": frame_target,
                    "tex": os.path.basename(dst_tex),
                    "orig": f"{ow}x{oh}",
                    "pot": f"{pw}x{ph}",
                    "format": "RGBA8888" if fmt == FORMAT_RGBA8888 else ("RGBA4444" if fmt == FORMAT_RGBA4444 else "RGBA5551"),
                    "size": fsize
                })
                processed_count += 1

    print(f"\nProcessing complete! Successfully processed {processed_count} files into '{out_dir}'.")
    print(f"Converted {len(manifest)} textures to PSP-native swizzled .tex format.")
    if convert_audio:
        print(f"Converted {audio_count} audio files to canonical 22050Hz 16-bit PCM WAV.")
    compile_stage_binaries(out_dir)
    return manifest

def compile_stage_binaries(out_dir="assets"):
    """Compile assets/stage_data/*.json and curated stage descriptors into MIPS-aligned .stg binaries."""
    import json
    stage_data_dir = os.path.join(out_dir, "stage_data")
    os.makedirs(stage_data_dir, exist_ok=True)

    def pack_cstr(text, length):
        b = (text or "").encode("utf-8")[: max(0, length - 1)]
        return b + b"\x00" * (length - len(b))

    def pack_parallax_from_json(json_name):
        layers = []
        jp = os.path.join(stage_data_dir, json_name)
        if not os.path.isfile(jp):
            return layers
        with open(jp, "r", encoding="utf-8") as f:
            data = json.load(f)
        for L in data.get("parallax_layers", []):
            tex_base = L.get("texture", "")
            tex_path = f"assets/{tex_base}.png" if tex_base and not tex_base.startswith("assets/") else tex_base
            if not tex_path or not os.path.isfile(os.path.join(out_dir, tex_path[7:] if tex_path.startswith("assets/") else tex_path)):
                continue
            r = int(L.get("color_r", 255)) & 0xFF
            g = int(L.get("color_g", 255)) & 0xFF
            b = int(L.get("color_b", 255)) & 0xFF
            color = 0xFF000000 | (b << 16) | (g << 8) | r
            layers.append((
                tex_path,
                float(L.get("speed_x", 0.1)),
                float(L.get("basespeed_x", 0.0)),
                float(L.get("basespeed_y", 0.0)),
                float(L.get("scale_x", 1.0)),
                float(L.get("scale_y", 1.0)),
                float(L.get("position_offset_x", 0.0)),
                float(L.get("position_offset_y", 0.0)),
                float(L.get("animationSpeed", 0.0)),
                float(L.get("animationAmp", 0.0)),
                color,
                1 if L.get("continuous_parallax", False) else 0,
                1 if L.get("hasAnimation", False) else 0,
                max(-128, min(127, int(L.get("zorder", 1))))
            ))
            if len(layers) >= 6:
                break
        return layers

    # Stage curated recipes matching extracted Stage 3 textures and Stage 4 obstacle spawners
    # Weather: 0=none, 1=snow, 2=ash, 3=mist, 4=spores, 5=leaves
    # Obstacle types: 0=box_wood, 1=box_cardboard, 2=barrel, 3=log, 4=sandbag, 5=beachball, 6=icicle, 7=belt, 8=geyser
    STAGE_SPECS = {
        "countryside": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 0, "assets/terrain-ground.png", "assets/terrain-surface.png")],
            "props": [],
            "obstacles": [],
        },
        "desert": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 0, "assets/desert-ground.png", "assets/desert-surface.png")],
            "props": [],
            "obstacles": [],
        },
        "moon": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 0, "assets/moon-ground.png", "assets/moon-surface.png")],
            "props": [],
            "obstacles": [],
        },
        "highway": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 0, "assets/highway-ground.png", "assets/highway-surface.png")],
            "props": [],
            "obstacles": [],
        },
        "cave": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 0, "assets/terrain-ground.png", "assets/terrain-cave-surface.png")],
            "props": [],
            "obstacles": [],
        },
        "mars": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 2, "assets/mars-ground.png", "assets/terrain-mars-surface.png")],
            "props": [],
            "obstacles": [],
        },
        "forest": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 5, "assets/terrain-forest-ground.png", "assets/terrain-forest-surface.png")],
            "props": [],
            "obstacles": [],
        },
        "mountain": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 0, "assets/terrain-cliffs-ground.png", "assets/terrain-cave-surface.png")],
            "props": [],
            "obstacles": [],
        },
        "mudpool": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 0, "assets/terrain-mud.png", "assets/terrain-mud-surface.png")],
            "props": [],
            "obstacles": [],
        },
        "arctic": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 1, "assets/arctic-ground.png", "assets/arctic-surface.png")],
            "props": [],
            "obstacles": [],
        },
        # Stages 10..19 (v1.30.0 parity, zero-Box2D scenic props + pooled obstacles <= 8 bodies)
        "xmas": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 1, "assets/terrain-xmas.png", "assets/terrain-xmas-surface.png")],
            "props": [],
            "obstacles": [],
        },
        "alienplanet": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 0, "assets/terrain-alien.png", "assets/terrain-alien-surface.png")],
            "props": [],
            "obstacles": [],
        },
        "arcticcave": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 0, "assets/arctic-ground.png", "assets/arctic-surface.png")],
            "props": [],
            "obstacles": [],
        },
        "volcano": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 2, "assets/terrain-volcano.png", "assets/terrain-volcano-surface.png")],
            "props": [],
            "obstacles": [],
        },
        "beach": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 0, "assets/terrain-beach.png", "assets/terrain-beach-surface.png")],
            "props": [],
            "obstacles": [],
        },
        "rollercoaster": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 0, "assets/terrain-rollercoaster.png", "assets/terrain-rollercoaster-surface.png")],
            "props": [],
            "obstacles": [],
        },
        "night": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 0, "assets/terrain-night.png", "assets/terrain-night-surface.png")],
            "props": [],
            "obstacles": [],
        },
        "rooftops": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 0, "assets/highway-ground.png", "assets/highway-surface.png")],
            "props": [],
            "obstacles": [],
        },
        "haunted": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 3, "assets/terrain-haunted.png", "assets/terrain-haunted-surface.png")],
            "props": [],
            "obstacles": [],
        },
        "northpole": {
            "bg_json": None,
            "zones": [(0.0, 500.0, 500.0, 0, 1, "assets/terrain-northpole.png", "assets/terrain-xmas-surface.png")],
            "props": [],
            "obstacles": [],
        },
    }

    compiled = 0
    for st_name, spec in STAGE_SPECS.items():
        p_layers = pack_parallax_from_json(spec["bg_json"]) if spec["bg_json"] else []
        zones = spec["zones"]
        props = spec["props"]
        obstacles = spec["obstacles"]

        out_stg = os.path.join(stage_data_dir, f"{st_name}.stg")
        with open(out_stg, "wb") as f:
            # StgHeader: magic(I), version(H), parallaxCount(H), zoneCount(H), propCount(H), obstacleCount(H), flags(H)
            f.write(struct.pack("<IHHHHHH", 0x53524348, 1, len(p_layers), len(zones), len(props), len(obstacles), 0))
            for L in p_layers:
                # 44s + 9f + I + 4B = 88 bytes (signed b for zorder)
                f.write(struct.pack("<44sfffffffffIBBbB",
                                    pack_cstr(L[0], 44), L[1], L[2], L[3], L[4], L[5],
                                    L[6], L[7], L[8], L[9], L[10], L[11], L[12], L[13], 0))
            for Z in zones:
                # 3f + 4B + 48s + 48s = 112 bytes
                f.write(struct.pack("<fffBBBB48s48s",
                                    Z[0], Z[1], Z[2], Z[3], Z[4], 0, 0,
                                    pack_cstr(Z[5], 48), pack_cstr(Z[6], 48)))
            for P in props:
                # 5f + 4B + 48s = 72 bytes
                f.write(struct.pack("<fffffBBBB48s",
                                    P[0], P[1], P[2], P[3], P[4], P[5], 0, 0, 0,
                                    pack_cstr(P[6], 48)))
            for O in obstacles:
                # 5f + 4B = 24 bytes
                f.write(struct.pack("<fffffBBBB",
                                    O[0], O[1], O[2], O[3], O[4], O[5], O[6], 0, 0))
        compiled += 1
    print(f"[STAGE_COMPILER] Compiled {compiled} binary .stg stage packages in '{stage_data_dir}'.")
    return compiled

def audit_assets(out_dir="assets", allow_missing=False, stages_cfg="config/stages.cfg", vehicles_cfg="config/vehicles.cfg"):
    import configparser
    print("\n==================================================")
    print("   Hill Climb Racing: Canonical Asset Audit")
    print("==================================================")

    if not (os.path.isfile(stages_cfg) and os.path.isfile(vehicles_cfg)):
        print(f"Warning: Configuration files not found ({stages_cfg}, {vehicles_cfg}). Skipping audit.")
        return True

    cp_stages = configparser.ConfigParser()
    cp_stages.read(stages_cfg, encoding="utf-8")
    cp_vehicles = configparser.ConfigParser()
    cp_vehicles.read(vehicles_cfg, encoding="utf-8")

    stages = cp_stages.sections()
    vehicles = cp_vehicles.sections()

    missing_files = []
    
    stage_png_ok = 0
    stage_tex_ok = 0
    stage_icon_png_ok = 0
    stage_icon_tex_ok = 0
    music_ok = 0

    STAGE_ICON_ALIAS = {
        "mountain": "cliffs",
        "mudpool": "mud",
        "arcticcave": "arctic-cave",
    }

    print(f"[AUDIT] Auditing {len(stages)} Stages...")
    for s in stages:
        icon_id = STAGE_ICON_ALIAS.get(s, s)
        icon_png = os.path.join(out_dir, f"stage-icon-{icon_id}.png")
        icon_tex = os.path.join(out_dir, f"stage-icon-{icon_id}.tex")
        if os.path.isfile(icon_png):
            stage_icon_png_ok += 1
        else:
            missing_files.append(f"Stage [{s}] icon PNG missing: {icon_png}")
        if os.path.isfile(icon_tex):
            stage_icon_tex_ok += 1
        else:
            missing_files.append(f"Stage [{s}] icon TEX missing: {icon_tex}")

        for key in ["ground_texture", "surface_texture"]:
            tex_val = cp_stages.get(s, key, fallback="")
            if not tex_val:
                missing_files.append(f"Stage [{s}] missing key '{key}' in config")
                continue
            rel = tex_val[len("assets/"):] if tex_val.startswith("assets/") else tex_val
            png_path = os.path.join(out_dir, rel)
            tex_path = os.path.splitext(png_path)[0] + ".tex"
            
            if os.path.isfile(png_path):
                stage_png_ok += 1
                try:
                    w, h = Image.open(png_path).size
                    if (w & (w - 1)) != 0 or (h & (h - 1)) != 0:
                        missing_files.append(f"Stage [{s}] {key} non-POT size {w}x{h}: {png_path}")
                except Exception:
                    pass
            else:
                missing_files.append(f"Stage [{s}] PNG missing: {png_path}")

            if os.path.isfile(tex_path):
                stage_tex_ok += 1
            else:
                missing_files.append(f"Stage [{s}] TEX missing: {tex_path}")

        for opt_key in ["sky_texture", "bg_far_texture", "bg_mid_texture", "celestial_texture"]:
            tex_val = cp_stages.get(s, opt_key, fallback="")
            if tex_val:
                rel = tex_val[len("assets/"):] if tex_val.startswith("assets/") else tex_val
                png_path = os.path.join(out_dir, rel)
                tex_path = os.path.splitext(png_path)[0] + ".tex"
                if not os.path.isfile(png_path):
                    missing_files.append(f"Stage [{s}] {opt_key} PNG missing: {png_path}")
                if not os.path.isfile(tex_path):
                    missing_files.append(f"Stage [{s}] {opt_key} TEX missing: {tex_path}")

        music_val = cp_stages.get(s, "music", fallback="")
        if music_val:
            rel_m = music_val[len("assets/"):] if music_val.startswith("assets/") else music_val
            m_path = os.path.join(out_dir, rel_m)
            m_wav = os.path.splitext(m_path)[0] + ".wav"
            m_ogg = os.path.splitext(m_path)[0] + ".ogg"
            if os.path.isfile(m_path) or os.path.isfile(m_wav) or os.path.isfile(m_ogg):
                music_ok += 1
            else:
                missing_files.append(f"Stage [{s}] Music missing: {m_path} (.wav/.ogg)")
        else:
            missing_files.append(f"Stage [{s}] missing 'music' in config")

        stg_path = os.path.join(out_dir, "stage_data", f"{s}.stg")
        if not os.path.isfile(stg_path):
            missing_files.append(f"Stage [{s}] compiled .stg missing: {stg_path}")
        else:
            try:
                with open(stg_path, "rb") as sf:
                    hdr = sf.read(16)
                    magic, ver, pc, zc, prc, oc, flags = struct.unpack("<IHHHHHH", hdr)
                    if magic != 0x53524348 or ver != 1:
                        missing_files.append(f"Stage [{s}] .stg invalid header")
                    else:
                        sf.seek(16 + pc * 88)
                        for _ in range(zc):
                            zraw = sf.read(112)
                            _, _, _, _, _, _, _, graw, sraw = struct.unpack("<fffBBBB48s48s", zraw)
                            for tp in (graw.split(b"\x00", 1)[0].decode("utf-8", "ignore"),
                                       sraw.split(b"\x00", 1)[0].decode("utf-8", "ignore")):
                                if tp:
                                    relp = tp[len("assets/"):] if tp.startswith("assets/") else tp
                                    if not os.path.isfile(os.path.join(out_dir, relp)):
                                        missing_files.append(f"Stage [{s}] .stg zone PNG missing: {tp}")
                        for _ in range(prc):
                            praw = sf.read(72)
                            _, _, _, _, _, _, _, _, _, traw = struct.unpack("<fffffBBBB48s", praw)
                            tp = traw.split(b"\x00", 1)[0].decode("utf-8", "ignore")
                            if tp:
                                relp = tp[len("assets/"):] if tp.startswith("assets/") else tp
                                if not os.path.isfile(os.path.join(out_dir, relp)):
                                    missing_files.append(f"Stage [{s}] .stg prop PNG missing: {tp}")
            except Exception as exc:
                missing_files.append(f"Stage [{s}] .stg parse error: {exc}")

    for extra_asset in ["fuel-icon-battery.png", "driver-head.png", "driver-body.png", "factoryline-end.png"]:
        ep = os.path.join(out_dir, extra_asset)
        et = os.path.splitext(ep)[0] + ".tex"
        if not os.path.isfile(ep):
            missing_files.append(f"Core sprite PNG missing: {ep}")
        if not os.path.isfile(et):
            missing_files.append(f"Core sprite TEX missing: {et}")

    for sfx_name in ["crash01", "crash02", "splash", "purchase", "engine-overheat", "police-siren", "beep"]:
        sp_wav = os.path.join(out_dir, "audio", f"{sfx_name}.wav")
        sp_ogg = os.path.join(out_dir, "audio", f"{sfx_name}.ogg")
        if not (os.path.isfile(sp_wav) or os.path.isfile(sp_ogg)):
            missing_files.append(f"Core SFX audio missing: {sp_wav} (.ogg)")

    veh_png_ok = 0
    veh_tex_ok = 0
    print(f"[AUDIT] Auditing {len(vehicles)} Vehicles...")
    for v in vehicles:
        for key in ["body_texture", "wheel_texture", "preview_texture"]:
            tex_val = cp_vehicles.get(v, key, fallback="")
            if not tex_val:
                missing_files.append(f"Vehicle [{v}] missing key '{key}' in config")
                continue
            rel = tex_val[len("assets/"):] if tex_val.startswith("assets/") else tex_val
            png_path = os.path.join(out_dir, rel)
            tex_path = os.path.splitext(png_path)[0] + ".tex"

            if os.path.isfile(png_path):
                veh_png_ok += 1
            else:
                missing_files.append(f"Vehicle [{v}] PNG missing: {png_path}")

            if os.path.isfile(tex_path):
                veh_tex_ok += 1
            else:
                missing_files.append(f"Vehicle [{v}] TEX missing: {tex_path}")

    print("\n--------------------------------------------------")
    print(f"Stage Textures:   PNG {stage_png_ok}/{len(stages)*2} | TEX {stage_tex_ok}/{len(stages)*2}")
    print(f"Stage Icons:      PNG {stage_icon_png_ok}/{len(stages)} | TEX {stage_icon_tex_ok}/{len(stages)}")
    print(f"Vehicle Textures: PNG {veh_png_ok}/{len(vehicles)*3} | TEX {veh_tex_ok}/{len(vehicles)*3}")
    print(f"Stage Music:      AUDIO {music_ok}/{len(stages)}")
    print("--------------------------------------------------")

    if missing_files:
        print(f"[AUDIT FAILED] Found {len(missing_files)} missing asset entries:")
        for m in missing_files[:20]:
            print(f"  - {m}")
        if len(missing_files) > 20:
            print(f"  ... and {len(missing_files) - 20} more.")
        if not allow_missing:
            print("[AUDIT] Exiting with status 1 (use --allow-missing to ignore).")
            sys.exit(1)
        else:
            print("[AUDIT] Continuing because --allow-missing was passed.")
            return False
    else:
        print(f"[AUDIT PASSED] 100% Asset Parity Verified: {len(stages)} Stages, {len(vehicles)} Vehicles, {len(stages)} Music tracks.")
        return True

def main():
    parser = argparse.ArgumentParser(description="Hill Climb Racing - Asset Converter & Preprocessor")
    input_group = parser.add_mutually_exclusive_group(required=False)
    input_group.add_argument("--apk", type=str, help="Path to original Hill Climb Racing APK (e.g. hcr_1.30.0.apk)")
    input_group.add_argument("--assets", type=str, help="Path to raw/source assets directory")
    parser.add_argument("--out", type=str, default="assets", help="Output directory for canonical assets (default: assets)")
    parser.add_argument("--format", choices=["5551", "8888", "auto"], default="auto", help="Texture format (default: auto)")
    parser.add_argument("--no-swizzle", action="store_true", help="Disable PSP GE hardware texture swizzling")
    parser.add_argument("--no-audio", action="store_true", help="Disable audio conversion to 22050Hz WAV")
    parser.add_argument("--no-music", action="store_true", help="Disable background music tracks conversion")
    parser.add_argument("--allow-missing", action="store_true", help="Do not exit with error code if asset audit finds missing files")

    args = parser.parse_args()

    apk_path = args.apk
    assets_dir = args.assets

    # If neither argument provided, check default workspace locations
    if not apk_path and not assets_dir:
        default_apk = os.path.join("original_apk", "hcr_1.30.0.apk")
        default_assets = os.path.join("original_apk", "assets")
        if os.path.isfile(default_apk):
            apk_path = default_apk
        elif os.path.isdir(default_assets):
            assets_dir = default_assets
        elif os.path.isdir("assets"):
            assets_dir = "assets"
        else:
            parser.error("No input provided and default APK/assets not found. Use --apk PATH or --assets DIR.")

    process_assets(
        apk_path=apk_path,
        assets_dir=assets_dir,
        out_dir=args.out,
        format_mode=args.format,
        swizzle=not args.no_swizzle,
        convert_audio=not args.no_audio,
        convert_music=not args.no_music
    )

    audit_assets(
        out_dir=args.out,
        allow_missing=args.allow_missing
    )

if __name__ == '__main__':
    main()
