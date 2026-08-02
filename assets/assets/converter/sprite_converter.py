#!/usr/bin/env python3
"""
Sprite Converter — PNG Sprite Sheet → RGB565 RLE C Arrays
==========================================================

Usage:
    python sprite_converter.py <input_png> <anim_name> [--output-dir <dir>]

Example:
    python sprite_converter.py idle_spritesheet.png idle --output-dir ../assets/generated/

Input:
    - A PNG sprite sheet in 4×2 grid layout (8 frames)
    - Each frame is 128×128 pixels
    - Expected sheet size: ~1024×512 or similar (auto-detected)

Output:
    - A C header file with PROGMEM arrays for each frame (RLE compressed)
    - A sprite_sheet_t struct ready to include in the firmware

RLE Format:
    [uint8_t count] [uint8_t pixel_hi] [uint8_t pixel_lo]
    count: 1-255 consecutive identical pixels
"""

import sys
import os
import argparse
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    print("ERROR: Pillow is required. Install with: pip install Pillow")
    sys.exit(1)


FRAME_WIDTH = 128
FRAME_HEIGHT = 128
GRID_COLS = 4
GRID_ROWS = 2
FRAMES_PER_SHEET = GRID_COLS * GRID_ROWS


def rgb888_to_rgb565(r, g, b):
    """Convert 24-bit RGB to 16-bit RGB565."""
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def find_mascot_center(cell):
    w, h = cell.size
    margin_x = int(w * 0.1)
    margin_y = int(h * 0.1)
    
    min_x, min_y = w, h
    max_x, max_y = 0, 0
    
    for y in range(margin_y, h - margin_y):
        for x in range(margin_x, w - margin_x):
            r, g, b = cell.getpixel((x, y))[:3]
            if r > 20 or g > 20 or b > 20:
                min_x = min(min_x, x)
                min_y = min(min_y, y)
                max_x = max(max_x, x)
                max_y = max(max_y, y)
                
    if max_x < min_x:
        return w // 2, h // 2
        
    return min_x + (max_x - min_x) // 2, min_y + (max_y - min_y) // 2

def extract_frames(image, frame_w, frame_h, cols, rows):
    """Extract individual frames with smart centering."""
    img_w, img_h = image.size
    cell_w = img_w // cols
    cell_h = img_h // rows
    
    # We want to crop a square that avoids grid lines, e.g. 90% of the smallest cell dimension
    crop_size = int(min(cell_w, cell_h) * 0.90)
    
    print(f"  Image size: {img_w}x{img_h}")
    print(f"  Grid: {cols}x{rows}")
    print(f"  Cell size: {cell_w}x{cell_h}, Smart Crop Size: {crop_size}x{crop_size}")
    
    frames = []
    for row in range(rows):
        for col in range(cols):
            cell_x0 = col * cell_w
            cell_y0 = row * cell_h
            cell_x1 = cell_x0 + cell_w
            cell_y1 = cell_y0 + cell_h
            
            cell = image.crop((cell_x0, cell_y0, cell_x1, cell_y1))
            
            # Find the true center of the mascot in this specific cell
            cx, cy = find_mascot_center(cell)
            
            # Create a square crop centered exactly on the mascot
            sq_x0 = cx - crop_size // 2
            sq_y0 = cy - crop_size // 2
            sq_x1 = sq_x0 + crop_size
            sq_y1 = sq_y0 + crop_size
            
            square_cell = cell.crop((sq_x0, sq_y0, sq_x1, sq_y1))
            
            # Resize the exactly-centered square to 128x128
            frame = square_cell.resize((frame_w, frame_h), Image.Resampling.LANCZOS)
            
            frames.append(frame)
            print(f"  Frame {len(frames)-1}: centered at ({cx},{cy}) -> scaled to {frame_w}x{frame_h}")
    
    return frames


def frame_to_rgb565(frame):
    """Convert a PIL Image frame to a list of RGB565 pixel values."""
    pixels = []
    for y in range(frame.height):
        for x in range(frame.width):
            pixel = frame.getpixel((x, y))
            if len(pixel) == 4:
                r, g, b, a = pixel
                if a < 128:
                    # Transparent → black
                    r, g, b = 0, 0, 0
            else:
                r, g, b = pixel[:3]
            
            pixels.append(rgb888_to_rgb565(r, g, b))
    
    return pixels


def rle_encode(pixels):
    """RLE encode a list of RGB565 pixels.
    
    Returns list of (count, pixel) tuples.
    """
    if not pixels:
        return []
    
    runs = []
    current = pixels[0]
    count = 1
    
    for i in range(1, len(pixels)):
        if pixels[i] == current and count < 255:
            count += 1
        else:
            runs.append((count, current))
            current = pixels[i]
            count = 1
    
    runs.append((count, current))
    return runs


def runs_to_bytes(runs):
    """Convert RLE runs to byte array [count, hi, lo, ...]."""
    data = bytearray()
    for count, pixel in runs:
        data.append(count)
        data.append((pixel >> 8) & 0xFF)
        data.append(pixel & 0xFF)
    return data


def generate_c_header(anim_name, frames_data, frame_sizes_raw):
    """Generate a C header file with PROGMEM frame arrays."""
    
    upper_name = anim_name.upper()
    
    lines = []
    lines.append(f"#pragma once")
    lines.append(f"")
    lines.append(f"// =============================================================")
    lines.append(f"// Auto-generated sprite data: {anim_name}")
    lines.append(f"// Generated by sprite_converter.py")
    lines.append(f"// =============================================================")
    lines.append(f"")
    lines.append(f"#include <stdint.h>")
    lines.append(f"#include <Arduino.h>")
    lines.append(f"")
    
    # Emit each frame's RLE data
    for i, data in enumerate(frames_data):
        raw_size = frame_sizes_raw[i]
        ratio = raw_size / len(data) if len(data) > 0 else 0
        
        lines.append(f"// Frame {i}: {len(data)} bytes (compression ratio: {ratio:.1f}:1)")
        lines.append(f"static const uint8_t sprite_{anim_name}_frame{i}[] PROGMEM = {{")
        
        # Format as hex bytes, 16 per line
        hex_values = [f"0x{b:02X}" for b in data]
        for j in range(0, len(hex_values), 16):
            chunk = hex_values[j:j+16]
            line = "    " + ", ".join(chunk)
            if j + 16 < len(hex_values):
                line += ","
            lines.append(line)
        
        lines.append(f"}};")
        lines.append(f"")
    
    # Emit sprite_sheet_t
    lines.append(f"// Sprite sheet structure for {anim_name}")
    lines.append(f"static const sprite_sheet_t sprite_{anim_name}_sheet = {{")
    lines.append(f"    {{ // frames")
    
    frame_ptrs = [f"sprite_{anim_name}_frame{i}" for i in range(len(frames_data))]
    lines.append(f"        " + ", ".join(frame_ptrs))
    
    lines.append(f"    }},")
    lines.append(f"    {{ // frame_sizes")
    
    size_strs = [str(len(d)) for d in frames_data]
    lines.append(f"        " + ", ".join(size_strs))
    
    lines.append(f"    }}")
    lines.append(f"}};")
    lines.append(f"")
    
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description="Convert PNG sprite sheet to RGB565 RLE C arrays")
    parser.add_argument("input", help="Input PNG sprite sheet")
    parser.add_argument("name", help="Animation name (e.g., 'idle', 'blink', 'thinking')")
    parser.add_argument("--output-dir", default=".", help="Output directory for generated header")
    parser.add_argument("--frame-width", type=int, default=FRAME_WIDTH, help="Frame width in pixels")
    parser.add_argument("--frame-height", type=int, default=FRAME_HEIGHT, help="Frame height in pixels")
    parser.add_argument("--cols", type=int, default=GRID_COLS, help="Grid columns")
    parser.add_argument("--rows", type=int, default=GRID_ROWS, help="Grid rows")
    
    args = parser.parse_args()
    
    # Load image
    print(f"Loading: {args.input}")
    img = Image.open(args.input).convert("RGBA")
    
    # Extract frames
    print(f"Extracting {args.cols * args.rows} frames ({args.frame_width}×{args.frame_height})...")
    frames = extract_frames(img, args.frame_width, args.frame_height, args.cols, args.rows)
    
    # Convert and compress each frame
    frames_rle_data = []
    frame_raw_sizes = []
    total_raw = 0
    total_compressed = 0
    
    for i, frame in enumerate(frames):
        pixels = frame_to_rgb565(frame)
        raw_size = len(pixels) * 2  # 2 bytes per pixel
        
        runs = rle_encode(pixels)
        rle_bytes = runs_to_bytes(runs)
        
        frames_rle_data.append(rle_bytes)
        frame_raw_sizes.append(raw_size)
        total_raw += raw_size
        total_compressed += len(rle_bytes)
        
        ratio = raw_size / len(rle_bytes) if len(rle_bytes) > 0 else 0
        print(f"  Frame {i}: {raw_size} -> {len(rle_bytes)} bytes ({ratio:.1f}:1)")
    
    overall_ratio = total_raw / total_compressed if total_compressed > 0 else 0
    print(f"\nTotal: {total_raw} -> {total_compressed} bytes ({overall_ratio:.1f}:1 compression)")
    
    # Generate C header
    header_content = generate_c_header(args.name, frames_rle_data, frame_raw_sizes)
    
    # Write output
    output_dir = Path(args.output_dir)
    output_dir.mkdir(parents=True, exist_ok=True)
    
    output_file = output_dir / f"sprite_{args.name}.h"
    with open(output_file, "w") as f:
        f.write(header_content)
    
    print(f"\nGenerated: {output_file}")
    print(f"Include in firmware: #include \"assets/generated/sprite_{args.name}.h\"")


if __name__ == "__main__":
    main()
