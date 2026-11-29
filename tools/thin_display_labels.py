from PIL import Image, ImageDraw

# Native one-pixel character masks for the device captions.
alphabet = '0123456789 .:~-<mWiF^C%DISPLAYTEBRK'
letters = {
    ' ': [0, 0, 0, 0, 0, 0, 0],
    '.': [0, 0, 0, 0, 0, 0, 4],
    '−': [0, 0, 0, 31, 0, 0, 0],
    '6': [14, 16, 16, 30, 17, 17, 14],
    '₂': [0, 0, 0, 12, 2, 4, 14],
    'А': [14, 17, 17, 31, 17, 17, 17],
    'В': [30, 17, 17, 30, 17, 17, 30],
    'Е': [31, 16, 16, 30, 16, 16, 31],
    'Ж': [21, 21, 14, 4, 14, 21, 21],
    'З': [14, 17, 1, 6, 1, 17, 14],
    'И': [17, 17, 19, 21, 25, 17, 17],
    'Й': [10, 4, 17, 19, 21, 25, 17],
    'Л': [7, 9, 9, 9, 9, 9, 17],
    'М': [17, 27, 21, 21, 17, 17, 17],
    'Н': [17, 17, 17, 31, 17, 17, 17],
    'О': [14, 17, 17, 17, 17, 17, 14],
    'П': [31, 17, 17, 17, 17, 17, 17],
    'Р': [30, 17, 17, 30, 16, 16, 16],
    'С': [14, 17, 16, 16, 16, 17, 14],
    'Т': [31, 4, 4, 4, 4, 4, 4],
    'Ч': [17, 17, 17, 15, 1, 1, 1],
    'Ь': [16, 16, 16, 30, 17, 17, 30],
}
letters.update({
    'К': [17,18,20,24,20,18,17], 'У':[17,17,17,15,1,17,14],
    'Д': [6,10,10,10,10,31,17], 'Ё':[10,0,31,16,30,16,31],
    'Ю': [18,21,21,29,21,21,18],
    '0':[14,17,17,17,17,17,14], '1':[4,12,4,4,4,4,14],
    '2':[14,17,1,2,4,8,31], '3':[30,1,1,14,1,1,30],
    '4':[2,6,10,18,31,2,2], '5':[31,16,16,30,1,1,30],
    '7':[31,1,2,4,8,8,8], '8':[14,17,17,14,17,17,14],
    '9':[14,17,17,15,1,1,14], 'I':[14,4,4,4,4,4,14],
    'D':[28,18,17,17,17,18,28], 'Y':[17,17,10,4,4,4,4],
    'U':[17,17,17,17,17,17,14],
    'F':[31,16,16,30,16,16,16], 'L':[16,16,16,16,16,16,31],
    'S':[15,16,16,14,1,1,30], 'R':[30,17,17,30,20,18,17],
    'W':[17,17,17,21,21,21,10], 'i':[4,0,12,4,4,4,14],
    'p':[0,0,30,17,17,30,16], 'm':[0,0,26,21,21,21,21],
    '.':[0,0,0,0,0,0,4], ':':[0,0,4,0,4,0,0], '·':[0,0,0,4,0,0,0],
    '^':[12,18,12,0,0,0,0], '~':[0,0,0,9,22,0,0],
    '-':[0,0,0,14,0,0,0], '<':[0,2,4,8,4,2,0],
    '/':[1,1,2,4,8,16,16], '%':[25,25,2,4,8,19,19],
})
for latin, cyrillic in zip('ABCEKOPT','АВСЕКОРТ'):
    letters[latin]=letters[cyrillic]

captions = {
    'TemperatureLabel':'ТЕМП.', 'HumidityLabel':'ВЛАЖН.', 'HistoryLabel':'CO₂ ЗА 6 ЧАСОВ',
    'PastLabel':'−6 Ч', 'NowLabel':'СЕЙЧАС', 'ConnectedLabel':'ПОДКЛЮЧЁН',
    'AccessPointLabel':'ТОЧКА ДОСТУПА', 'ConnectingLabel':'ПОДКЛЮЧЕНИЕ',
    'Co2PpmLabel':'CO₂ / ppm', 'ScanLabel':'СКАНИРУЙ · AIR41-SETUP',
    'LevelNormal':'НОРМА', 'LevelElevated':'РАСТЁТ', 'LevelHigh':'ПРОВЕТРИТЬ',
}
masks = {}
advances = {}
for symbol, rows in letters.items():
    mask=Image.new('L',(5,7))
    mask.putdata([255 if row & 1<<x else 0 for row in rows for x in range(4,-1,-1)])
    box=mask.getbbox()
    if box and symbol not in '0123456789':
        mask=mask.crop((box[0],0,box[2],7))
    masks[symbol]=mask
    advances[symbol]=3 if symbol==' ' else mask.width+1

def line_text(text):
    width=sum(advances[char] for char in text)-1
    mask=Image.new('L',(width,7))
    x=0
    for char in text:
        if char!=' ':
            mask.paste(masks[char],(x,0))
        x += advances[char]
    return mask

# The two utility captions beside the fullscreen number are larger but
# still use exactly one addressable pixel in the line drawing operation.
def outline(size, paths):
    im=Image.new('L',size)
    pen=ImageDraw.Draw(im)
    for path in paths:
        pen.line(path,fill=255,width=1)
    return im

thin={name:line_text(caption) for name,caption in captions.items()}
thin['Co2Label']=outline((27,13),[
   [(7,1),(6,0),(2,0),(0,2),(0,9),(2,11),(6,11),(7,10)],
   [(12,0),(16,0),(18,2),(18,9),(16,11),(12,11),(10,9),(10,2),(12,0)],
   [(21,8),(22,7),(25,7),(26,8),(26,9),(22,12),(26,12)],
])
thin['PpmLabel']=outline((28,12),[
   [(0,2),(0,11)],[(0,4),(2,2),(5,2),(7,4),(7,7),(5,9),(2,9),(0,7)],
   [(10,2),(10,11)],[(10,4),(12,2),(15,2),(17,4),(17,7),(15,9),(12,9),(10,7)],
   [(20,2),(20,9)],[(20,4),(22,2),(23,2),(24,4),(24,9)],[(24,4),(26,2),(27,3),(27,9)],
])

def c_bytes(mask):
    raw=mask.convert('1',dither=Image.Dither.NONE).tobytes()
    assert Image.frombytes('1',mask.size,raw).convert('L').tobytes()==mask.tobytes()
    return ', '.join(f'0x{byte:02x}' for byte in raw)

def decl(name):
    mask = thin[name]
    return (f'constexpr int16_t {name}Width = {mask.width}, {name}Height = {mask.height};\n'
            f'static const uint8_t {name}[] PROGMEM = {{ {c_bytes(mask)} }};\n')

small_names=tuple(captions)[:8]

def labels_header():
    padded=[]
    for character in alphabet:
        cell=Image.new('L',(5,7))
        cell.paste(masks[character],(0,0))
        padded.append(f'    {{ {c_bytes(cell)} }},')
    return ('#pragma once\n\n#include <Arduino.h>\n\n'
            '// Native one-pixel display labels.\n'
            f'constexpr char statusAlphabet[] = "{alphabet}";\n'
            'constexpr int16_t statusTextWidth = 5, statusTextHeight = 7;\n'
            f'static const uint8_t statusText[{len(alphabet)}][7] PROGMEM = {{\n'
            +'\n'.join(padded)+'\n};\n'
            +'constexpr uint8_t statusTextAdvances[] = { '
            +', '.join(str(advances[character]) for character in alphabet)+' };\n\n'
            +'\n'.join(decl(name) for name in small_names))

