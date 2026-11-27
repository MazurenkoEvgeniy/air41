from pathlib import Path
import math

import air41_case as cad

# Raise the cutout by the print-fit correction. The estimated socket position is unchanged.
old_center = cad.USB_Z
socket_center = cad.PCB_SEAT - cad.USB_CENTER_ABOVE_PCB
cad.USB_Z = socket_center + 0.70
port_end = cad.ESP_X + cad.ESP_LENGTH
open_start = port_end - 1.80
nominal_width = cad.USB_ACCESS_WIDTH
opening_top = cad.USB_Z + cad.USB_ACCESS_HEIGHT / 2

def lowered_opening():
    y0 = cad.USB_Y - nominal_width / 2
    y1 = cad.USB_Y + nominal_width / 2
    # Continue below the front face to remove the lip on the plug approach.
    mouth = cad.round_rect(y0, -2.2, y1, opening_top, 1.0)
    through_wall = mouth.extrude(cad.WIDTH - open_start + 0.6).transform(
        ((0, 0, 1, open_start), (1, 0, 0, 0), (0, 1, 0, 0)))
    # Relieve the area under the connector shells without changing either board seat.
    under_board = cad.rounded_prism(port_end - 12.0, y0, 0.85,
                                    port_end + 0.30, y1, cad.PCB_SEAT + 0.12, 0.7)
    return cad.union(through_wall, under_board)

cad.usb_opening = lowered_opening
shell = cad.frame()

# Test against the actual mesh. The metal and plug rectangles are CAD gauges.
for y_offset in (-cad.ESP_PLAY, 0.0, cad.ESP_PLAY):
    low_y = cad.USB_Y + y_offset - cad.USB_PAIR_WIDTH / 2
    high_y = low_y + cad.USB_PAIR_WIDTH
    metal_gauge = cad.box(port_end - 9.0, low_y, socket_center - 1.65,
                          cad.WIDTH + 0.3, high_y, socket_center + 1.65)
    plug_gauge = cad.box(port_end - 0.9, cad.USB_Y + y_offset - 11.0, cad.USB_Z - 3.5,
                         cad.WIDTH + 0.7, cad.USB_Y + y_offset + 11.0, cad.USB_Z + 3.5)
    assert (metal_gauge ^ shell).volume() < 0.001, 'metal envelope'
    assert (plug_gauge ^ shell).volume() < 0.001, 'plug envelope'

pcb = cad.esp_blank()
for dz in (0.0, 0.5, 1.0, 3.0, 8.0, 12.0):
    assert (pcb.translate((0, 0, dz)) ^ shell).volume() < 0.001, 'PCB insertion'
# At rest the PCB is supported at both long edges and near the antenna end.
for x, y in ((cad.ESP_X + 12, cad.ESP_Y + 0.55),
             (port_end - 3, cad.ESP_Y + cad.ESP_WIDTH - 0.55),
             (cad.ANTENNA_X + 0.44, cad.ESP_Y + cad.ESP_WIDTH / 2)):
    check = cad.box(x - 0.15, y - 0.15, cad.PCB_SEAT - 0.08,
                    x + 0.15, y + 0.15, cad.PCB_SEAT)
    assert (check ^ shell).volume() > 0.004, 'PCB ledge'

x0, y0 = cad.ANTENNA_X - 2.2, cad.ESP_Y - 4.1
coupon = shell ^ cad.box(x0, y0, -0.1, cad.WIDTH + 0.2,
                         cad.ESP_Y + cad.ESP_WIDTH + 4.1,
                         old_center + cad.USB_ACCESS_HEIGHT / 2 + 1.8)
assert math.isclose(cad.USB_Z - socket_center, 0.70)
print(f'Cutout center {socket_center:.2f} → {cad.USB_Z:.2f} mm, upper edge {opening_top-0.7:.2f} → {opening_top:.2f} mm, width {nominal_width:g} mm.')
print('PCB support and insertion are clear. The lower edge is open.')
cad.save_model(Path('outputs'), 'air41-usb-fit-test-v7.stl', coupon.translate((-x0,-y0,0)))
