#!/usr/bin/env python3
import sys
import os
import argparse
from pathlib import Path
try:
    from PIL import Image
except ImportError:
    print("ERROR: Pillow is required. Install with: pip install Pillow")
    sys.exit(1)

def rgb888_to_rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("input", help="Input PNG")
    parser.add_argument("name", help="Output array name")
    parser.add_argument("--output-dir", default=".", help="Output dir")
    args = parser.parse_args()

    img = Image.open(args.input).convert("RGBA")
    
    # We want it to fit on a 240x240 screen.
    # The Anthrive logo is wide. Let's resize it to max width 200, keeping aspect ratio.
    max_w = 200
    w, h = img.size
    new_w = max_w
    new_h = int((float(new_w) / w) * h)
    img = img.resize((new_w, new_h), Image.Resampling.LANCZOS)
    
    pixels = []
    for y in range(new_h):
        for x in range(new_w):
            pixel = img.getpixel((x, y))
            r, g, b, a = pixel
            if a < 128:
                r, g, b = 0, 0, 0
            pixels.append(rgb888_to_rgb565(r, g, b))
            
    header_lines = []
    header_lines.append("#pragma once")
    header_lines.append("#include <stdint.h>")
    header_lines.append("#include <Arduino.h>")
    header_lines.append(f"")
    header_lines.append(f"#define LOGO_WIDTH {new_w}")
    header_lines.append(f"#define LOGO_HEIGHT {new_h}")
    header_lines.append(f"")
    header_lines.append(f"static const uint16_t logo_{args.name}_data[] PROGMEM = {{")
    
    hex_values = [f"0x{p:04X}" for p in pixels]
    for i in range(0, len(hex_values), 16):
        chunk = hex_values[i:i+16]
        line = "    " + ", ".join(chunk)
        if i + 16 < len(hex_values):
            line += ","
        header_lines.append(line)
        
    header_lines.append("};")
    
    output_dir = Path(args.output_dir)
    output_dir.mkdir(parents=True, exist_ok=True)
    out_file = output_dir / f"logo_{args.name}.h"
    with open(out_file, "w") as f:
        f.write("\n".join(header_lines))
        
    print(f"Generated {out_file} (Size: {new_w}x{new_h})")

if __name__ == "__main__":
    main()
