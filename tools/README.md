# Растры E-Paper

`render_display_assets.py` генерирует кириллические и числовые растры Nunito, а также QR-код открытой сети AIR41-SETUP. Для запуска нужны Python 3, Pillow, ReportLab и zxing-cpp.

```sh
python -m pip install Pillow reportlab zxing-cpp
python tools/render_display_assets.py
```

Скрипт проверяет читаемость QR и записывает `Co2Digits.h` и `SetupQR.h` в `firmware/AIR41`. Исходный шрифт хранится в `tools/fonts`. [Лицензия SIL OFL 1.1](fonts/OFL.txt) · [Проект Nunito](https://github.com/google/fonts/tree/main/ofl/nunito)
