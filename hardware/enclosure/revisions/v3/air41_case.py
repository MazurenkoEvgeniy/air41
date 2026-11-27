"""AIR 41 tall enclosure v3. Dimensions are in millimetres."""
from pathlib import Path
import math

import numpy as np
from manifold3d import CrossSection, Manifold, OpType
import trimesh

WIDTH, HEIGHT, DEPTH = 100.0, 82.0, 36.5
WALL, FRONT, LID = 1.8, 1.8, 1.8
OUTER_RADIUS, INNER_RADIUS = 6.0, 2.2
FACE_ROUNDOVER, BACK_ROUNDOVER, SEAM_BEVEL = 1.15, 0.75, 0.35
LID_RIM_HEIGHT, LID_RIM_CLEARANCE = 2.0, 0.25
LID_RIM_SIDE_WALL, LID_RIM_END_WALL = 1.20, 0.80
LID_TAB_X, LID_TAB_WIDTH = (18, 71), 10.50
LID_Z = DEPTH - LID

# The housing uses X across, Y up and Z from the face to the back.
DISPLAY_LENGTH, DISPLAY_HEIGHT, DISPLAY_PCB_THICKNESS = 91.80, 37.50, 1.70
GLASS_LENGTH, GLASS_HEIGHT, GLASS_STACK = 79.0, 36.7, 1.35
GLASS_FRONT_Z = FRONT + 0.25
DISPLAY_SEAT = GLASS_FRONT_Z + GLASS_STACK
DISPLAY_REAR_Z = DISPLAY_SEAT + DISPLAY_PCB_THICKNESS
DISPLAY_PIN_RADIUS, DISPLAY_LATCH_RADIUS = 1.27, 1.43
DISPLAY_LEFT = (WIDTH - DISPLAY_LENGTH) / 2
DISPLAY_TOP = HEIGHT - 5.25
DISPLAY_BOTTOM = DISPLAY_TOP - DISPLAY_HEIGHT
DISPLAY_CENTER_Y = (DISPLAY_TOP + DISPLAY_BOTTOM) / 2
HOLE_EDGE = 2.80
DISPLAY_CENTERS = [(x, y)
                   for x in (DISPLAY_LEFT + HOLE_EDGE, WIDTH - DISPLAY_LEFT - HOLE_EDGE)
                   for y in (DISPLAY_BOTTOM + HOLE_EDGE, DISPLAY_TOP - HOLE_EDGE)]
WINDOW_WIDTH, WINDOW_HEIGHT, WINDOW_RADIUS, WINDOW_CHAMFER = 68.0, 30.0, 0.85, 0.60
WINDOW_X = WIDTH / 2 - 3.05
DISPLAY_SEAT_PLAY = 0.35

# The shelf prints flat. In the case its local Y runs from the back toward the face.
SHELF_Y, SHELF_REAR_Z = 4.65, LID_Z - 0.20
CARRIER_THICKNESS, PCB_FLOOR, PCB_THICKNESS, PCB_PLAY = 1.60, 2.55, 1.60, 0.45
BOARD_TOP = SHELF_Y + PCB_FLOOR + PCB_THICKNESS
MIN_WIRE_CLEARANCE = 25.0
SHELF_MIN_X, SHELF_MAX_X = 2.95, WIDTH - 2.95
ESP_LENGTH, ESP_WIDTH = 57.0, 28.2
ANTENNA_LENGTH, ANTENNA_WIDTH = 6.2, 18.0
ESP_X, ESP_Y = WIDTH - WALL - 0.60 - ESP_LENGTH, 2.05
ANTENNA_X = ESP_X - ANTENNA_LENGTH
ANTENNA_Y = ESP_Y + (ESP_WIDTH - ANTENNA_WIDTH) / 2
SENSOR_LENGTH, SENSOR_WIDTH = 16.5, 25.7
SENSOR_X, SENSOR_Y = 13.50, 3.30
USB_PAIR_WIDTH, USB_ACCESS_WIDTH, USB_ACCESS_HEIGHT = 21.0, 23.0, 8.80
USB_CENTER_ABOVE_PCB = 1.70
USB_Y = BOARD_TOP + USB_CENTER_ABOVE_PCB
USB_Z = SHELF_REAR_Z - ESP_Y - ESP_WIDTH / 2


def box(x0, y0, z0, x1, y1, z1):
    return Manifold.cube((x1 - x0, y1 - y0, z1 - z0)).translate((x0, y0, z0))


def union(*pieces):
    return Manifold.batch_boolean(pieces, OpType.Add)


def subtract(solid, *cutters):
    return Manifold.batch_boolean((solid, *cutters), OpType.Subtract)


def round_rect(x0, y0, x1, y1, radius):
    corners = [
        (x1 - radius, y0 + radius, -90),
        (x1 - radius, y1 - radius, 0),
        (x0 + radius, y1 - radius, 90),
        (x0 + radius, y0 + radius, 180),
    ]
    return CrossSection([[
        (x + radius * math.cos(math.radians(deg + t * 7.5)),
         y + radius * math.sin(math.radians(deg + t * 7.5)))
        for x, y, deg in corners
        for t in range(13)
    ]])


def rounded_prism(x0, y0, z0, x1, y1, z1, radius):
    return round_rect(x0, y0, x1, y1, radius).extrude(z1 - z0).translate((0, 0, z0))


def case_profile(z0, z1, front_radius, seam_bevel):
    """Round the visible face and relieve the outside of the mating edge."""
    thickness = 0.02
    levels = [
        (z0 + front_radius * (1 - math.sin(angle)),
         front_radius * (1 - math.cos(angle)))
        for angle in (math.pi / 2, math.pi / 3, math.pi / 6, 0)
    ]
    # The quarter-round starts on the print bed and reaches the full outline at the shoulder.
    levels.extend(((z1 - seam_bevel - thickness, 0.0), (z1 - thickness, seam_bevel)))
    sections = [
        rounded_prism(inset, inset, z, WIDTH - inset, HEIGHT - inset,
                      z + thickness, OUTER_RADIUS - inset)
        for z, inset in levels
    ]
    return union(*(Manifold.batch_hull((a, b)) for a, b in zip(sections, sections[1:])))


def yz_prism(profile, x0, x1):
    """Extrude a cross-section drawn in the YZ plane along X."""
    return CrossSection([profile]).extrude(x1 - x0).transform(
        ((0, 0, 1, x0), (1, 0, 0, 0), (0, 1, 0, 0))
    )


def top_half(solid):
    return solid.mirror((0, 1, 0)).translate((0, HEIGHT, 0))


def cylinder(x, y, z, height, radius, top=-1.0):
    return Manifold.cylinder(height, radius, top, 48).translate((x, y, z))


def display_window():
    """The display-side opening stays fixed; only the outside edge is flared."""
    x0, x1 = WINDOW_X - WINDOW_WIDTH / 2, WINDOW_X + WINDOW_WIDTH / 2
    y0, y1 = DISPLAY_CENTER_Y - WINDOW_HEIGHT / 2, DISPLAY_CENTER_Y + WINDOW_HEIGHT / 2
    bore = rounded_prism(x0, y0, -0.50, x1, y1, FRONT + 0.55, WINDOW_RADIUS)
    extension = 0.12  # Continue the slope beyond the front face for the boolean.
    outset = WINDOW_CHAMFER + extension
    mouth = rounded_prism(x0 - outset, y0 - outset, -2 * extension,
                          x1 + outset, y1 + outset, -extension,
                          WINDOW_RADIUS + outset)
    throat = rounded_prism(x0, y0, WINDOW_CHAMFER - 0.06,
                           x1, y1, WINDOW_CHAMFER, WINDOW_RADIUS)
    bevel = Manifold.batch_hull([mouth, throat])
    return union(bore, bevel)


def lid_rim():
    # The rim indexes the lid against the inside of the housing.
    inset = WALL + LID_RIM_CLEARANCE
    z = LID + LID_RIM_HEIGHT
    outside = rounded_prism(inset, inset, LID - 0.12, WIDTH - inset,
                            HEIGHT - inset, z, INNER_RADIUS - LID_RIM_CLEARANCE)
    opening = rounded_prism(
        inset + LID_RIM_END_WALL, inset + LID_RIM_SIDE_WALL, LID - 0.24,
        WIDTH - inset - LID_RIM_END_WALL, HEIGHT - inset - LID_RIM_SIDE_WALL,
        z + 0.20, 0.8
    )
    # Leave the existing snap clips free to flex across their full depth.
    gaps = [
        box(x - 0.65, inset - 0.40, LID - 0.24, x + LID_TAB_WIDTH + 0.65,
            inset + LID_RIM_SIDE_WALL + 0.40, z + 0.20)
        for x in LID_TAB_X
    ]
    return subtract(outside, opening, *gaps, *(top_half(gap) for gap in gaps))


def rear_lid():
    # Lid is modeled in printing orientation, outer face on the bed.
    plate = case_profile(0, LID, BACK_ROUNDOVER, SEAM_BEVEL)
    tabs = []
    for x in LID_TAB_X:
        body = box(x, WALL + 0.22, LID - 0.12, x + LID_TAB_WIDTH, WALL + 1.55, LID + 6.0)
        catch = yz_prism([
            (WALL + 0.45, LID + 2.9), (WALL + 0.22, LID + 2.9),
            (WALL - 0.48, LID + 3.45), (WALL - 0.48, LID + 4.15),
            (WALL + 0.24, LID + 5.15), (WALL + 0.45, LID + 5.15),
        ][::-1], x + 1.2, x + 9.3)
        tabs.append(union(body, catch))
    return union(plate, lid_rim(), *tabs, *(top_half(p) for p in tabs))


def track(x0, x1, inside_y):
    """Lower edge channel opening towards larger Y. PCB seats above the spine."""
    y = inside_y
    return yz_prism([
        (y - PCB_PLAY / 2 - 1.55, CARRIER_THICKNESS - 0.15),
        (y + 0.78, CARRIER_THICKNESS - 0.15),
        (y + 0.78, PCB_FLOOR),
        (y - PCB_PLAY / 2, PCB_FLOOR),
        (y - PCB_PLAY / 2, PCB_FLOOR + PCB_THICKNESS + PCB_PLAY),
        (y + 0.42, PCB_FLOOR + PCB_THICKNESS + PCB_PLAY + 0.36),
        (y + 0.42, PCB_FLOOR + PCB_THICKNESS + PCB_PLAY + 1.05),
        (y - PCB_PLAY / 2 - 1.55, PCB_FLOOR + PCB_THICKNESS + PCB_PLAY + 1.05),
    ], x0, x1)


def board_tracks(x0, x1, y0, width):
    low = track(x0, x1, y0)
    upper = low.mirror((0, 1, 0)).translate((0, 2 * y0 + width, 0))
    return low, upper


def screen_clips():
    # Open collars can flex over the tapered pin, and print flat.
    collar = subtract(cylinder(3.3, 3.3, 0, 0.90, 2.50),
                      cylinder(3.3, 3.3, -0.20, 1.30, 1.34),
                      box(3.3, 2.65, -0.20, 6.2, 3.95, 1.2))
    return union(*(collar.translate((i * 8, 0, 0)) for i in range(4)))


def mesh_from_solid(solid):
    assert not solid.is_empty()
    data = solid.to_mesh()
    return trimesh.Trimesh(vertices=np.asarray(data.vert_properties[:, :3]),
                           faces=data.tri_verts, process=True)


def save_model(out, name, solid, expected_bodies=1):
    mesh = mesh_from_solid(solid)
    assert mesh.is_watertight and mesh.is_winding_consistent, name
    body_count = len(solid.decompose())
    assert body_count == expected_bodies and mesh.volume > 0, (name, body_count)
    assert mesh.bounds[0][2] >= -1e-5, name
    mesh.export(out / name)
    print(f"{name}: {mesh.extents.round(2)} mm, {body_count} bodies, "
          f"{len(mesh.faces)} triangles, {mesh.volume / 1000:.2f} cm³")


def installed_shelf(solid, offset=0):
    return solid.rotate((-90, 0, 0)).translate((0, SHELF_Y, SHELF_REAR_Z + offset))


def board_blank(x, y, length, width):
    return box(x, y, PCB_FLOOR, x + length, y + width, PCB_FLOOR + PCB_THICKNESS)


def esp_blank():
    return union(board_blank(ESP_X, ESP_Y, ESP_LENGTH, ESP_WIDTH),
                 board_blank(ANTENNA_X, ANTENNA_Y, ANTENNA_LENGTH, ANTENNA_WIDTH))


def carrier():
    base = rounded_prism(SHELF_MIN_X, 0.35, 0, SHELF_MAX_X,
                         32.15, CARRIER_THICKNESS, 0.65)
    openings = [
        rounded_prism(ESP_X + 2.5, ESP_Y + 2.5, -0.1, WIDTH - 5,
                      ESP_Y + ESP_WIDTH - 2.5, CARRIER_THICKNESS + 0.2, 1.1),
        rounded_prism(ANTENNA_X - 0.7, ANTENNA_Y - 0.7, -0.1, ESP_X + 3.5,
                      ANTENNA_Y + ANTENNA_WIDTH + 0.7, CARRIER_THICKNESS + 0.2, 0.65),
        rounded_prism(SENSOR_X + 1.2, SENSOR_Y + 2.5, -0.1,
                      SENSOR_X + SENSOR_LENGTH - 1.3, SENSOR_Y + SENSOR_WIDTH - 2.5,
                      CARRIER_THICKNESS + 0.2, 0.8),
    ]
    tracks = [
        *board_tracks(ESP_X + 0.2, WIDTH - 4.5, ESP_Y, ESP_WIDTH),
        *board_tracks(SENSOR_X - 0.1, SENSOR_X + SENSOR_LENGTH + 0.3, SENSOR_Y, SENSOR_WIDTH),
    ]
    stops = [
        box(ESP_X - 1.1, ESP_Y + 1.2, CARRIER_THICKNESS - 0.12,
            ESP_X - 0.25, ANTENNA_Y - 0.85, PCB_FLOOR + PCB_THICKNESS),
        box(ESP_X - 1.1, ANTENNA_Y + ANTENNA_WIDTH + 0.85, CARRIER_THICKNESS - 0.12,
            ESP_X - 0.25, ESP_Y + ESP_WIDTH - 1.2, PCB_FLOOR + PCB_THICKNESS),
        box(SENSOR_X + SENSOR_LENGTH + 0.22, SENSOR_Y + 1.3, CARRIER_THICKNESS - 0.12,
            SENSOR_X + SENSOR_LENGTH + 1.0, SENSOR_Y + SENSOR_WIDTH - 1.3,
            PCB_FLOOR + PCB_THICKNESS),
    ]
    return union(subtract(base, *openings), *tracks, *stops)


def shelf_guides():
    pieces = []
    # The shelf enters from the back. The lower strips support its edges.
    for x0, x1 in ((WALL - 0.20, 5.25), (WIDTH - 5.25, WIDTH - WALL + 0.20)):
        pieces.append(box(x0, WALL - 0.2, 3.0, x1, SHELF_Y, LID_Z - LID_RIM_HEIGHT - 0.25))
        guide_x = (x0, x0 + 2.65) if x0 < WIDTH / 2 else (x1 - 2.65, x1)
        pieces.append(box(guide_x[0], SHELF_Y + CARRIER_THICKNESS + 0.24, 3.0,
                          guide_x[1], SHELF_Y + CARRIER_THICKNESS + 0.95, LID_Z - LID_RIM_HEIGHT - 0.25))
    # The shelf front edge and the lid pads set its depth.
    for x0 in (9, 84):
        pieces.append(box(x0, WALL - 0.2, FRONT - 0.12, x0 + 7,
                          SHELF_Y + 1.15, 2.06))
    return pieces


def frame():
    body = case_profile(0, LID_Z, FACE_ROUNDOVER, SEAM_BEVEL)
    cavity = rounded_prism(WALL, WALL, DISPLAY_SEAT + 1.10, WIDTH - WALL,
                           HEIGHT - WALL, LID_Z + 1, INNER_RADIUS)
    # The lower facade is thinner and has no display seat.
    lower_cavity = rounded_prism(WALL, WALL, FRONT, WIDTH - WALL,
                                 DISPLAY_BOTTOM - 1.3, DISPLAY_SEAT + 1.3, 1.1)
    pocket = rounded_prism(DISPLAY_LEFT - DISPLAY_SEAT_PLAY, DISPLAY_BOTTOM - DISPLAY_SEAT_PLAY,
                           DISPLAY_SEAT, WIDTH - DISPLAY_LEFT + DISPLAY_SEAT_PLAY,
                           DISPLAY_TOP + DISPLAY_SEAT_PLAY, DISPLAY_SEAT + 1.55, 0.9)
    glass = rounded_prism((WIDTH - GLASS_LENGTH) / 2 - 0.5,
                          DISPLAY_CENTER_Y - GLASS_HEIGHT / 2 - 0.25, FRONT,
                          (WIDTH + GLASS_LENGTH) / 2 + 0.5,
                          DISPLAY_CENTER_Y + GLASS_HEIGHT / 2 + 0.25, DISPLAY_SEAT + 0.2, 0.6)
    reliefs = [box(x - 0.45, WALL - 0.85, LID_Z - 5.2, x + 11.05,
                    WALL + 0.3, LID_Z - 2.55) for x in LID_TAB_X]
    release = box(45, -0.3, LID_Z - 2.1, 55, WALL + 0.35, LID_Z + 0.5)
    vents = [
        round_rect(y - 1.05, 8, y + 1.05, 28.5, 1.05)
        .extrude(WALL + 0.8)
        .transform(((0, 0, 1, -0.4), (1, 0, 0, 0), (0, 1, 0, 0)))
        for y in (12.5, 16.6, 20.7, 24.8, 28.9)
    ]
    usb = round_rect(USB_Y - USB_ACCESS_HEIGHT / 2, USB_Z - USB_ACCESS_WIDTH / 2,
                     USB_Y + USB_ACCESS_HEIGHT / 2, USB_Z + USB_ACCESS_WIDTH / 2, 1.0)
    usb = usb.extrude(WALL + 0.85).transform(
        ((0, 0, 1, WIDTH - WALL - 0.34), (1, 0, 0, 0), (0, 1, 0, 0)))
    body = subtract(body, cavity, lower_cavity, pocket, glass, display_window(), usb, release,
                    *vents, *reliefs, *(top_half(p) for p in reliefs))
    pins = []
    for x, y in DISPLAY_CENTERS:
        pins.extend([
            cylinder(x, y, DISPLAY_SEAT - 0.17, 3.02, DISPLAY_PIN_RADIUS),
            cylinder(x, y, DISPLAY_SEAT + 2.76, 0.32, DISPLAY_PIN_RADIUS, DISPLAY_LATCH_RADIUS),
            cylinder(x, y, DISPLAY_SEAT + 3.08, 0.67, DISPLAY_LATCH_RADIUS, 1.02),
        ])
    # The side at the USB end is open above the lower shelf guide.
    guides = shelf_guides()
    return subtract(union(body, *pins, *guides), usb)


def back_cover():
    # The pads leave 0.25 mm at the rear edge of the sliding shelf.
    stops = [box(x, HEIGHT - SHELF_Y - CARRIER_THICKNESS,
                 LID - 0.12, x + 7, HEIGHT - SHELF_Y + 0.15, LID + 0.30)
             for x in (9, 84)]
    # Closing the cover traps the SCD41 between this finger and the rail stop.
    sensor_stop = box(SENSOR_X - 2.0, HEIGHT - BOARD_TOP + 0.18, LID - 0.12,
                      SENSOR_X - 0.24, HEIGHT - SHELF_Y - PCB_FLOOR + 0.42,
                      LID + SENSOR_Y + 1.0)
    return union(rear_lid(), *stops, sensor_stop)


def verify_fit(shell, tray, lid):
    installed = installed_shelf(tray)
    lid_installed = lid.rotate((180, 0, 0)).translate((0, HEIGHT, DEPTH))
    display = box(DISPLAY_LEFT, DISPLAY_BOTTOM, DISPLAY_SEAT, WIDTH - DISPLAY_LEFT,
                  DISPLAY_TOP, DISPLAY_REAR_Z)
    glass = box((WIDTH - GLASS_LENGTH) / 2, DISPLAY_CENTER_Y - GLASS_HEIGHT / 2, GLASS_FRONT_Z,
                (WIDTH + GLASS_LENGTH) / 2, DISPLAY_CENTER_Y + GLASS_HEIGHT / 2, DISPLAY_SEAT)
    display_entry = box(DISPLAY_LEFT, DISPLAY_BOTTOM, DISPLAY_SEAT, WIDTH - DISPLAY_LEFT,
                        DISPLAY_TOP, LID_Z + 0.5)
    for x, y in DISPLAY_CENTERS:
        bore = cylinder(x, y, DISPLAY_SEAT - 0.3, LID_Z + 1, 1.6)
        display -= bore
        display_entry -= bore
    esp = esp_blank()
    sensor = board_blank(SENSOR_X, SENSOR_Y, SENSOR_LENGTH, SENSOR_WIDTH)
    pcb_installed = installed_shelf(union(esp, sensor))
    for label, a, b in (
        ('display entry', display_entry, shell), ('display and carrier', display, installed),
        ('glass and frame', glass, shell),
        ('shelf and shell', installed, shell), ('shelf and lid', installed, lid_installed),
        ('lid and shell', lid_installed, shell), ('PCBs and carrier', union(esp, sensor), tray),
        ('PCBs and shell', pcb_installed, shell), ('PCBs and lid', pcb_installed, lid_installed),
    ):
        overlap = (a ^ b).volume()
        assert overlap < 0.025, (label, overlap)
    assert (installed_shelf(sensor.translate((-0.65, 0, 0))) ^ lid_installed).volume() > 0.10, (
        'lid finger does not retain SCD41')
    assembly = union(tray, esp, sensor)
    for offset in np.arange(0, DEPTH, 0.5):
        overlap = (installed_shelf(assembly, offset) ^ shell).volume()
        assert overlap < 0.025, ('shelf insertion', offset, overlap)
    for name, entry in (
        ('ESP32', union(esp, board_blank(ESP_X, ESP_Y, WIDTH, ESP_WIDTH),
                        board_blank(ANTENNA_X, ANTENNA_Y, WIDTH, ANTENNA_WIDTH))),
        ('SCD41', board_blank(-SENSOR_LENGTH, SENSOR_Y, 2 * SENSOR_LENGTH + SENSOR_X, SENSOR_WIDTH)),
    ):
        assert (entry ^ tray).volume() < 0.025, name
    connector_group = box(WIDTH - WALL - 0.2, USB_Y - 1.65, USB_Z - USB_PAIR_WIDTH / 2,
                          WIDTH + 1, USB_Y + 1.65, USB_Z + USB_PAIR_WIDTH / 2)
    assert (connector_group ^ shell).volume() < 0.025, 'USB opening'
    for x, y, length, width in ((ESP_X, ESP_Y, ESP_LENGTH, ESP_WIDTH),
                                (SENSOR_X, SENSOR_Y, SENSOR_LENGTH, SENSOR_WIDTH)):
        wire_space = box(x, y, PCB_FLOOR + PCB_THICKNESS, x + length, y + width,
                         PCB_FLOOR + PCB_THICKNESS + MIN_WIRE_CLEARANCE)
        for enclosure in (shell, display, lid_installed):
            assert (installed_shelf(wire_space) ^ enclosure).volume() < 0.025, 'wire clearance'
    print(f'Dimensions {WIDTH:g} × {HEIGHT:g} × {DEPTH:g} mm')
    print(f'PCB top to bottom of the display: {DISPLAY_BOTTOM - BOARD_TOP:.2f} mm')
    print(f'Clear wire space above the boards: {MIN_WIRE_CLEARANCE:.2f} mm')
    print('Nominal PCB, USB, display and installed shelf clearances verified.')


if __name__ == '__main__':
    output = Path(__file__).resolve().parent
    shell, shelf, lid = frame(), carrier(), back_cover()
    verify_fit(shell, shelf, lid)
    save_model(output, '01_front-shell.stl', shell)
    save_model(output, '02_shelf.stl', shelf)
    save_model(output, '03_back-lid.stl', lid)
    save_model(output, '04_display-clips-4x.stl', screen_clips(), 4)
