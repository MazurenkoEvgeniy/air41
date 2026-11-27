"""AIR 41 front-panel enclosure v11. Dimensions are in millimetres."""
from pathlib import Path
import math

import numpy as np
from manifold3d import CrossSection, Manifold, OpType
import trimesh

ESP_DEPTH_SHIFT = 3.00
WIDTH, HEIGHT, DEPTH = 100.0, 86.0, 36.50
WALL, FRONT, LID = 1.8, 1.8, 1.8
OUTER_RADIUS, INNER_RADIUS = 6.0, 2.2
FACE_ROUNDOVER, BACK_ROUNDOVER, SEAM_BEVEL = 1.15, 0.75, 0.35
LID_RIM_HEIGHT, LID_RIM_CLEARANCE = 4.2, 0.22
LID_RIM_SIDE_WALL, LID_RIM_END_WALL = 1.20, 0.80
LID_PRESS = 0.20
LID_Z = DEPTH - LID

# The housing uses X across, Y up and Z from the face to the back.
DISPLAY_LENGTH, DISPLAY_HEIGHT, DISPLAY_PCB_THICKNESS = 91.80, 37.50, 1.70
GLASS_LENGTH, GLASS_HEIGHT, GLASS_STACK = 79.0, 36.7, 1.35
GLASS_FRONT_Z = FRONT + 0.25
DISPLAY_SEAT = GLASS_FRONT_Z + GLASS_STACK
DISPLAY_REAR_Z = DISPLAY_SEAT + DISPLAY_PCB_THICKNESS
DISPLAY_PIN_RADIUS, DISPLAY_LATCH_RADIUS = 1.27, 1.43
DISPLAY_LEFT = (WIDTH - DISPLAY_LENGTH) / 2
DISPLAY_TOP = HEIGHT - 7.50
DISPLAY_BOTTOM = DISPLAY_TOP - DISPLAY_HEIGHT
DISPLAY_CENTER_Y = (DISPLAY_TOP + DISPLAY_BOTTOM) / 2
HOLE_EDGE = 2.80
DISPLAY_CENTERS = [(x, y)
                   for x in (DISPLAY_LEFT + HOLE_EDGE, WIDTH - DISPLAY_LEFT - HOLE_EDGE)
                   for y in (DISPLAY_BOTTOM + HOLE_EDGE, DISPLAY_TOP - HOLE_EDGE)]
WINDOW_WIDTH, WINDOW_HEIGHT, WINDOW_RADIUS, WINDOW_CHAMFER = 68.0, 30.0, 0.85, 0.60
WINDOW_X = WIDTH / 2 - 3.05
DISPLAY_SEAT_PLAY = 0.35

# ESP32 sits flat. SCD41 loads onto its edge from the rear.
PCB_SEAT, PCB_THICKNESS = 5.0 + ESP_DEPTH_SHIFT, 1.6
BOARD_TOP = PCB_SEAT + PCB_THICKNESS
MIN_WIRE_CLEARANCE = 25.0
ESP_PLAY = 0.15
SENSOR_PLAY = 0.18
ESP_LENGTH, ESP_WIDTH = 57.0, 28.2
ANTENNA_LENGTH, ANTENNA_WIDTH = 6.2, 18.0
ESP_X, ESP_Y = WIDTH - WALL - 0.65 - ESP_LENGTH, 7.20
ANTENNA_X = ESP_X - ANTENNA_LENGTH
ANTENNA_Y = ESP_Y + (ESP_WIDTH - ANTENNA_WIDTH) / 2
SENSOR_LENGTH, SENSOR_WIDTH = 16.5, 25.7
SENSOR_X, SENSOR_Z = 11.00, 8.40
SENSOR_Y = ESP_Y + (ESP_WIDTH - SENSOR_WIDTH) / 2
ANTENNA_TAB_X = ANTENNA_X - 2.85
USB_PAIR_WIDTH, USB_ACCESS_WIDTH, USB_ACCESS_HEIGHT = 21.0, 23.0, 8.80
USB_Y = ESP_Y + ESP_WIDTH / 2
USB_SOCKET_Z = PCB_SEAT - 1.70
USB_CUTOUT_RISE = 2.00
USB_OPENING_BOTTOM = FRONT + 0.05
USB_OPENING_TOP = USB_SOCKET_Z + USB_CUTOUT_RISE + USB_ACCESS_HEIGHT / 2
USB_TAB_Z = USB_OPENING_TOP + 0.60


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


def rim_springs(compressed=False):
    """Free-standing tongues on the lid, with ramped friction pads."""
    pressure = 0.0 if compressed else LID_PRESS
    foot, root, top = LID - 0.12, LID + 0.32, LID + LID_RIM_HEIGHT
    profile = [
        (WALL + 0.37, foot), (WALL + 1.27, foot),
        (WALL + 1.24, root), (WALL + 1.20, top),
        (WALL + 0.28, top), (WALL - pressure, top - 0.88),
        (WALL - pressure, top - 1.50), (WALL + 0.37, top - 2.10),
    ]
    spring = yz_prism(profile, -3.75, 3.75)
    slot = box(-4.40, WALL - 0.38, LID - 0.24, 4.40, WALL + 2.0, top + 0.20)
    sides = [(x, 0, 0) for x in (24, 72)]
    springs, slots = [], []
    for x, y, z in sides:
        lower_spring = spring.translate((x, y, z))
        lower_slot = slot.translate((x, y, z))
        springs.extend([lower_spring, top_half(lower_spring)])
        slots.extend([lower_slot, top_half(lower_slot)])
    for angle, x in ((-90, 0), (90, WIDTH)):
        springs.append(spring.rotate((0, 0, angle)).translate((x, HEIGHT / 2, 0)))
        slots.append(slot.rotate((0, 0, angle)).translate((x, HEIGHT / 2, 0)))
    return springs, slots


def lid_rim(compressed=False):
    inset = WALL + LID_RIM_CLEARANCE
    z = LID + LID_RIM_HEIGHT
    outside = rounded_prism(inset, inset, LID - 0.12, WIDTH - inset,
                            HEIGHT - inset, z, INNER_RADIUS - LID_RIM_CLEARANCE)
    opening = rounded_prism(
        inset + LID_RIM_END_WALL, inset + LID_RIM_SIDE_WALL, LID - 0.24,
        WIDTH - inset - LID_RIM_END_WALL, HEIGHT - inset - LID_RIM_SIDE_WALL,
        z + 0.20, 0.8
    )
    usb_relief = box(WIDTH - inset - 1.15, HEIGHT - ESP_Y - ESP_WIDTH - 0.30, LID - 0.24,
                     WIDTH - inset + 0.30, HEIGHT - ESP_Y + 0.30, z + 0.20)
    springs, slots = rim_springs(compressed)
    return union(subtract(outside, opening, usb_relief, *slots), *springs)


def rear_lid(compressed=False):
    plate = case_profile(0, LID, BACK_ROUNDOVER, SEAM_BEVEL)
    return union(plate, lid_rim(compressed))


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


def board_blank(x, y, length, width):
    return box(x, y, PCB_SEAT, x + length, y + width, BOARD_TOP)


def esp_blank():
    return union(board_blank(ESP_X, ESP_Y, ESP_LENGTH, ESP_WIDTH),
                 board_blank(ANTENNA_X, ANTENNA_Y, ANTENNA_LENGTH, ANTENNA_WIDTH))


def module_pin(x, y):
    root = cylinder(x, y, FRONT - 0.12, BOARD_TOP + 0.44 - (FRONT - 0.12), 1.27)
    flare = cylinder(x, y, BOARD_TOP + 0.37, 0.32, 1.27, 1.43)
    tip = cylinder(x, y, BOARD_TOP + 0.68, 0.55, 1.43, 1.03)
    return union(root, flare, tip)


def antenna_tab():
    collar = cylinder(0, 0, 0, 0.96, 2.20)
    paddle = box(-1.52, 1.0, 0, 1.52, 3.35, 0.96)
    return subtract(union(collar, paddle), cylinder(0, 0, -0.15, 1.30, 1.34),
                    box(-0.62, -2.50, -0.15, 0.62, -0.90, 1.15))


def installed_antenna_tab():
    return antenna_tab().rotate((0, 0, -90)).translate((ANTENNA_TAB_X, USB_Y, BOARD_TOP + 0.05))


def usb_tab_socket():
    return box(WIDTH - 2.3, USB_Y - 2.05, USB_TAB_Z,
               WIDTH - 0.82, USB_Y + 2.05, USB_TAB_Z + 2.20)


def installed_usb_tab():
    # The short keyed stem presses into a socket in the wall above the ports.
    return union(
        box(ESP_X + ESP_LENGTH - 0.74, USB_Y - 1.82, USB_TAB_Z + 0.15,
            WIDTH - 1.00, USB_Y + 1.82, USB_TAB_Z + 2.05),
        box(ESP_X + ESP_LENGTH - 0.74, USB_Y - 1.82, BOARD_TOP + 0.05,
            ESP_X + ESP_LENGTH - 0.06, USB_Y + 1.82, USB_TAB_Z + 0.80),
        box(WIDTH - 1.75, USB_Y - 1.82, USB_TAB_Z + 1.95,
            WIDTH - 1.24, USB_Y + 1.82, USB_TAB_Z + 2.25),
    )


def esp_outline(z0, z1, clearance):
    return union(
        box(ESP_X - clearance, ESP_Y - clearance, z0, ESP_X + ESP_LENGTH + clearance,
            ESP_Y + ESP_WIDTH + clearance, z1),
        box(ANTENNA_X - clearance, ANTENNA_Y - clearance, z0, ESP_X + 0.65,
            ANTENNA_Y + ANTENNA_WIDTH + clearance, z1),
    )


def esp_pocket():
    rim = esp_outline(FRONT - 0.12, BOARD_TOP, 1.55)
    seat = esp_outline(PCB_SEAT, BOARD_TOP + 0.2, ESP_PLAY)
    # Leave relief under the main PCB and the antenna for solder joints.
    relief = union(
        box(ESP_X + 1.1, ESP_Y + 1.35, FRONT - 0.02, ESP_X + ESP_LENGTH - 1.1,
            ESP_Y + ESP_WIDTH - 1.35, PCB_SEAT + 0.12),
        box(ANTENNA_X + 0.9, ANTENNA_Y + 0.85, FRONT - 0.02, ESP_X + 2.0,
            ANTENNA_Y + ANTENNA_WIDTH - 0.85, PCB_SEAT + 0.12),
    )
    mouths = []
    for x, y, length, width in (
        (ESP_X, ESP_Y, ESP_LENGTH, ESP_WIDTH),
        (ANTENNA_X, ANTENNA_Y, ANTENNA_LENGTH + 0.65, ANTENNA_WIDTH),
    ):
        lead = 0.40
        mouths.append(Manifold.batch_hull([
            box(x - ESP_PLAY, y - ESP_PLAY, BOARD_TOP - 0.36,
                x + length + ESP_PLAY, y + width + ESP_PLAY, BOARD_TOP - 0.34),
            box(x - lead, y - lead, BOARD_TOP - 0.02,
                x + length + lead, y + width + lead, BOARD_TOP + 0.12),
        ]))
    return subtract(rim, seat, relief, *mouths)


def sensor_blank():
    return box(SENSOR_X, SENSOR_Y, SENSOR_Z, SENSOR_X + PCB_THICKNESS,
               SENSOR_Y + SENSOR_WIDTH, SENSOR_Z + SENSOR_LENGTH)


def sensor_rails():
    x, y = SENSOR_X, SENSOR_Y
    end = SENSOR_Z + SENSOR_LENGTH + 1.0
    low = box(x - 1.7, y - 2.0, FRONT - 0.12,
              x + PCB_THICKNESS + 1.6, y + 0.83, end)
    slot = box(x - SENSOR_PLAY, y - 0.20, SENSOR_Z, x + PCB_THICKNESS + SENSOR_PLAY,
               y + 1.0, end + 0.20)
    guide = subtract(low, slot)
    return union(guide, guide.mirror((0, 1, 0)).translate((0, 2 * y + SENSOR_WIDTH, 0)))


def sensor_cover(compressed=False):
    # These pads stop the bare PCB edges from sliding out with the cover closed.
    stop_depth = LID_Z - (SENSOR_Z + SENSOR_LENGTH + 0.45)
    pads = [box(SENSOR_X - 0.45, HEIGHT - edge - 0.65, LID - 0.14,
                SENSOR_X + PCB_THICKNESS + 0.8, HEIGHT - edge + 0.65, LID + stop_depth)
            for edge in (SENSOR_Y + 1.85, SENSOR_Y + SENSOR_WIDTH - 1.85)]
    return union(rear_lid(compressed), *pads)


def usb_opening():
    """Recess the USB opening behind the full front wall."""
    y0 = USB_Y - USB_ACCESS_WIDTH / 2
    y1 = USB_Y + USB_ACCESS_WIDTH / 2
    port_end = ESP_X + ESP_LENGTH
    open_start = port_end - 1.80
    mouth = round_rect(y0, USB_OPENING_BOTTOM, y1, USB_OPENING_TOP, 1.0)
    through_wall = mouth.extrude(WIDTH - open_start + 0.6).transform(
        ((0, 0, 1, open_start), (1, 0, 0, 0), (0, 1, 0, 0)))
    under_board = rounded_prism(port_end - 12.0, y0, 0.85 + ESP_DEPTH_SHIFT,
                                 port_end + 0.30, y1, PCB_SEAT + 0.12, 0.7)
    return union(through_wall, under_board)


def frame():
    body = case_profile(0, LID_Z, FACE_ROUNDOVER, SEAM_BEVEL)
    cavity = rounded_prism(WALL, WALL, DISPLAY_SEAT + 1.10, WIDTH - WALL,
                           HEIGHT - WALL, LID_Z + 1, INNER_RADIUS)
    lower_cavity = rounded_prism(WALL, WALL, FRONT, WIDTH - WALL, DISPLAY_BOTTOM - 1.3,
                                 DISPLAY_SEAT + 1.30, 1.1)
    display_pocket = rounded_prism(DISPLAY_LEFT - DISPLAY_SEAT_PLAY, DISPLAY_BOTTOM - DISPLAY_SEAT_PLAY,
                                   DISPLAY_SEAT, WIDTH - DISPLAY_LEFT + DISPLAY_SEAT_PLAY,
                                   DISPLAY_TOP + DISPLAY_SEAT_PLAY, DISPLAY_SEAT + 1.55, 0.9)
    glass_pocket = rounded_prism((WIDTH - GLASS_LENGTH) / 2 - 0.5,
                                 DISPLAY_CENTER_Y - GLASS_HEIGHT / 2 - 0.25, FRONT,
                                 (WIDTH + GLASS_LENGTH) / 2 + 0.5,
                                 DISPLAY_CENTER_Y + GLASS_HEIGHT / 2 + 0.25, DISPLAY_SEAT + 0.2, 0.6)
    release = box(45, -0.3, LID_Z - 2.1, 55, WALL + 0.35, LID_Z + 0.5)
    vents = [
        round_rect(y - 1.05, 9, y + 1.05, 26, 1.05)
        .extrude(WALL + 0.8)
        .transform(((0, 0, 1, -0.4), (1, 0, 0, 0), (0, 1, 0, 0)))
        for y in (12.5, 16.6, 20.7, 24.8, 28.9)
    ]
    body = subtract(body, cavity, lower_cavity, display_pocket, glass_pocket,
                    display_window(), usb_opening(), release, *vents, usb_tab_socket())
    display_pins = []
    for x, y in DISPLAY_CENTERS:
        display_pins.extend([
            cylinder(x, y, DISPLAY_SEAT - 0.17, 3.02, DISPLAY_PIN_RADIUS),
            cylinder(x, y, DISPLAY_SEAT + 2.76, 0.32, DISPLAY_PIN_RADIUS, DISPLAY_LATCH_RADIUS),
            cylinder(x, y, DISPLAY_SEAT + 3.08, 0.67, DISPLAY_LATCH_RADIUS, 1.02),
        ])
    return subtract(union(body, *display_pins, esp_pocket(), sensor_rails(),
                          module_pin(ANTENNA_TAB_X, USB_Y)), usb_opening())

def verify_fit(shell, lid):
    lid_installed = lid.rotate((180, 0, 0)).translate((0, HEIGHT, DEPTH))
    compressed = sensor_cover(compressed=True).rotate((180, 0, 0)).translate((0, HEIGHT, DEPTH))
    assert (shell ^ compressed).volume() < 0.025, 'lid fit with flexed ribs'
    springs, _ = rim_springs()
    total_contact = 0.0
    for spring in springs:
        installed = spring.rotate((180, 0, 0)).translate((0, HEIGHT, DEPTH))
        contact = (shell ^ installed).volume()
        assert 0.25 < contact < 3.0, ('lid friction rib', contact)
        total_contact += contact
    assert abs((shell ^ lid_installed).volume() - total_contact) < 0.025, 'lid rubs outside ribs'
    glass = box((WIDTH - GLASS_LENGTH) / 2, DISPLAY_CENTER_Y - GLASS_HEIGHT / 2, GLASS_FRONT_Z,
                (WIDTH + GLASS_LENGTH) / 2, DISPLAY_CENTER_Y + GLASS_HEIGHT / 2, DISPLAY_SEAT)
    assert (glass ^ shell).volume() < 0.025, 'glass fit'
    display_entry = box(DISPLAY_LEFT, DISPLAY_BOTTOM, DISPLAY_SEAT, WIDTH - DISPLAY_LEFT,
                        DISPLAY_TOP, LID_Z + 0.5)
    for x, y in DISPLAY_CENTERS:
        display_entry -= cylinder(x, y, DISPLAY_SEAT - 0.3, LID_Z + 1, 1.6)
    assert (display_entry ^ shell).volume() < 0.025, 'display insertion'
    esp, sensor = esp_blank(), sensor_blank()
    for name, blank, shape in (
        ('ESP32', esp, shell),
        ('SCD41', sensor, shell),
        ('SCD41 body envelope', box(SENSOR_X - 6.5, SENSOR_Y + 2.0, SENSOR_Z + 1.0,
                                    SENSOR_X, SENSOR_Y + SENSOR_WIDTH - 2.0,
                                    SENSOR_Z + SENSOR_LENGTH - 1.0), shell),
    ):
        for dz in np.arange(0, LID_Z, 0.50):
            overlap = (blank.translate((0, 0, dz)) ^ shape).volume()
            assert overlap < 0.025, (name, 'insertion', dz, overlap)
    assert (sensor ^ lid_installed).volume() < 0.025, 'SCD41 and cover'
    assert (sensor.translate((0, 0, 0.75)) ^ lid_installed).volume() > 0.10, 'SCD41 rear stop'
    for axis in ((0.35, 0, 0), (-0.35, 0, 0), (0, 0.35, 0), (0, -0.35, 0)):
        assert (esp.translate(axis) ^ shell).volume() > 0.030, ('ESP32 lateral retention', axis)
    wire_space = box(ESP_X, ESP_Y, BOARD_TOP, ESP_X + ESP_LENGTH,
                     ESP_Y + ESP_WIDTH, BOARD_TOP + MIN_WIRE_CLEARANCE)
    assert (wire_space ^ lid_installed).volume() < 0.025, 'ESP32 wire clearance'
    antenna = installed_antenna_tab()
    usb = installed_usb_tab()
    for name, tab in (('antenna', antenna), ('USB', usb)):
        assert (tab ^ esp).volume() < 0.025, (name, 'tab does not crush PCB')
        assert (tab ^ esp.translate((0, 0, 0.5))).volume() > 0.10, (name, 'tab retains PCB')
        for y0, y1 in ((ESP_Y, ESP_Y + 5.0), (ESP_Y + ESP_WIDTH - 5.0, ESP_Y + ESP_WIDTH)):
            headers = box(ESP_X, y0, BOARD_TOP, ESP_X + ESP_LENGTH, y1, BOARD_TOP + 25)
            assert (tab ^ headers).volume() < 0.025, (name, 'header clearance')
    assert (antenna ^ (shell - module_pin(ANTENNA_TAB_X, USB_Y))).volume() < 0.025, 'antenna tab clears seat'
    assert (usb ^ shell).volume() < 0.11, 'USB tab insertion force area'
    port_end = ESP_X + ESP_LENGTH
    for shift in (-ESP_PLAY, 0, ESP_PLAY):
        center_y = USB_Y + shift
        metal_gauge = box(port_end - 9, center_y - USB_PAIR_WIDTH / 2, USB_SOCKET_Z - 1.65,
                          WIDTH + 0.3, center_y + USB_PAIR_WIDTH / 2, USB_SOCKET_Z + 1.65)
        assert (metal_gauge ^ shell).volume() < 0.001, 'USB connector clearance'
        for center_z in (USB_SOCKET_Z - 0.20, USB_SOCKET_Z + USB_CUTOUT_RISE):
            plug_gauge = box(port_end - 0.9, center_y - 11, center_z - 3.5,
                             WIDTH + 0.7, center_y + 11, center_z + 3.5)
            assert (plug_gauge ^ shell).volume() < 0.001, 'USB plug clearance'
    front_band = box(WIDTH - 1.1, USB_Y - USB_ACCESS_WIDTH / 2, FRONT - 0.4,
                     WIDTH - 0.1, USB_Y + USB_ACCESS_WIDTH / 2, FRONT - 0.02)
    assert (front_band - shell).volume() < 0.001, 'continuous front edge at USB'
    assert LID_Z - BOARD_TOP >= MIN_WIRE_CLEARANCE
    print(f'Clear depth above the ESP32: {LID_Z - BOARD_TOP:.2f} mm')
    print('Nominal insertion, glass fit, connector access and retention verified.')


if __name__ == '__main__':
    output = Path(__file__).resolve().parent
    shell, lid = frame(), sensor_cover()
    verify_fit(shell, lid)
    usb_print = installed_usb_tab().rotate((90, 0, 0))
    lo = usb_print.bounding_box()
    usb_print = usb_print.translate((-lo[0], -lo[1], -lo[2]))
    ant_print = antenna_tab().translate((2.5, 2.2, 0))
    save_model(output, '01_front-panel.stl', shell)
    save_model(output, '02_back-lid.stl', lid)
    save_model(output, '03_display-clips-4x.stl', screen_clips(), 4)
    save_model(output, '04_esp-tab-usb.stl', usb_print)
    save_model(output, '05_esp-tab-antenna.stl', ant_print)
