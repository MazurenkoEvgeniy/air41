from pathlib import Path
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
font = ImageFont.truetype(font_path, 440)
font.set_variation_by_axes([900])
glyphs=[]
for digit in '0123456789':
    x0,y0,x1,y1 = font.getbbox(digit)
    high = Image.new('L', (x1-x0+4, y1-y0+4), 255)
    ImageDraw.Draw(high).text((2-x0,2-y0),digit,font=font,fill=0)
    glyphs.append(high)
source_height = max(g.height for g in glyphs)


def render_digits(cell_w, cell_h):
    x_ratio = min((cell_w - 3)/max(g.width for g in glyphs), cell_h/source_height)
    cells = []
    for glyph in glyphs:
        w = round(glyph.width * x_ratio)
        h = round(glyph.height * cell_h / source_height)
        resize = glyph.resize((w,h), Image.Resampling.LANCZOS)
        cell = Image.new('L',(cell_w,cell_h),255)
        cell.paste(resize, ((cell_w-w)//2,(cell_h-h)//2))
        cells.append(cell)
    return cells


def font_declaration(name, w, h, cells):
    rows = ['    {\n' + bytes_as_html(bitmap(cell),'        ') + '\n    },' for cell in cells]
    return (f'\nconstexpr int16_t {name}Width = {w};\n'
            f'constexpr int16_t {name}Height = {h};\n'
            f'static const uint8_t {name}[{len(cells)}][(({name}Width + 7) / 8) * {name}Height] PROGMEM = {{\n'
            + '\n'.join(rows) + '\n};\n')



def climate_font_declaration(name, size, width, height, baseline):
    font = ImageFont.truetype(font_path, size * 4)
    font.set_variation_by_axes([800])
    cells, advances = [], []
    for key in climate_chars:
        glyph = '°' if key == '^' else key
        high = Image.new('L', (width * 4, height * 4), 255)
        ImageDraw.Draw(high).text((0, baseline * 4), glyph, anchor='ls', font=font, fill=0)
        cells.append(high.resize((width, height), Image.Resampling.LANCZOS))
        advances.append(round(font.getlength(glyph) / 4))
    for value in ('-45,0^C', '130,0^C', '100,0%', '--'):
        last = cells[climate_chars.index(value[-1])].point(lambda px: 255 if px < 128 else 0)
        end = sum(advances[climate_chars.index(c)] for c in value[:-1]) + last.getbbox()[2]
        assert end <= (67 if size == 18 else 93), (value, end)
    return (font_declaration(name, width, height, cells)
            + f'constexpr int16_t {name}Baseline = {baseline};\n'
            + f'constexpr uint8_t {name}Advances[] = {{' + ', '.join(map(str, advances)) + '};\n')


def label_declaration(name, text, size, weight):
    font = ImageFont.truetype(font_path, 4 * size)
    font.set_variation_by_axes([weight])
    x0, y0, x1, y1 = font.getbbox(text)
    width, height = (x1 - x0 + 3) // 4, (y1 - y0 + 3) // 4
    high = Image.new('L', (4 * width, 4 * height), 255)
    ImageDraw.Draw(high).text((-x0, -y0), text, font=font, fill=0)
    cell = high.resize((width, height), Image.Resampling.LANCZOS)
    return (f'\nconstexpr int16_t {name}Width = {width}, {name}Height = {height};\n'
            f'static const uint8_t {name}[] PROGMEM = {{\n'
            + bytes_as_html(bitmap(cell)) + '\n};\n')


climate_chars = '0123456789-,^C%'
with (firmware / 'Co2Digits.h').open('w') as header:
    header.write('#pragma once\n\n#include <Arduino.h>\n\n'
                 '// Native-size bitmaps rasterized from Nunito (SIL Open Font License).\n')
    for name, width, height in (('graphDigits', 26, 39), ('largeDigits', 36, 55),
                                ('compactDigits', 30, 55), ('co2Digits', 52, 75),
                                ('co2CompactDigits', 41, 75)):
        header.write(font_declaration(name, width, height, render_digits(width, height)))
    header.write(f'constexpr char climateAlphabet[] = "{climate_chars}";\n')
    header.write(climate_font_declaration('climateDigits', 18, 17, 16, 14))
    header.write(climate_font_declaration('climateLargeDigits', 23, 22, 22, 18))
    header.write(label_declaration('Co2PpmLabel', 'CO₂ / ppm', 8, 850))
    header.write(label_declaration('Co2Label', 'CO₂', 21, 950))
    header.write(label_declaration('PpmLabel', 'ppm', 17, 850))
    header.write(label_declaration('ScanLabel', f'Сканируй · {ssid}', 8, 900))
    header.write(label_declaration('LevelNormal', 'НОРМА', 8, 900))
    header.write(label_declaration('LevelElevated', 'РАСТЁТ', 8, 900))
    header.write(label_declaration('LevelHigh', 'ПРОВЕТРИТЬ', 8, 900))
print('Native digit and label bitmaps generated.')
