from pathlib import Path

from thin_display_labels import decl, labels_header
from PIL import Image, ImageDraw, ImageFilter, ImageFont
from reportlab.graphics.barcode import qrencoder
import zxingcpp


def bitmap(image):
    width, height = image.size
    output = []
    for y in range(height):
        for first in range(0, width, 8):
            byte = 0
            for x in range(first, min(first + 8, width)):
                if image.getpixel((x, y)) < 128:
                    byte |= 0x80 >> (x - first)
            output.append(byte)
    return output


def bytes_as_html(values, indent='    '):
    return '\n'.join(indent + ', '.join(f'0x{byte:02x}' for byte in values[start:start + 16]) + ','
                     for start in range(0, len(values), 16))


root = Path(__file__).resolve().parent.parent
firmware = root / 'firmware' / 'AIR41'
ssid = 'AIR41-SETUP'
payload = f'WIFI:S:{ssid};;'
qr = qrencoder.QRCode(2, qrencoder.QRErrorCorrectLevel.Q)
qr.addData(payload)
qr.make()
modules = qr.moduleCount
side = 90
symbol = Image.new('L', (side, side), 255)
draw = ImageDraw.Draw(symbol)
for y, row in enumerate(qr.modules):
    for x, dark in enumerate(row):
        if dark:
            draw.rectangle((round(x * side / modules), round(y * side / modules),
                            round((x + 1) * side / modules) - 1, round((y + 1) * side / modules) - 1), fill=0)

(firmware / 'SetupQR.h').write_text(
    '#pragma once\n\n#include <Arduino.h>\n\n'
    f'// QR Model 2, version 2, ECC Q. Open Wi-Fi payload: {payload}\n'
    f'constexpr char accessName[] = "{ssid}";\n'
    f'constexpr int16_t setupQRSize = {side};\n'
    'static const uint8_t setupQR[] PROGMEM = {\n'
    + bytes_as_html(bitmap(symbol)) + '\n};\n')
screen = Image.new('L', (296, 128), 255)
screen.paste(symbol, (177, 15))
ink = ImageDraw.Draw(screen)
ink.text((10, 4), 'Access point', fill=0)
ink.line((8, 15, 144, 15), fill=0)
ink.text((10, 19), '192.168.4.1', fill=0)
ink.text((10, 33), 'CO2 ppm', fill=0)
ink.text((168, 120), 'Scan: AIR41-SETUP', fill=0)
for sample in (screen, screen.rotate(11, expand=True, fillcolor=255),
               screen.resize((592,256), Image.Resampling.BICUBIC).filter(ImageFilter.GaussianBlur(1.6))):
    decoded = zxingcpp.read_barcode(sample)
    assert decoded and decoded.text == payload
print(f'QR verified: {side}px, {modules} modules, 15px margins, {payload}')

font_path = root / 'tools' / 'fonts' / 'Nunito.ttf'
number_chars = '0123456789-,'
font = ImageFont.truetype(font_path, 440)
font.set_variation_by_axes([750])
number_boxes = [font.getbbox(c, anchor='ls') for c in number_chars]
digit_top = min(box[1] for box in number_boxes[:10])
digit_width = max(box[2] - box[0] for box in number_boxes[:10])


def render_digits(cell_w, cell_h):
    baseline = cell_h - max(4, cell_h // 8)
    y_ratio = (baseline - 1) / -digit_top
    x_ratio = min((cell_w - 3) / digit_width, y_ratio)
    cells = []
    for index, (char, box) in enumerate(zip(number_chars, number_boxes)):
        x0, y0, x1, y1 = box
        source = Image.new('L', (x1 - x0 + 4, y1 - y0 + 4), 255)
        ImageDraw.Draw(source).text((2 - x0, 2 - y0), char, anchor='ls', font=font, fill=0)
        advance = cell_w if index < 10 else cell_w // (2 if char == '-' else 3)
        width = max(1, min(advance - 1, round(source.width * x_ratio)))
        height = max(1, round(source.height * y_ratio))
        cell = Image.new('L', (cell_w, cell_h), 255)
        cell.paste(source.resize((width, height), Image.Resampling.LANCZOS),
                   ((advance - width) // 2, baseline + round((y0 - 2) * y_ratio)))
        assert cell.point(lambda px: 255 if px < 128 else 0).getbbox(), char
        cells.append(cell)
    return cells


def font_declaration(name, w, h, cells):
    rows = ['    {\n' + bytes_as_html(bitmap(cell),'        ') + '\n    },' for cell in cells]
    return (f'\nconstexpr int16_t {name}Width = {w};\n'
            f'constexpr int16_t {name}Height = {h};\n'
            f'static const uint8_t {name}[{len(cells)}][(({name}Width + 7) / 8) * {name}Height] PROGMEM = {{\n'
            + '\n'.join(rows) + '\n};\n')



def text_font_declaration(name, alphabet, size, width, height, baseline, weight=750):
    font = ImageFont.truetype(font_path, size * 4)
    font.set_variation_by_axes([weight])
    cells, advances = [], []
    for key in alphabet:
        glyph = '°' if key == '^' else key
        high = Image.new('L', (width * 4, height * 4), 255)
        ImageDraw.Draw(high).text((0, baseline * 4), glyph, anchor='ls', font=font, fill=0)
        cells.append(high.resize((width, height), Image.Resampling.LANCZOS))
        advances.append(round(font.getlength(glyph) / 4))
    if alphabet == climate_chars:
        for value in ('-45,0^C', '130,0^C', '100,0%', '--'):
            last = cells[alphabet.index(value[-1])].point(lambda px: 255 if px < 128 else 0)
            end = sum(advances[alphabet.index(c)] for c in value[:-1]) + last.getbbox()[2]
            assert end <= (67 if size <= 18 else 93), (value, end)
    return (font_declaration(name, width, height, cells)
            + f'constexpr int16_t {name}Baseline = {baseline};\n'
            + f'constexpr uint8_t {name}Advances[] = {{' + ', '.join(map(str, advances)) + '};\n')


climate_chars = '0123456789-,^C%'
with (firmware / 'Co2Digits.h').open('w') as header:
    header.write('#pragma once\n\n#include <Arduino.h>\n\n'
                 '// Native-size bitmaps rasterized from Nunito (SIL Open Font License).\n')
    for name, width, height in (('graphDigits', 26, 39), ('largeDigits', 36, 55),
                                ('compactDigits', 30, 55), ('co2Digits', 52, 75),
                                ('co2CompactDigits', 41, 75)):
        header.write(font_declaration(name, width, height, render_digits(width, height)))
    header.write(f'constexpr char numberAlphabet[] = "{number_chars}";\n')
    header.write(f'constexpr char climateAlphabet[] = "{climate_chars}";\n')
    header.write(text_font_declaration('climateDigits', climate_chars, 17, 17, 16, 14))
    header.write(text_font_declaration('climateLargeDigits', climate_chars, 22, 22, 22, 18))
    for name in ('Co2PpmLabel', 'Co2Label', 'PpmLabel', 'ScanLabel', 'LevelNormal', 'LevelElevated', 'LevelHigh'):
        header.write("\n" + decl(name))
print('Native digit and label bitmaps generated.')


(firmware / 'Labels.h').write_text(labels_header())
