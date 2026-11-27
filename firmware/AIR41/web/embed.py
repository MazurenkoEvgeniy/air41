from pathlib import Path
import gzip

source = Path(__file__).with_name('dashboard.html')
header = source.parent.parent / 'WebUI.h'
data = gzip.compress(source.read_bytes(), mtime=0)
rows = [', '.join(f'0x{byte:02x}' for byte in data[start:start + 16])
        for start in range(0, len(data), 16)]
header.write_text('#pragma once\n\n#include <Arduino.h>\n\n'
                  '// Gzip-compressed dashboard. Regenerate with web/embed.py.\n'
                  'static const uint8_t WEB_UI[] PROGMEM = {\n    '
                  + ',\n    '.join(rows) + ',\n};\n')
print(f'{source.stat().st_size} HTML bytes → {len(data)} gzip bytes')
