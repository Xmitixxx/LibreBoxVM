#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Regenerates the LibreBoxVM artwork from libreboxvm.svg.

Needs Pillow, rsvg-convert and the Cantarell font. Also replaces the boot logo in
the prebuilt x86 UEFI images. Run it from any directory; the output is committed.
"""

import io
import lzma
import struct
import subprocess
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
ART = HERE.parent
GUI = ROOT / 'src/VBox/Frontends/VirtualBox/images/OSE'
BIOS_LOGO = ROOT / 'src/VBox/Devices/Graphics/BIOS/vbox_bios_splash.bmp'
EFI_LOGO = ROOT / 'src/VBox/Devices/EFI/Firmware/VBoxPkg/Logo/Logo.bmp'
WIN_SETUP = ROOT / 'src/VBox/Installer/win/preview'
EFI_BIN = ROOT / 'src/VBox/Devices/EFI/FirmwareBin'
LOGO = (HERE / 'libreboxvm.svg').read_text()
CUBE = LOGO[LOGO.index('<path'):LOGO.rindex('</svg>')]
LZMA_GUID = bytes.fromhex('98584eee14395942 9d6edc7bd79403cf'.replace(' ', ''))


def render(svg, width, height):
    png = subprocess.run(['rsvg-convert', '-w', str(width), '-h', str(height)], input=svg.encode(),
                         stdout=subprocess.PIPE, check=True).stdout
    return Image.open(io.BytesIO(png)).convert('RGBA')


def icon(size):
    return render(LOGO, size, size)


def wordmark(x, y, scale):
    """The cube and the name, with the top left corner at x, y. 75 units high."""
    return (f'<g transform="translate({x} {y}) scale({scale})">'
            f'<g transform="translate(-19 -15) scale(3.28)">{CUBE}</g>'
            '<text x="84" y="60" font-family="Cantarell" font-weight="800" font-size="68" fill="#fbeef5">'
            'Libre<tspan fill="#ff8f6b">BoxVM</tspan></text></g>')


def about(scale):
    svg = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 640 480"><defs>'
           '<linearGradient id="g" x2="1" y2="1"><stop stop-color="#471a3b"/><stop offset="1" stop-color="#1c0517"/>'
           '</linearGradient></defs><rect width="640" height="480" fill="url(#g)"/>'
           f'<g transform="translate(330 60) scale(13)" opacity=".1">{CUBE}</g>{wordmark(98, 190, 1)}</svg>')
    return render(svg, 640 * scale, 480 * scale).convert('RGB')


def boot_logo():
    svg = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 590 75"><rect width="590" height="75"/>'
           f'{wordmark(72, 0, 1)}</svg>')
    return render(svg, 590, 75).convert('RGB')


def wizard():
    svg = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 164 314"><defs>'
           '<linearGradient id="g" x2="1" y2="1"><stop stop-color="#471a3b"/><stop offset="1" stop-color="#1c0517"/>'
           '</linearGradient></defs><rect width="164" height="314" fill="url(#g)"/>'
           f'<g transform="translate(20 130) scale(9)" opacity=".1">{CUBE}</g>'
           f'<g transform="translate(34 40) scale(3)">{CUBE}</g>'
           '<text x="82" y="160" text-anchor="middle" font-family="Cantarell" font-weight="800" font-size="24" '
           'fill="#fbeef5">Libre<tspan fill="#ff8f6b">BoxVM</tspan></text></svg>')
    return render(svg, 164 * 2, 314 * 2).convert('RGB')


def bmp_parts(data):
    """Returns the palette as BGR triplets and the rows, padded to 4 bytes."""
    offset, = struct.unpack_from('<I', data, 10)
    palette = b''.join(data[54 + i * 4:57 + i * 4] for i in range(256))
    return palette, [data[offset + i * 592:offset + i * 592 + 590] for i in range(75)]


def replace_efi_logo(path, old, new):
    """Swaps the logo in the compressed volume without changing any size. Returns the new file."""
    image = bytearray(path.read_bytes())
    guid = image.index(LZMA_GUID)
    section = guid - 4
    end = section + int.from_bytes(image[section:section + 3], 'little')
    start = section + struct.unpack_from('<H', image, guid + 16)[0]
    volume = bytearray(lzma.LZMADecompressor(format=lzma.FORMAT_ALONE).decompress(bytes(image[start:end])))
    size = len(volume)

    old_palette, old_rows = bmp_parts(old)
    new_palette, new_rows = bmp_parts(new)
    # The rows are stored top down, a bitmap is bottom up.
    old_pixels, new_pixels = b''.join(reversed(old_rows)), b''.join(reversed(new_rows))
    for before, after in ((old_pixels, new_pixels), (old_palette, new_palette)):
        if volume.count(before) != 1:
            raise SystemExit(f'{path.name}: logo not found')
        offset = volume.index(before)
        volume[offset:offset + len(before)] = after

    dict_size, = struct.unpack_from('<I', image, start + 1)
    packed = min((lzma.compress(bytes(volume), format=lzma.FORMAT_ALONE, filters=[
        {'id': lzma.FILTER_LZMA1, 'preset': 9 | lzma.PRESET_EXTREME, 'dict_size': dict_size, 'lc': lc, 'pb': pb}])
        for lc, pb in ((3, 2), (4, 2), (3, 0), (4, 0))), key=len)
    if len(packed) > end - start:
        raise SystemExit(f'{path.name}: new volume is {len(packed) - end + start} bytes too large')
    packed = bytearray(packed)
    struct.pack_into('<Q', packed, 5, size)
    image[start:end] = packed + bytes(end - start - len(packed))
    return path, bytes(image)


def main():
    (ART / 'OSE/virtualbox.svg').write_text(LOGO)
    for path in [*(ART / 'OSE').glob('virtualbox-*px.png'), *GUI.glob('VirtualBox_*px.png')]:
        icon(Image.open(path).width).save(path, optimize=True)
    for path in GUI.glob('about_16px*.png'):
        icon(Image.open(path).width).save(path, optimize=True)
    for scale, name in enumerate(('about.png', 'about_x2.png', 'about_x3.png', 'about_x4.png'), 1):
        about(scale).quantize(256).save(GUI / name, optimize=True)
    sizes = (16, 20, 24, 32, 40, 48, 64, 128, 256)
    icons = [icon(size) for size in sizes]
    icons[-1].save(ART / 'win/OSE/VirtualBox_win.ico', sizes=[(s, s) for s in sizes], append_images=icons[:-1])
    icon(1024).save(ART / 'darwin/OSE/VirtualBox.icns')

    wizard().save(WIN_SETUP / 'wizard.bmp')
    small = Image.new('RGB', (110, 110), 'white')
    small.paste(icon(110), mask=icon(110))
    small.save(WIN_SETUP / 'wizard-small.bmp')

    logo = boot_logo()
    logo.save(BIOS_LOGO, dpi=(72, 72))
    old = EFI_LOGO.read_bytes()
    # Few colors, as the new volume must not compress worse than the old one.
    efi_logo = logo.quantize(24, dither=Image.Dither.NONE)
    palette = efi_logo.getpalette()
    efi_logo.putpalette(palette + [0] * (768 - len(palette)))
    out = io.BytesIO()
    efi_logo.save(out, 'BMP', dpi=(72, 72))
    new = out.getvalue()
    if old != new:
        images = [replace_efi_logo(EFI_BIN / name, old, new) for name in ('VBoxEFI-amd64.fd', 'VBoxEFI-x86.fd')]
        for path, data in images:
            path.write_bytes(data)
        EFI_LOGO.write_bytes(new)


if __name__ == '__main__':
    main()
