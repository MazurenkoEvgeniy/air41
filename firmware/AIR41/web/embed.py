from pathlib import Path
import gzip

source = Path(__file__).with_name('dashboard.html')
header = source.parent.parent / 'WebUI.h'
html = source.read_text(encoding='utf-8')
for tag, name, element in (
    ('<script src="shtrikh-theme.js"></script>', 'shtrikh-theme.js', 'script'),
    ('<link rel="stylesheet" href="shtrikh.css">', 'shtrikh.css', 'style'),
):
    if html.count(tag) != 1:
        raise ValueError(f'Expected one reference to {name} in {source.name}')
    asset = source.with_name(name).read_text(encoding='utf-8')
    html = html.replace(tag, f'<{element}>\n{asset}</{element}>')

document = html.encode('utf-8')
data = gzip.compress(document, mtime=0)
rows = [', '.join(f'0x{byte:02x}' for byte in data[start:start + 16])
        for start in range(0, len(data), 16)]
header.write_text('#pragma once\n\n#include <Arduino.h>\n\n'
                  '// Gzip-compressed dashboard. Regenerate with web/embed.py.\n'
                  'static const uint8_t WEB_UI[] PROGMEM = {\n    '
                  + ',\n    '.join(rows) + ',\n};\n')
print(f'{len(document)} HTML bytes → {len(data)} gzip bytes')
