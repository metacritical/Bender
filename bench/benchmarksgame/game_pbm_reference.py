"""AI-authored independent Mandelbrot PBM bytes and row-padding checks."""


def pbm_reference(width):
    """Build P4 bytes using separate binary64 operations and post-update escape."""
    pitch = (width + 7) // 8
    rows = bytearray(width * pitch)
    real = [(2.0 * x) / width - 1.5 for x in range(width)]
    for y in range(width):
        ci = (2.0 * y) / width - 1.0
        for x, cr in enumerate(real):
            zr = zi = 0.0
            for _ in range(50):
                zr, zi = (zr * zr - zi * zi) + cr, 2.0 * (zr * zi) + ci
                if zr * zr + zi * zi > 4.0:
                    break
            else:
                rows[y * pitch + x // 8] |= 0x80 >> (x % 8)
    return f"P4\n{width} {width}\n".encode("ascii") + rows


def check_pbm(width, output, expected, label):
    header = f"P4\n{width} {width}\n".encode("ascii")
    pitch = (width + 7) // 8
    if not output.startswith(header) or len(output) != len(header) + width * pitch:
        raise ValueError(f"{label}: wrong P4 header or payload size")
    mask = (1 << (8 * pitch - width)) - 1
    if any(value & mask for value in output[len(header) + pitch - 1::pitch]):
        raise ValueError(f"{label}: nonzero row padding")
    if output != expected:
        offset = next(i for i, (a, b) in enumerate(zip(output, expected)) if a != b)
        raise ValueError(f"{label}: first PBM mismatch at byte {offset}")
