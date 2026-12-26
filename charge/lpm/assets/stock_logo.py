#!/usr/bin/env python3
"""Extract the boot logo from Samsung's stock param.lfs for the boot splash.

The stock firmware's PARAM image (param.lfs, a j4fs filesystem) holds the
JPEGs the bootloader draws. logo_espresso7.jpg is the "Samsung GALAXY Tab 2
7.0" logo, white on black, stored portrait (the bootloader's framebuffer is
600 x 1024). This writes it turned to landscape as an 8-bit grayscale PNG,
the coverage mask espresso-lpm draws in white.

It is Samsung's artwork: the output goes to charge/lpm/private/, which git
ignores, and is only embedded in local builds.

    stock_logo.py <param.lfs> [out.png]
"""
import io
import pathlib
import sys

from PIL import Image

NAME = b"logo_espresso7.jpg\0"
BLOCK = 0x800  # j4fs: a header block holds the name, the data starts at the next block


def extract(lfs: bytes) -> Image.Image:
    pos = 0
    while (pos := lfs.find(NAME, pos)) >= 0:
        header = pos - 0x20
        if header % BLOCK == 0:
            data = lfs[header + BLOCK:]
            end = data.find(b"\xff\xd9")
            while end >= 0:
                try:
                    image = Image.open(io.BytesIO(data[:end + 2]))
                    image.load()
                    return image
                except OSError:
                    end = data.find(b"\xff\xd9", end + 2)
        pos += 1
    raise SystemExit("logo_espresso7.jpg not found in this param.lfs")


def main() -> None:
    if len(sys.argv) not in (2, 3):
        raise SystemExit(__doc__)
    out = pathlib.Path(sys.argv[2] if len(sys.argv) == 3 else
                       pathlib.Path(__file__).resolve().parent.parent / "private" / "logo.png")
    image = extract(pathlib.Path(sys.argv[1]).read_bytes())
    # Stored reading bottom to top: a quarter turn clockwise makes it upright.
    logo = image.convert("L").rotate(-90, expand=True)
    # JPEG noise in the black field would show as faint blocks on the panel.
    logo = logo.point(lambda v: 0 if v < 8 else v)
    out.parent.mkdir(parents=True, exist_ok=True)
    logo.save(out, optimize=True)
    print(f"{out}: {logo.width} x {logo.height}")


if __name__ == "__main__":
    main()
