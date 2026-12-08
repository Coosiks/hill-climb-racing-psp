#!/usr/bin/env python3
"""Generate PSP XMB ICON0.PNG (144x80) and PIC1.PNG (480x272) from local assets."""

import argparse
import io
import math
import os
import sys
from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageOps


def make_drop_shadow(rgba_img, offset=(2, 3), blur=3, opacity=170):
    alpha = rgba_img.split()[3]
    shadow = Image.new("RGBA", rgba_img.size, (0, 0, 0, 0))
    black = Image.new("RGBA", rgba_img.size, (0, 0, 0, opacity))
    shadow.paste(black, (0, 0), mask=alpha)
    pad = blur * 2 + max(abs(offset[0]), abs(offset[1]))
    canvas = Image.new(
        "RGBA",
        (rgba_img.width + pad * 2, rgba_img.height + pad * 2),
        (0, 0, 0, 0),
    )
    canvas.paste(shadow, (pad + offset[0], pad + offset[1]))
    canvas = canvas.filter(ImageFilter.GaussianBlur(blur))
    canvas.paste(rgba_img, (pad, pad), rgba_img)
    return canvas, pad


def load_cropped_hd_logo(assets_dir):
    logo_src = Image.open(os.path.join(assets_dir, "game-logo-HD.png")).convert("RGBA")
    bbox = logo_src.getbbox()
    return logo_src.crop(bbox) if bbox else logo_src


def generate_icon0(assets_dir, out_path):
    bg_src = Image.open(os.path.join(assets_dir, "stage-icon-countryside.png")).convert("RGBA")
    logo_src = load_cropped_hd_logo(assets_dir)

    w, h = 144, 80
    bg = ImageOps.fit(bg_src, (w, h), method=Image.Resampling.LANCZOS)

    # Subtle bottom vignette for contrast
    vig = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(vig)
    for y in range(h // 2, h):
        t = (y - h // 2) / float(h // 2)
        a = int(110 * (t ** 1.3))
        draw.line([(0, y), (w - 1, y)], fill=(12, 10, 8, a))
    bg = Image.alpha_composite(bg, vig)

    # Centered game logo (~96x69) with drop shadow
    logo_resized = logo_src.resize((96, 69), Image.Resampling.LANCZOS)
    logo_shadowed, pad = make_drop_shadow(logo_resized, offset=(1, 2), blur=2, opacity=180)
    lx = (w - logo_resized.width) // 2 - pad
    ly = (h - logo_resized.height) // 2 - pad
    bg.paste(logo_shadowed, (lx, ly), logo_shadowed)

    # 1px dark border
    bdraw = ImageDraw.Draw(bg)
    bdraw.rectangle([(0, 0), (w - 1, h - 1)], outline=(20, 17, 15, 255), width=1)

    bg.convert("RGBA").save(out_path, format="PNG", optimize=True)


def generate_pic1(assets_dir, out_path):
    bg_src = Image.open(os.path.join(assets_dir, "stage-icon-countryside.png")).convert("RGBA")
    logo_src = load_cropped_hd_logo(assets_dir)

    w, h = 480, 272
    bg = ImageOps.fit(bg_src, (w, h), method=Image.Resampling.LANCZOS)

    # Soft dark left-side gradient vignette for PSP XMB text & icon readability
    vig = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(vig)
    for x in range(0, 320):
        t = 1.0 - (x / 320.0)
        a = int(185 * (t ** 1.35))
        draw.line([(x, 0), (x, h - 1)], fill=(14, 12, 10, a))
    bg = Image.alpha_composite(bg, vig)

    # Clean HD logo balanced in right-hand sky/hill area (x~216..458, y~46..220)
    logo_w = 242
    logo_h = int(round(logo_w * logo_src.height / float(logo_src.width)))
    logo_resized = logo_src.resize((logo_w, logo_h), Image.Resampling.LANCZOS)
    logo_shadowed, lpad = make_drop_shadow(logo_resized, offset=(3, 4), blur=5, opacity=190)
    lx = 216
    ly = (h - logo_h) // 2 - 4
    bg.paste(logo_shadowed, (lx - lpad, ly - lpad), logo_shadowed)

    bg.convert("RGB").save(out_path, format="PNG", optimize=True)


def _load_font(size):
    try:
        return ImageFont.load_default(size=size)
    except TypeError:
        return ImageFont.load_default()


def _draw_gunmetal_hills(w, h, ridge_base_ratio=0.72, amp1=0.08, amp2=0.04):
    img = Image.new("RGBA", (w, h), (0, 0, 0, 255))
    draw = ImageDraw.Draw(img)
    for y in range(h):
        t = y / float(max(1, h - 1))
        r = int(32 - 14 * t)
        g = int(36 - 16 * t)
        b = int(44 - 18 * t)
        draw.line([(0, y), (w - 1, y)], fill=(r, g, b, 255))

    # Distant hill layer
    back_pts = [(0, h)]
    for x in range(0, w + 1, 2):
        nx = x / float(w)
        y = int(h * (ridge_base_ratio - 0.06 - amp1 * 0.7 * math.sin(nx * 4.2 + 0.6) - amp2 * math.cos(nx * 9.0)))
        back_pts.append((x, y))
    back_pts.append((w, h))
    draw.polygon(back_pts, fill=(40, 48, 58, 255))

    # Foreground hill silhouette + subtle rim highlight
    front_pts = [(0, h)]
    rim_pts = []
    for x in range(0, w + 1, 2):
        nx = x / float(w)
        y = int(h * (ridge_base_ratio + amp1 * math.sin(nx * 5.0 - 0.4) + amp2 * math.sin(nx * 11.5)))
        front_pts.append((x, y))
        rim_pts.append((x, y))
    front_pts.append((w, h))
    draw.polygon(front_pts, fill=(20, 24, 30, 255))
    if len(rim_pts) >= 2:
        draw.line(rim_pts, fill=(88, 108, 132, 255), width=max(1, h // 136))
    return img


def _draw_centered_text(draw, cx, cy, text, font, fill, shadow_fill=(8, 10, 14, 220)):
    bbox = draw.textbbox((0, 0), text, font=font)
    tw = bbox[2] - bbox[0]
    th = bbox[3] - bbox[1]
    tx = int(cx - tw / 2 - bbox[0])
    ty = int(cy - th / 2 - bbox[1])
    draw.text((tx + 1, ty + 2), text, font=font, fill=shadow_fill)
    draw.text((tx, ty), text, font=font, fill=fill)


def generate_icon0_fallback(out_path):
    w, h = 144, 80
    bg = _draw_gunmetal_hills(w, h, ridge_base_ratio=0.72, amp1=0.09, amp2=0.04)
    draw = ImageDraw.Draw(bg)
    font_title = _load_font(14)
    font_sub = _load_font(11)
    _draw_centered_text(draw, w // 2, 25, "HILL CLIMB", font_title, (240, 244, 248, 255))
    _draw_centered_text(draw, w // 2, 43, "RACING", font_sub, (228, 176, 64, 255))
    draw.rectangle([(0, 0), (w - 1, h - 1)], outline=(52, 60, 72, 255), width=1)
    bg.convert("RGBA").save(out_path, format="PNG", optimize=True)


def generate_pic1_fallback(out_path):
    w, h = 480, 272
    bg = _draw_gunmetal_hills(w, h, ridge_base_ratio=0.73, amp1=0.08, amp2=0.035)
    draw = ImageDraw.Draw(bg)
    font_title = _load_font(26)
    font_sub = _load_font(13)
    cx = 325
    _draw_centered_text(draw, cx, 108, "HILL CLIMB RACING", font_title, (242, 245, 250, 255))
    draw.rectangle([(cx - 90, 128), (cx + 90, 130)], fill=(228, 176, 64, 255))
    _draw_centered_text(draw, cx, 146, "PSP HOMEBREW EDITION", font_sub, (180, 192, 208, 255))
    bg.convert("RGB").save(out_path, format="PNG", optimize=True)


def emit_c_header(header_path):
    buf = io.BytesIO()
    generate_icon0_fallback(buf)
    data = buf.getvalue()
    if len(data) < 8 or data[:4] != b"\x89PNG":
        raise RuntimeError("Generated procedural ICON0 is not a valid PNG")

    parent = os.path.dirname(header_path)
    if parent:
        os.makedirs(parent, exist_ok=True)

    lines = [
        "#ifndef HCR_PSP_SAVEDATA_ICON_H",
        "#define HCR_PSP_SAVEDATA_ICON_H",
        "",
        "// Auto-generated clean-room procedural 144x80 PNG for PSP Savedata ICON0.",
        f"static const unsigned char kSavedataIcon0Png[{len(data)}] = {{",
    ]
    for i in range(0, len(data), 16):
        chunk = ", ".join(f"0x{b:02X}" for b in data[i : i + 16])
        comma = "," if i + 16 < len(data) else ""
        lines.append(f"    {chunk}{comma}")
    lines.extend([
        "};",
        "static const unsigned int kSavedataIcon0PngSize = (unsigned int)sizeof(kSavedataIcon0Png);",
        "",
        "#endif // HCR_PSP_SAVEDATA_ICON_H",
        "",
    ])

    with open(header_path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))
    print(f"Emitted clean-room C header {header_path} ({len(data)} bytes)")


def main():
    root_dir = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    parser = argparse.ArgumentParser(description="Generate PSP XMB ICON0.PNG and PIC1.PNG.")
    parser.add_argument("out_dir", nargs="?", default="build-psp/xmb", help="Output directory")
    parser.add_argument("--assets", default=os.path.join(root_dir, "assets"), help="Assets directory")
    parser.add_argument("--emit-c-header", default=None, help="Emit clean-room procedural ICON0 C header and exit")
    args = parser.parse_args()

    if args.emit_c_header:
        emit_c_header(args.emit_c_header)
        return

    out_dir = args.out_dir
    assets_dir = args.assets
    os.makedirs(out_dir, exist_ok=True)

    icon0_path = os.path.join(out_dir, "ICON0.PNG")
    pic1_path = os.path.join(out_dir, "PIC1.PNG")

    has_assets = (
        os.path.isfile(os.path.join(assets_dir, "stage-icon-countryside.png"))
        and os.path.isfile(os.path.join(assets_dir, "game-logo-HD.png"))
    )
    if has_assets:
        generate_icon0(assets_dir, icon0_path)
        generate_pic1(assets_dir, pic1_path)
        mode = "assets"
    else:
        generate_icon0_fallback(icon0_path)
        generate_pic1_fallback(pic1_path)
        mode = "procedural fallback"

    print(f"Generated ({mode}) {icon0_path} ({os.path.getsize(icon0_path)} bytes)")
    print(f"Generated ({mode}) {pic1_path} ({os.path.getsize(pic1_path)} bytes)")


if __name__ == "__main__":
    main()
