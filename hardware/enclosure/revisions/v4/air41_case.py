"""AIR 41 front-panel enclosure v4. Dimensions are in millimetres."""
from pathlib import Path
import math

import numpy as np
from manifold3d import CrossSection, Manifold, OpType
import trimesh

WIDTH, HEIGHT, DEPTH = 100.0, 86.0, 34.0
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

# The PCBs load from the rear, all parallel to the front face.
PCB_SEAT, PCB_THICKNESS = 5.0, 1.6
BOARD_TOP = PCB_SEAT + PCB_THICKNESS
MIN_WIRE_CLEARANCE = 25.0
EDGE_PLAY = 0.25
ESP_LENGTH, ESP_WIDTH = 57.0, 28.2
ANTENNA_LENGTH, ANTENNA_WIDTH = 6.2, 18.0
ESP_X, ESP_Y = WIDTH - WALL - 0.65 - ESP_LENGTH, 7.20
ANTENNA_X = ESP_X - ANTENNA_LENGTH
ANTENNA_Y = ESP_Y + (ESP_WIDTH - ANTENNA_WIDTH) / 2
SENSOR_LENGTH, SENSOR_WIDTH = 16.5, 25.7
SENSOR_X = 10.20
SENSOR_Y = ESP_Y + (ESP_WIDTH - SENSOR_WIDTH) / 2
ESP_CLIPS = (51.0, 84.0)
SENSOR_CLIPS = (SENSOR_X + SENSOR_LENGTH / 2,)
CLIP_OFFSET = 2.55
USB_PAIR_WIDTH, USB_ACCESS_WIDTH, USB_ACCESS_HEIGHT = 21.0, 23.0, 8.80
USB_CENTER_ABOVE_PCB = 1.70
USB_Y = ESP_Y + ESP_WIDTH / 2
USB_Z = BOARD_TOP + USB_CENTER_ABOVE_PCB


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
    # Give the right-edge connectors their full depth without thinning the cover.
    usb_relief = box(WIDTH - inset - 1.15, HEIGHT - ESP_Y - ESP_WIDTH - 0.30, LID - 0.24,
                     WIDTH - inset + 0.30, HEIGHT - ESP_Y + 0.30, z + 0.20)
    return subtract(outside, opening, usb_relief, *gaps, *(top_half(gap) for gap in gaps))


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


def module_clip():
    # The open tip of the collar can spread over the tapered post.
    collar = cylinder(0, 0, 0, 0.96, 2.20)
    paddle = box(-1.70, 1.1, 0, 1.70, CLIP_OFFSET + 0.85, 0.96)
    return subtract(union(collar, paddle), cylinder(0, 0, -0.15, 1.30, 1.34),
                    box(-0.62, -2.5, -0.15, 0.62, -0.9, 1.15))


def board_slots(y, width, clip_positions):
    """Two edge channels with flat ledges and removable clips."""
    rails, pins = [], []
    for clip_x in clip_positions:
        rail_x0, rail_x1 = clip_x - 3.0, clip_x + 3.0
        low = [
            box(rail_x0, y - 1.72, FRONT - 0.12, rail_x1, y + 0.78, PCB_SEAT),
            box(rail_x0, y - 1.72, PCB_SEAT - 0.12, rail_x1, y - EDGE_PLAY, BOARD_TOP),
        ]
        rails.extend(low)
        rails.extend(p.mirror((0, 1, 0)).translate((0, 2 * y + width, 0)) for p in low)
        for edge in (y - CLIP_OFFSET, y + width + CLIP_OFFSET):
            # The boss is tied to the rail to protect the post while changing a board.
            brace_y0, brace_y1 = sorted((edge, y if edge < y else y + width))
            brace_y0 -= 0.35 if edge < y else -0.30
            brace_y1 += 0.35 if edge > y else -0.30
            rails.append(box(clip_x - 1.3, brace_y0, FRONT - 0.12, clip_x + 1.3,
                             brace_y1, PCB_SEAT - 0.12))
            pins.append(module_pin(clip_x, edge))
    return rails + pins


def usb_opening():
    yz = round_rect(USB_Y - USB_ACCESS_WIDTH / 2, USB_Z - USB_ACCESS_HEIGHT / 2,
                    USB_Y + USB_ACCESS_WIDTH / 2, USB_Z + USB_ACCESS_HEIGHT / 2, 1.0)
    return yz.extrude(WALL + 0.85).transform(
        ((0, 0, 1, WIDTH - WALL - 0.34), (1, 0, 0, 0), (0, 1, 0, 0)))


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
    reliefs = [box(x - 0.45, WALL - 0.85, LID_Z - 5.2,
                    x + 11.05, WALL + 0.3, LID_Z - 2.55) for x in LID_TAB_X]
    release = box(45, -0.3, LID_Z - 2.1, 55, WALL + 0.35, LID_Z + 0.5)
    vents = [
        round_rect(y - 1.05, 9, y + 1.05, 26, 1.05)
        .extrude(WALL + 0.8)
        .transform(((0, 0, 1, -0.4), (1, 0, 0, 0), (0, 1, 0, 0)))
        for y in (12.5, 16.6, 20.7, 24.8, 28.9)
    ]
    body = subtract(body, cavity, lower_cavity, display_pocket, glass_pocket,
                    display_window(), usb_opening(), release, *vents, *reliefs,
                    *(top_half(p) for p in reliefs))
    display_pins = []
    for x, y in DISPLAY_CENTERS:
        display_pins.extend([
            cylinder(x, y, DISPLAY_SEAT - 0.17, 3.02, DISPLAY_PIN_RADIUS),
            cylinder(x, y, DISPLAY_SEAT + 2.76, 0.32, DISPLAY_PIN_RADIUS, DISPLAY_LATCH_RADIUS),
            cylinder(x, y, DISPLAY_SEAT + 3.08, 0.67, DISPLAY_LATCH_RADIUS, 1.02),
        ])
    slots = [
        *board_slots(ESP_Y, ESP_WIDTH, ESP_CLIPS),
        *board_slots(SENSOR_Y, SENSOR_WIDTH, SENSOR_CLIPS),
    ]
    # End stops bear against the edges of the PCB, away from the antenna and ports.
    sx1 = SENSOR_X + SENSOR_LENGTH
    stops = [
        box(SENSOR_X - 1.65, SENSOR_Y + 9.0, FRONT - 0.12, SENSOR_X - EDGE_PLAY,
            SENSOR_Y + 16.5, BOARD_TOP + 0.65),
        box(sx1 + EDGE_PLAY, SENSOR_Y + 9.0, FRONT - 0.12, sx1 + 1.65,
            SENSOR_Y + 16.5, BOARD_TOP + 0.65),
        box(ESP_X - 1.55, ESP_Y + 1.0, FRONT - 0.12, ESP_X - EDGE_PLAY,
            ANTENNA_Y - 0.7, BOARD_TOP + 0.65),
        box(ESP_X - 1.55, ANTENNA_Y + ANTENNA_WIDTH + 0.7, FRONT - 0.12,
            ESP_X - EDGE_PLAY, ESP_Y + ESP_WIDTH - 1.0, BOARD_TOP + 0.65),
    ]
    return union(body, *display_pins, *slots, *stops)


def verify_fit(shell, lid):
    lid_installed = lid.rotate((180, 0, 0)).translate((0, HEIGHT, DEPTH))
    assert (shell ^ lid_installed).volume() < 0.025, 'lid fit'
    glass = box((WIDTH - GLASS_LENGTH) / 2, DISPLAY_CENTER_Y - GLASS_HEIGHT / 2, GLASS_FRONT_Z,
                (WIDTH + GLASS_LENGTH) / 2, DISPLAY_CENTER_Y + GLASS_HEIGHT / 2, DISPLAY_SEAT)
    assert (glass ^ shell).volume() < 0.025, 'glass fit'
    display_entry = box(DISPLAY_LEFT, DISPLAY_BOTTOM, DISPLAY_SEAT, WIDTH - DISPLAY_LEFT,
                        DISPLAY_TOP, LID_Z + 0.5)
    for x, y in DISPLAY_CENTERS:
        display_entry -= cylinder(x, y, DISPLAY_SEAT - 0.3, LID_Z + 1, 1.6)
    assert (display_entry ^ shell).volume() < 0.025, 'display insertion'
    for name, blank, x, y, length, width, clips in (
        ('ESP32', esp_blank(), ESP_X, ESP_Y, ESP_LENGTH, ESP_WIDTH, ESP_CLIPS),
        ('SCD41', board_blank(SENSOR_X, SENSOR_Y, SENSOR_LENGTH, SENSOR_WIDTH),
         SENSOR_X, SENSOR_Y, SENSOR_LENGTH, SENSOR_WIDTH, SENSOR_CLIPS),
    ):
        for dz in np.arange(0, LID_Z, 0.50):
            overlap = (blank.translate((0, 0, dz)) ^ shell).volume()
            assert overlap < 0.025, (name, 'insertion', dz, overlap)
        wire_space = box(x, y, BOARD_TOP, x + length, y + width, BOARD_TOP + MIN_WIRE_CLEARANCE)
        assert (wire_space ^ lid_installed).volume() < 0.025, (name, 'wire clearance')
        for px in clips:
            for upper in (False, True):
                edge = y + width + CLIP_OFFSET if upper else y - CLIP_OFFSET
                clip = module_clip().rotate((0, 0, 180 if upper else 0))
                clip = clip.translate((px, edge, BOARD_TOP + 0.05))
                assert (clip ^ blank).volume() < 0.025, 'clip does not crush PCB'
                assert (clip ^ blank.translate((0, 0, 0.5))).volume() > 0.20, 'clip retains PCB'
                assert (clip ^ (shell - module_pin(px, edge))).volume() < 0.025, 'clip clears rails'
    connector_group = box(WIDTH - WALL - 0.2, USB_Y - USB_PAIR_WIDTH / 2, USB_Z - 1.65,
                          WIDTH + 1, USB_Y + USB_PAIR_WIDTH / 2, USB_Z + 1.65)
    assert (connector_group ^ shell).volume() < 0.025, 'USB access'
    assert LID_Z - BOARD_TOP >= MIN_WIRE_CLEARANCE
    print(f'Clear depth above the ESP32 and SCD41: {LID_Z - BOARD_TOP:.2f} mm')
    print('Nominal insertion, glass fit, connector access and retention verified.')


if __name__ == '__main__':
    output = Path(__file__).resolve().parent
    shell, lid = frame(), rear_lid()
    verify_fit(shell, lid)
    clips = module_clip().translate((2.50, 2.20, 0))
    save_model(output, '01_front-panel.stl', shell)
    save_model(output, '02_back-lid.stl', lid)
    save_model(output, '03_display-clips-4x.stl', screen_clips(), 4)
    save_model(output, '04_board-clips-6x.stl',
               union(*(clips.translate((8 * i, 0, 0)) for i in range(6))), 6)
