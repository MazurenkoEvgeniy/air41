"""AIR 41 FDM enclosure v2. All dimensions in mm."""
from pathlib import Path
import math

import numpy as np
from manifold3d import CrossSection, Manifold, OpType
import trimesh

# Main dimensions and unmeasured board assumptions.
WIDTH, HEIGHT, DEPTH = 100.0, 48.0, 41.20
MIN_WIRE_CLEARANCE = 25.0
WALL, FRONT, LID = 1.8, 1.8, 1.8
OUTER_RADIUS = 6.0
INNER_RADIUS = 2.20
FACE_ROUNDOVER = 1.15
BACK_ROUNDOVER = 0.75
SEAM_BEVEL = 0.35
LID_RIM_HEIGHT = 2.0
LID_RIM_CLEARANCE = 0.25
LID_RIM_SIDE_WALL = 1.20
LID_RIM_END_WALL = 0.80
LID_TAB_X = (18, 71)
LID_TAB_WIDTH = 10.50
ESP_LENGTH, ESP_WIDTH = 57.0, 28.2
ANTENNA_LENGTH, ANTENNA_WIDTH = 6.2, 18.0
ANTENNA_CLEARANCE = 0.70
SENSOR_LENGTH, SENSOR_WIDTH = 16.5, 25.7
PCB_THICKNESS = 1.60
PCB_PLAY = 0.45
CARRIER_THICKNESS = 1.60
PCB_FLOOR = 2.55
PORT_STOP_EDGE_Y = 11.55
# For two fitted cutouts: (center from PCB side, center above PCB top, plug W, H).
# Leave empty until measured. The prototype uses a shared service opening.
USB_PORTS = ()
USB_PLUG_PLAY = 0.60
USB_PAIR_WIDTH = 21.0  # Measured, centered on the ESP32 PCB.
USB_ACCESS_WIDTH = USB_PAIR_WIDTH + 2.0
USB_ACCESS_HEIGHT = 8.80
USB_CENTER_ABOVE_PCB = 1.70  # Preliminary vertical center from the PCB top.

# WeAct datasheet and PCB drawing. Coordinates are viewed from the rear.
DISPLAY_LENGTH, DISPLAY_HEIGHT = 91.80, 37.50
DISPLAY_PCB_THICKNESS = 1.70
GLASS_LENGTH, GLASS_HEIGHT = 79.0, 36.7
GLASS_STACK = 1.35  # Nominal 1.20 mm panel and 0.15 mm adhesive.
GLASS_FRONT_PLAY = 0.25
GLASS_FRONT_Z = FRONT + GLASS_FRONT_PLAY
DISPLAY_SEAT = GLASS_FRONT_Z + GLASS_STACK
DISPLAY_REAR_Z = DISPLAY_SEAT + DISPLAY_PCB_THICKNESS
DISPLAY_CARRIER_GAP = 5.00
CARRIER_Z = DISPLAY_REAR_Z + DISPLAY_CARRIER_GAP
DISPLAY_PIN_RADIUS = 1.27
DISPLAY_LATCH_RADIUS = 1.43
HOLE_EDGE = 2.80
DISPLAY_LEFT = (WIDTH - DISPLAY_LENGTH) / 2
DISPLAY_BOTTOM = (HEIGHT - DISPLAY_HEIGHT) / 2
DISPLAY_CENTERS = [
    (DISPLAY_LEFT + x, DISPLAY_BOTTOM + y)
    for x in (HOLE_EDGE, DISPLAY_LENGTH - HOLE_EDGE)
    for y in (HOLE_EDGE, DISPLAY_HEIGHT - HOLE_EDGE)
]
WINDOW_WIDTH, WINDOW_HEIGHT = 68.0, 30.0
WINDOW_RADIUS = 0.85
WINDOW_CHAMFER = 0.60
# Panel sits centered on the PCB. Active area is offset away from the FPC.
WINDOW_X = WIDTH / 2 - 3.05
LID_Z = DEPTH - LID
ESP_X = WIDTH - WALL - 1.05 - ESP_LENGTH
ESP_Y = (HEIGHT - ESP_WIDTH) / 2
ANTENNA_X = ESP_X - ANTENNA_LENGTH
ANTENNA_Y = (HEIGHT - ANTENNA_WIDTH) / 2
SENSOR_X, SENSOR_Y = 12.95, 8.5
CARRIER_X0, CARRIER_X1 = 12.30, WIDTH - WALL - 0.35
CARRIER_Y0, CARRIER_Y1 = WALL + 2.15, HEIGHT - WALL - 2.15
SUPPORT_X = (18.0, 82.0)
SUPPORT_WIDTH = 5.00
EAR_X_PLAY = 0.25
EAR_Y_PLAY = 0.25
DISPLAY_INSERTION_PLAY = 0.50
DISPLAY_SEAT_PLAY = 0.35
SUPPORT_EDGE = DISPLAY_BOTTOM - DISPLAY_INSERTION_PLAY
CARRIER_TAB_X = 63.0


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


def support_rib(x):
    """Support and longitudinal guides stay outside the display entry envelope."""
    support = yz_prism([
        (WALL - 0.26, CARRIER_Z - 3.9),
        (SUPPORT_EDGE, CARRIER_Z - 0.68),
        (SUPPORT_EDGE, CARRIER_Z),
        (WALL - 0.26, CARRIER_Z),
    ], x, x + SUPPORT_WIDTH)
    guides = [
        box(guide_x, WALL - 0.18, CARRIER_Z - 0.16,
            guide_x + 1.05, CARRIER_Y0 - 0.10, CARRIER_Z + 1.35)
        for guide_x in (x - 1.05, x + SUPPORT_WIDTH)
    ]
    return union(support, *guides)


def usb_profile_cut(y, z, width, height):
    profile = round_rect(y - width / 2, z - height / 2,
                         y + width / 2, z + height / 2, 1.0)
    return profile.extrude(WALL + 0.85).transform(
        ((0, 0, 1, WIDTH - WALL - 0.34), (1, 0, 0, 0), (0, 1, 0, 0))
    )


def usb_cutouts():
    board_top = CARRIER_Z + PCB_FLOOR + PCB_THICKNESS
    if USB_PORTS:
        return [
            usb_profile_cut(ESP_Y + horizontal, board_top + vertical,
                            plug_width + USB_PLUG_PLAY, plug_height + USB_PLUG_PLAY)
            for horizontal, vertical, plug_width, plug_height in USB_PORTS
        ]
    return [
        usb_profile_cut(ESP_Y + ESP_WIDTH / 2, board_top + USB_CENTER_ABOVE_PCB,
                        USB_ACCESS_WIDTH, USB_ACCESS_HEIGHT)
    ]


def display_window():
    """The display-side opening stays fixed; only the outside edge is flared."""
    x0, x1 = WINDOW_X - WINDOW_WIDTH / 2, WINDOW_X + WINDOW_WIDTH / 2
    y0, y1 = (HEIGHT - WINDOW_HEIGHT) / 2, (HEIGHT + WINDOW_HEIGHT) / 2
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


def frame():
    body = case_profile(0, LID_Z, FACE_ROUNDOVER, SEAM_BEVEL)
    cavity = rounded_prism(WALL, WALL, DISPLAY_SEAT + 1.1, WIDTH - WALL,
                           HEIGHT - WALL, LID_Z + 1, INNER_RADIUS)
    # Two recesses form a perimeter seat; the narrower one accepts the glass.
    display_pocket = rounded_prism(
        DISPLAY_LEFT - DISPLAY_SEAT_PLAY, DISPLAY_BOTTOM - DISPLAY_SEAT_PLAY,
        DISPLAY_SEAT, WIDTH - DISPLAY_LEFT + DISPLAY_SEAT_PLAY,
        HEIGHT - DISPLAY_BOTTOM + DISPLAY_SEAT_PLAY, DISPLAY_SEAT + 1.55, 0.9
    )
    panel_left = (WIDTH - GLASS_LENGTH) / 2
    panel_bottom = (HEIGHT - GLASS_HEIGHT) / 2
    glass_pocket = rounded_prism(
        panel_left - 0.5, panel_bottom - 0.25, FRONT,
        WIDTH - panel_left + 0.5, HEIGHT - panel_bottom + 0.25, DISPLAY_SEAT + 0.2, 0.6
    )
    window = display_window()
    reliefs = [
        box(x - 0.45, WALL - 0.85, LID_Z - 5.2,
            x + 11.05, WALL + 0.3, LID_Z - 2.55)
        for x in LID_TAB_X
    ]
    flex_socket = box(CARRIER_TAB_X + 11.3, WALL - 0.80, CARRIER_Z - 0.24,
                      CARRIER_TAB_X + 14.3, WALL + 0.4, CARRIER_Z + 1.58)
    releases = [box(45, -0.3, LID_Z - 2.1, 55, WALL + 0.35, LID_Z + 0.5)]
    # Two banks next to the SCD41, with narrow rounded openings through the wall.
    vents = [
        round_rect(x - 1.05, 16, x + 1.05, 32, 1.05)
        .extrude(WALL + 0.8)
        .transform(((1, 0, 0, 0), (0, 0, 1, -0.4), (0, 1, 0, 0)))
        for x in (13.5, 17.4, 21.3, 25.2, 29.1)
    ]
    end_vents = [
        round_rect(y - 1.05, 15, y + 1.05, 31, 1.05)
        .extrude(WALL + 0.8)
        .transform(((0, 0, 1, -0.4), (1, 0, 0, 0), (0, 1, 0, 0)))
        for y in (13.75, 17.85, 21.95, 26.05, 30.15, 34.25)
    ]
    body = subtract(body, cavity, display_pocket, glass_pocket, window,
                    *usb_cutouts(), flex_socket, top_half(flex_socket),
                    *reliefs, *(top_half(p) for p in reliefs),
                    *releases, *vents, *end_vents)

    pegs = []
    for x, y in DISPLAY_CENTERS:
        pegs.extend([
            cylinder(x, y, DISPLAY_SEAT - 0.17, 3.02, DISPLAY_PIN_RADIUS),
            cylinder(x, y, DISPLAY_SEAT + 2.76, 0.32, DISPLAY_PIN_RADIUS,
                     DISPLAY_LATCH_RADIUS),
            cylinder(x, y, DISPLAY_SEAT + 3.08, 0.67, DISPLAY_LATCH_RADIUS, 1.02),
        ])
    ribs = [support_rib(x) for x in SUPPORT_X]
    # The carrier channels load from the USB end before it is fitted into the shell.
    # These small stops trap the PCB corners only after the carrier is installed.
    port_x = ESP_X + ESP_LENGTH + 0.80
    esp_pcb_bottom = CARRIER_Z + PCB_FLOOR
    port_stop = yz_prism([
        (7.9, esp_pcb_bottom - 4.35),
        (PORT_STOP_EDGE_Y, esp_pcb_bottom - 0.55),
        (PORT_STOP_EDGE_Y, esp_pcb_bottom + 0.85),
        (7.9, esp_pcb_bottom + 0.85),
    ], port_x, WIDTH - 0.25)
    return union(body, *pegs, *ribs, *(top_half(p) for p in ribs),
                 port_stop, top_half(port_stop))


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


def carrier():
    plate = rounded_prism(CARRIER_X0, CARRIER_Y0, 0, CARRIER_X1, CARRIER_Y1,
                          CARRIER_THICKNESS, 1)
    # Keep the center open below the ESP32, including the display FPC connector.
    windows = [
        rounded_prism(ESP_X + 2.0, ESP_Y + 1.85, -0.1,
                      WIDTH - WALL - 2.4, ESP_Y + ESP_WIDTH - 1.85,
                      CARRIER_THICKNESS + 0.2, 1.7),
        rounded_prism(ANTENNA_X - ANTENNA_CLEARANCE, ANTENNA_Y - ANTENNA_CLEARANCE,
                      -0.1, ESP_X + 3.0, ANTENNA_Y + ANTENNA_WIDTH + ANTENNA_CLEARANCE,
                      CARRIER_THICKNESS + 0.2, 0.8),
        rounded_prism(SENSOR_X + 1.2, SENSOR_Y + 2.0, -0.1,
                      SENSOR_X + SENSOR_LENGTH - 0.8, SENSOR_Y + SENSOR_WIDTH - 2.0,
                      CARRIER_THICKNESS + 0.2, 0.8),
        rounded_prism(36, 6, -0.1, 59, 8.4, CARRIER_THICKNESS + 0.2, 0.65),
        rounded_prism(36, 39.6, -0.1, 59, 42, CARRIER_THICKNESS + 0.2, 0.65),
    ]
    pin_clearance = [cylinder(x, y, -0.1, 0.76, 1.85)
                     for x, y in DISPLAY_CENTERS]
    plate = subtract(plate, *windows, *pin_clearance)
    rail_pieces = [
        *board_tracks(ESP_X + 0.2, WIDTH - WALL - 0.52, ESP_Y, ESP_WIDTH),
        *board_tracks(SENSOR_X - 0.1, SENSOR_X + SENSOR_LENGTH + 0.65,
                      SENSOR_Y, SENSOR_WIDTH),
    ]
    # Keep the two shoulders fixed while the centered antenna stays clear.
    esp_stop = box(ESP_X - 1.15, ESP_Y + 0.65, CARRIER_THICKNESS - 0.13,
                   ESP_X - 0.24, ANTENNA_Y - ANTENNA_CLEARANCE - 0.25,
                   PCB_FLOOR + PCB_THICKNESS)
    sensor_stop = box(SENSOR_X + SENSOR_LENGTH + 0.24, SENSOR_Y + 1.25,
                      CARRIER_THICKNESS - 0.13, SENSOR_X + SENSOR_LENGTH + 1.05,
                      SENSOR_Y + SENSOR_WIDTH - 1.25, PCB_FLOOR + PCB_THICKNESS)
    arm = box(CARRIER_TAB_X, WALL + 0.30, 0, CARRIER_TAB_X + 14.0,
              WALL + 1.48, CARRIER_THICKNESS)
    anchor = box(CARRIER_TAB_X - 1.0, WALL + 0.30, 0, CARRIER_TAB_X + 1.8,
                 CARRIER_Y0 + 1.4, CARRIER_THICKNESS)
    hook = yz_prism([
        (WALL + 0.7, 0.10), (WALL + 0.31, 0.10), (WALL - 0.41, 0.57),
        (WALL - 0.41, 1.28), (WALL + 0.31, 1.53), (WALL + 0.7, 1.53),
    ][::-1], CARRIER_TAB_X + 11.7, CARRIER_TAB_X + 13.8)
    arm = union(arm, anchor, hook)
    ears = [
        box(x + EAR_X_PLAY, WALL + EAR_Y_PLAY, 0, x + SUPPORT_WIDTH - EAR_X_PLAY,
            CARRIER_Y0 + 1.10, CARRIER_THICKNESS)
        for x in SUPPORT_X
    ]
    return union(plate, *rail_pieces, esp_stop, top_half(esp_stop),
                 sensor_stop, arm, top_half(arm), *ears, *(top_half(p) for p in ears))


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


def verify_fit(shell, tray, lid):
    lid_installed = lid.rotate((180, 0, 0)).translate((0, HEIGHT, DEPTH))
    tray_installed = tray.translate((0, 0, CARRIER_Z))
    for label, a, b in (("tray–shell", tray_installed, shell),
                         ("lid–shell", lid_installed, shell),
                         ("lid–tray", lid_installed, tray_installed)):
        overlap = (a ^ b).volume()
        assert overlap < 0.025, (label, overlap)
    epd_board = box(DISPLAY_LEFT, DISPLAY_BOTTOM, DISPLAY_SEAT,
                    WIDTH - DISPLAY_LEFT, HEIGHT - DISPLAY_BOTTOM,
                    DISPLAY_SEAT + DISPLAY_PCB_THICKNESS)
    hole_cuts = [cylinder(x, y, DISPLAY_SEAT - 0.40, 3, 1.60)
                 for x, y in DISPLAY_CENTERS]
    epd_board = subtract(epd_board, *hole_cuts)
    assert (epd_board ^ shell).volume() < 0.025, "EPD PCB–shell"
    assert (epd_board ^ tray_installed).volume() < 0.025, "EPD PCB–tray"
    # Sweep the PCB envelope from its installed position to the rear opening.
    display_entry = box(DISPLAY_LEFT, DISPLAY_BOTTOM, DISPLAY_SEAT,
                        WIDTH - DISPLAY_LEFT, HEIGHT - DISPLAY_BOTTOM, LID_Z + 1)
    for x, y in DISPLAY_CENTERS:
        display_entry -= cylinder(x, y, DISPLAY_SEAT - 0.1, LID_Z + 1, 1.6)
    entry_interference = (display_entry ^ shell).volume()
    assert entry_interference < 0.025, ("EPD insertion path", entry_interference)
    print(f"Interference along EPD insertion path: {entry_interference:.3f} mm³")
    for depth in (0.0, WINDOW_CHAMFER / 2, WINDOW_CHAMFER + 0.1):
        x0, y0, x1, y1 = display_window().slice(depth).bounds()
        outset = max(0.0, WINDOW_CHAMFER - depth)
        assert math.isclose(x1 - x0, WINDOW_WIDTH + 2 * outset, abs_tol=1e-5)
        assert math.isclose(y1 - y0, WINDOW_HEIGHT + 2 * outset, abs_tol=1e-5)
    print(f"Front window chamfer: {WINDOW_CHAMFER:.2f} × 45°, "
          f"mouth {WINDOW_WIDTH + 2 * WINDOW_CHAMFER:.2f} × "
          f"{WINDOW_HEIGHT + 2 * WINDOW_CHAMFER:.2f} mm")
    glass = box((WIDTH - GLASS_LENGTH) / 2, (HEIGHT - GLASS_HEIGHT) / 2,
                GLASS_FRONT_Z, (WIDTH + GLASS_LENGTH) / 2, (HEIGHT + GLASS_HEIGHT) / 2,
                DISPLAY_SEAT)
    assert (glass ^ shell).volume() < 0.025, "Glass–front rim"
    assert (glass ^ tray_installed).volume() < 0.025, "Glass–carrier"
    assert math.isclose(tray_installed.bounding_box()[2] - DISPLAY_REAR_Z,
                        DISPLAY_CARRIER_GAP, abs_tol=1e-5)
    for x in SUPPORT_X:
        ear_check = box(x + EAR_X_PLAY, WALL + EAR_Y_PLAY, CARRIER_Z - 0.02,
                        x + SUPPORT_WIDTH - EAR_X_PLAY, SUPPORT_EDGE,
                        CARRIER_Z + 0.02)
        for strip in (ear_check, top_half(ear_check)):
            assert (strip ^ shell).volume() > 0.15, "Missing support below tray ear"
            assert (strip ^ tray_installed).volume() > 0.15, "Missing tray ear"
    passage = box(DISPLAY_LEFT - DISPLAY_INSERTION_PLAY,
                  DISPLAY_BOTTOM - DISPLAY_INSERTION_PLAY, DISPLAY_SEAT + 3.85,
                  WIDTH - DISPLAY_LEFT + DISPLAY_INSERTION_PLAY,
                  HEIGHT - DISPLAY_BOTTOM + DISPLAY_INSERTION_PLAY, LID_Z + 1)
    assert (passage ^ shell).volume() < 0.025, "Display approach clearance"
    print(f"Clearance from display rear to carrier: {CARRIER_Z - DISPLAY_REAR_Z:.2f} mm")
    if not USB_PORTS:
        center_y = ESP_Y + ESP_WIDTH / 2
        center_z = CARRIER_Z + PCB_FLOOR + PCB_THICKNESS + USB_CENTER_ABOVE_PCB
        connector_group = box(WIDTH - WALL - 0.20, center_y - USB_PAIR_WIDTH / 2,
                              center_z - 1.65, WIDTH + 1, center_y + USB_PAIR_WIDTH / 2,
                              center_z + 1.65)
        assert (connector_group ^ shell).volume() < 0.025, "USB access obstructed"
        print(f"USB aperture {USB_ACCESS_WIDTH:.2f} × {USB_ACCESS_HEIGHT:.2f} mm, "
              f"center at Y={center_y:.2f}, Z={center_z:.2f} mm")
    for label, x, y, length, width in (
        ("ESP32", ESP_X, ESP_Y, ESP_LENGTH, ESP_WIDTH),
        ("SCD41", SENSOR_X, SENSOR_Y, SENSOR_LENGTH, SENSOR_WIDTH),
    ):
        z = CARRIER_Z + PCB_FLOOR
        pcb = box(x, y, z, x + length, y + width, z + PCB_THICKNESS)
        if label == "ESP32":
            pcb += box(ANTENNA_X, ANTENNA_Y, z, ESP_X, ANTENNA_Y + ANTENNA_WIDTH,
                       z + PCB_THICKNESS)
        for part, solid in (("carrier", tray_installed), ("shell", shell), ("lid", lid_installed)):
            assert (pcb ^ solid).volume() < 0.025, (label, part, (pcb ^ solid).volume())
    esp_entry = union(
        box(ESP_X, ESP_Y, PCB_FLOOR, WIDTH + ESP_LENGTH,
            ESP_Y + ESP_WIDTH, PCB_FLOOR + PCB_THICKNESS),
        box(ANTENNA_X, ANTENNA_Y, PCB_FLOOR, WIDTH + ESP_LENGTH,
            ANTENNA_Y + ANTENNA_WIDTH, PCB_FLOOR + PCB_THICKNESS),
    )
    sensor_entry = box(-SENSOR_LENGTH, SENSOR_Y, PCB_FLOOR,
                       SENSOR_X + SENSOR_LENGTH, SENSOR_Y + SENSOR_WIDTH,
                       PCB_FLOOR + PCB_THICKNESS)
    for name, swept in (("ESP32", esp_entry), ("SCD41", sensor_entry)):
        overlap = (swept ^ tray).volume()
        assert overlap < 0.025, (name, "insertion path", overlap)
        print(f"Interference along {name} insertion path: {overlap:.3f} mm³")
    print(f"ESP32 channel width: {ESP_WIDTH + PCB_PLAY:.2f} mm")
    print(f"SCD41 channel width: {SENSOR_WIDTH + PCB_PLAY:.2f} mm")
    wire_clearance = LID_Z - (CARRIER_Z + PCB_FLOOR + PCB_THICKNESS)
    assert wire_clearance >= MIN_WIRE_CLEARANCE, ("Insufficient wire clearance", wire_clearance)
    # Lid catches sit beside the ESP32 and SCD41, outside their wire space.
    for x, y, length, width in ((ESP_X, ESP_Y, ESP_LENGTH, ESP_WIDTH),
                                (SENSOR_X, SENSOR_Y, SENSOR_LENGTH, SENSOR_WIDTH)):
        board_top = CARRIER_Z + PCB_FLOOR + PCB_THICKNESS
        wire_space = box(x, y, board_top, x + length, y + width,
                         board_top + MIN_WIRE_CLEARANCE)
        assert (wire_space ^ lid_installed).volume() < 0.025, "Lid enters wire space"
    rim = lid_rim().rotate((180, 0, 0)).translate((0, HEIGHT, DEPTH))
    for shift in ((0.20, 0, 0), (-0.20, 0, 0), (0, 0.20, 0), (0, -0.20, 0)):
        assert (rim.translate(shift) ^ shell).volume() < 0.025, ("Lid rim clearance", shift)
    for shift in ((0.35, 0, 0), (-0.35, 0, 0), (0, 0.35, 0), (0, -0.35, 0)):
        assert (rim.translate(shift) ^ shell).volume() > 0.025, ("Lid rim side stop", shift)
    print(f"Lid rim entry: {LID_RIM_HEIGHT:.2f} mm; side clearance: {LID_RIM_CLEARANCE:.2f} mm")
    print(f"Free depth from nominal PCB component face to lid: {wire_clearance:.2f} mm")


if __name__ == "__main__":
    output = Path(__file__).resolve().parent
    shell = frame()
    lid = rear_lid()
    tray = carrier()
    verify_fit(shell, tray, lid)
    save_model(output, "01_front-shell.stl", shell)
    save_model(output, "02_carrier.stl", tray)
    save_model(output, "03_back-lid.stl", lid)
    save_model(output, "04_display-clips-4x.stl", screen_clips(), 4)
