"""
Phase 27 Wave 10 — Synthetic Controlled Image Fixture Generator.

Creates 10 synthetic controlled image fixtures with known pixel shapes, colors,
aspect ratios, and features to validate pixel-dependent vision processing.
All generated image files are stored in python/tests/fixtures/controlled_images/.
Labeled: SYNTHETIC_CONTROLLED_FIXTURE.
"""

import os
import numpy as np
from PIL import Image, ImageDraw

FIXTURES_DIR = os.path.join(os.path.dirname(__file__), "controlled_images")


def generate_all_fixtures() -> dict[str, str]:
    os.makedirs(FIXTURES_DIR, exist_ok=True)
    created = {}

    w, h = 512, 512

    # Helper to create white background canvas
    def canvas_rgb(color=(255, 255, 255)):
        return Image.new("RGB", (w, h), color)

    # 1. red_tshirt.png (Red pixels in T-shirt shape)
    img1 = canvas_rgb()
    draw1 = ImageDraw.Draw(img1)
    # Torso
    draw1.rectangle([150, 150, 362, 450], fill=(220, 20, 20))
    # Sleeves
    draw1.rectangle([80, 150, 150, 250], fill=(220, 20, 20))
    draw1.rectangle([362, 150, 432, 250], fill=(220, 20, 20))
    p1 = os.path.join(FIXTURES_DIR, "red_tshirt.png")
    img1.save(p1)
    created["red_tshirt"] = p1

    # 2. blue_shirt.png (Blue pixels in collared shirt shape)
    img2 = canvas_rgb()
    draw2 = ImageDraw.Draw(img2)
    draw2.rectangle([160, 160, 352, 460], fill=(30, 80, 220))
    draw2.rectangle([70, 160, 160, 320], fill=(30, 80, 220))  # Long sleeves
    draw2.rectangle([352, 160, 442, 320], fill=(30, 80, 220))
    draw2.polygon([(230, 160), (256, 210), (282, 160)], fill=(255, 255, 255))  # Collar V-cut
    p2 = os.path.join(FIXTURES_DIR, "blue_shirt.png")
    img2.save(p2)
    created["blue_shirt"] = p2

    # 3. green_hoodie.png (Green pixels with hood extension above shoulders)
    img3 = canvas_rgb()
    draw3 = ImageDraw.Draw(img3)
    # Hood extension at top (y=40 to y=160)
    draw3.ellipse([180, 40, 332, 180], fill=(20, 180, 40))
    # Torso & sleeves
    draw3.rectangle([150, 160, 362, 460], fill=(20, 180, 40))
    draw3.rectangle([70, 160, 150, 340], fill=(20, 180, 40))
    draw3.rectangle([362, 160, 442, 340], fill=(20, 180, 40))
    p3 = os.path.join(FIXTURES_DIR, "green_hoodie.png")
    img3.save(p3)
    created["green_hoodie"] = p3

    # 4. black_dress.png (Black pixels in long narrow dress shape)
    img4 = canvas_rgb()
    draw4 = ImageDraw.Draw(img4)
    draw4.polygon([(200, 100), (312, 100), (370, 490), (142, 490)], fill=(10, 10, 10))
    p4 = os.path.join(FIXTURES_DIR, "black_dress.png")
    img4.save(p4)
    created["black_dress"] = p4

    # 5. grey_pants.png (Grey pixels in trousers shape)
    img5 = canvas_rgb()
    draw5 = ImageDraw.Draw(img5)
    draw5.rectangle([160, 100, 352, 220], fill=(120, 120, 120))  # Waistband
    draw5.rectangle([160, 220, 240, 490], fill=(120, 120, 120))  # Left leg
    draw5.rectangle([272, 220, 352, 490], fill=(120, 120, 120))  # Right leg
    p5 = os.path.join(FIXTURES_DIR, "grey_pants.png")
    img5.save(p5)
    created["grey_pants"] = p5

    # 6. yellow_tshirt_wide.png (Yellow pixels, extra wide T-shirt)
    img6 = canvas_rgb()
    draw6 = ImageDraw.Draw(img6)
    draw6.rectangle([100, 150, 412, 420], fill=(240, 220, 20))
    draw6.rectangle([20, 150, 100, 250], fill=(240, 220, 20))
    draw6.rectangle([412, 150, 492, 250], fill=(240, 220, 20))
    p6 = os.path.join(FIXTURES_DIR, "yellow_tshirt_wide.png")
    img6.save(p6)
    created["yellow_tshirt_wide"] = p6

    # 7. purple_tshirt_long.png (Purple pixels, long T-shirt)
    img7 = canvas_rgb()
    draw7 = ImageDraw.Draw(img7)
    draw7.rectangle([180, 80, 332, 480], fill=(140, 30, 180))
    draw7.rectangle([120, 80, 180, 180], fill=(140, 30, 180))
    draw7.rectangle([332, 80, 392, 180], fill=(140, 30, 180))
    p7 = os.path.join(FIXTURES_DIR, "purple_tshirt_long.png")
    img7.save(p7)
    created["purple_tshirt_long"] = p7

    # 8. cyan_sleeveless.png (Cyan tank top, no lateral sleeves)
    img8 = canvas_rgb()
    draw8 = ImageDraw.Draw(img8)
    draw8.rectangle([180, 120, 332, 440], fill=(20, 220, 240))
    p8 = os.path.join(FIXTURES_DIR, "cyan_sleeveless.png")
    img8.save(p8)
    created["cyan_sleeveless"] = p8

    # 9. white_tshirt_pocket.png (White T-shirt with high variance dark pocket patch)
    img9 = canvas_rgb(color=(240, 240, 240))
    draw9 = ImageDraw.Draw(img9)
    draw9.rectangle([150, 150, 362, 450], fill=(255, 255, 255))  # White torso
    draw9.rectangle([80, 150, 150, 250], fill=(255, 255, 255))
    draw9.rectangle([362, 150, 432, 250], fill=(255, 255, 255))
    # Pocket patch with dark pattern (high variance)
    draw9.rectangle([260, 260, 320, 340], fill=(40, 40, 40))
    p9 = os.path.join(FIXTURES_DIR, "white_tshirt_pocket.png")
    img9.save(p9)
    created["white_tshirt_pocket"] = p9

    # 10. transparent_tshirt.png (RGBA T-shirt image with alpha transparent background)
    img10 = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw10 = ImageDraw.Draw(img10)
    draw10.rectangle([150, 150, 362, 450], fill=(255, 100, 30, 255))  # Orange
    draw10.rectangle([80, 150, 150, 250], fill=(255, 100, 30, 255))
    draw10.rectangle([362, 150, 432, 250], fill=(255, 100, 30, 255))
    p10 = os.path.join(FIXTURES_DIR, "transparent_tshirt.png")
    img10.save(p10)
    created["transparent_tshirt"] = p10

    return created


if __name__ == "__main__":
    res = generate_all_fixtures()
    print(f"Generated {len(res)} synthetic image fixtures in {FIXTURES_DIR}")
