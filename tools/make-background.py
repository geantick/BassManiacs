#!/usr/bin/env python3
"""Regenere Source/background.png (peau Luxury) et met a jour BinaryData.

Fond propre 1200x808 (2x la fenetre 600x404) : cadre dore, toile sombre,
logo centre en haut. AUCUN faux controle dessine : les vrais knobs/
boutons JUCE se posent dessus, rien a aligner.

L'image IA d'origine (avec faux knobs imprimes) est sauvegardee une
fois dans background-ai-original.png.bak a la racine du projet.
"""
import random
import re
import shutil
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "Source" / "background.png"
BACKUP = ROOT / "background-ai-original.png.bak"
BD_CPP = ROOT / "JuceLibraryCode" / "BinaryData.cpp"
BD_H = ROOT / "JuceLibraryCode" / "BinaryData.h"

W, H = 1200, 808


def screw(draw, cx, cy, r=11):
    draw.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(150, 150, 150), outline=(70, 60, 40), width=2)
    draw.ellipse([cx - r + 3, cy - r + 3, cx + r - 5, cy + r - 5], fill=(195, 195, 195))
    draw.line([cx - r + 3, cy, cx + r - 3, cy], fill=(55, 50, 45), width=3)


def diamond(draw, cx, cy, s=16):
    pts = [(cx, cy - s), (cx + s, cy), (cx, cy + s), (cx - s, cy)]
    draw.polygon(pts, outline=(201, 164, 92), width=3)
    draw.ellipse([cx - 4, cy - 4, cx + 4, cy + 4], fill=(42, 138, 122))


# Clef de fa (U+1D122) rendue par Noto Music : glyphe propre et
# immediatement lisible, bien superieur a un trace manuel en primitives.
CLEF_FONT_CANDIDATES = [
    "/usr/share/fonts/truetype/noto/NotoMusic-Regular.ttf",
    "/usr/share/fonts/truetype/noto-cjk/NotoSansCJK-Regular.ttc",
]


def clef_rgba(height_px, colour, alpha=255):
    """Clef de fa seule, rendue a la hauteur demandee, sur fond transparent."""
    font_path = next((p for p in CLEF_FONT_CANDIDATES if Path(p).exists()), None)
    if font_path is None:
        return None
    # Le glyphe fait ~234 px de haut pour un corps de 260 pt (mesure du bbox)
    font = ImageFont.truetype(font_path, max(8, round(height_px * 260 / 234)))
    probe = ImageDraw.Draw(Image.new("RGBA", (8, 8)))
    bbox = probe.textbbox((0, 0), "\U0001D122", font=font)
    w, h = bbox[2] - bbox[0], bbox[3] - bbox[1]
    pad = 4
    img = Image.new("RGBA", (w + 2 * pad, h + 2 * pad), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.text((pad - bbox[0], pad - bbox[1]), "\U0001D122", font=font,
           fill=colour + (alpha,))
    return img


def paste_clef(img, cx, cy, height_px, colour, alpha=255):
    clef = clef_rgba(height_px, colour, alpha)
    if clef is not None:
        img.paste(clef, (cx - clef.width // 2, cy - clef.height // 2), clef)
    return clef


def make_image():
    img = Image.new("RGB", (W, H), (122, 92, 38))
    d = ImageDraw.Draw(img)

    # Cadre tolex/dore en bandes concentriques
    for inset, colour in [(0, (110, 82, 32)), (5, (201, 168, 92)), (12, (138, 106, 47)), (20, (84, 64, 30))]:
        d.rectangle([inset, inset, W - 1 - inset, H - 1 - inset], outline=colour, width=6)

    # Panneau central sombre
    panel = [28, 28, W - 29, H - 29]
    d.rectangle(panel, fill=(36, 30, 23))

    # Toile : trame verticale/horizontale discrète
    for x in range(panel[0], panel[2], 6):
        d.line([x, panel[1], x, panel[3]], fill=(46, 39, 30), width=1)
    for y in range(panel[1], panel[3], 6):
        d.line([panel[0], y, panel[2], y], fill=(42, 35, 27), width=1)

    # Mouchetis très discrets (or / sarcelle), fixes par graine
    rng = random.Random(7)
    for _ in range(900):
        x = rng.randint(panel[0] + 4, panel[2] - 4)
        y = rng.randint(panel[1] + 4, panel[3] - 4)
        c = rng.choice([(52, 44, 30), (38, 78, 70), (66, 55, 34)])
        d.point((x, y), fill=c)

    # Clef de fa en filigrane derriere la rangee de knobs (item 21) :
    # alpha faible, elle se voit dans les intervalles entre potards.
    paste_clef(img, W // 2, 415, 330, (190, 155, 80), alpha=42)

    # Bandeau haut légèrement plus clair + liseré doré
    d.rectangle([panel[0], panel[1], panel[2], 96], fill=(36, 29, 20))
    # Liseré doré : côtés + bas seulement (le haut est occupé par le logo).
    # Le segment du bas est interrompu derriere le bandeau presets
    # (x image < 580) et le label de version (x > 948) : plus aucun
    # controle n'est barre par le liseré (item 21).
    d.line([46, 46, 46, H - 47], fill=(168, 137, 74), width=3)
    d.line([W - 47, 46, W - 47, H - 47], fill=(168, 137, 74), width=3)
    d.line([580, H - 47, 948, H - 47], fill=(168, 137, 74), width=3)

    # Logo centre en haut (entre boutons preset et STYLE/LIMIT),
    # au-dessus des libellés des knobs : aucune superposition.
    try:
        font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSerifCondensed-BoldItalic.ttf", 42)
    except OSError:
        font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf", 42)
    text = "BassManiacs"
    bbox = d.textbbox((0, 0), text, font=font)
    tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
    cx, cy = W // 2 + 16, 50   # decalage droite : respiration avec le bouton preset precedent
    # Clef de fa doree a gauche du logotype (item 21), groupe centre
    clef_h = th + 34
    clef = clef_rgba(clef_h, (217, 183, 106))
    clef_w = clef.width if clef is not None else 0
    gap = 18 if clef is not None else 0
    total_w = clef_w + gap + tw
    print(f"logo: texte {tw}x{th}, clef {clef_w}x{clef.height if clef else 0}, total {total_w} (gauche editeur ~{(W - total_w) // 4})")
    x0 = cx - total_w // 2
    if clef is not None:
        shadow = clef_rgba(clef_h, (10, 8, 5))
        img.paste(shadow, (x0 + 2, cy - clef.height // 2 + 2), shadow)
        img.paste(clef, (x0, cy - clef.height // 2), clef)
    tx = x0 + clef_w + gap
    d.text((tx + 2, cy - th // 2 + 2), text, font=font, fill=(10, 8, 5))
    d.text((tx, cy - th // 2), text, font=font, fill=(217, 183, 106))

    # Vis d'angle + petits ornements dans les coins bas (zones libres)
    for cx2, cy2 in [(36, 36), (W - 36, 36), (36, H - 36), (W - 36, H - 36)]:
        screw(d, cx2, cy2)
    diamond(d, 96, 668)     # position stable malgre la hauteur (au-dessus du bandeau presets)
    diamond(d, W - 96, 668)
    return img


def update_binary_data(data: bytes):
    size = len(data)
    cpp = BD_CPP.read_text()
    decl = cpp.index("static const unsigned char temp_binary_data_1[] =")
    brace = cpp.index("{", decl)
    end = cpp.index(" };", brace)
    lines = []
    for i in range(0, size, 44):
        lines.append(",".join(str(b) for b in data[i:i + 44]))
    body = "\n" + ",\n".join(lines) + "\n"
    cpp = cpp[:brace + 1] + body + cpp[end:]
    cpp = re.sub(r"(case 0x551aef98:\s+numBytes = )\d+", r"\g<1>" + str(size), cpp)
    BD_CPP.write_text(cpp)

    header = BD_H.read_text()
    header = re.sub(r"(background_pngSize = )\d+", r"\g<1>" + str(size), header)
    BD_H.write_text(header)
    return size


def main():
    if SRC.exists() and not BACKUP.exists():
        shutil.copy2(SRC, BACKUP)
        print(f"Sauvegarde originale : {BACKUP.name}")
    img = make_image()
    img.save(SRC, optimize=True)
    size = update_binary_data(SRC.read_bytes())
    print(f"{SRC}: {img.size[0]}x{img.size[1]}, {size} octets -> BinaryData mis a jour")


if __name__ == "__main__":
    main()
