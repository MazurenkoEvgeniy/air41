"""AIR 41 FDM prototype v1.3. All dimensions in mm."""
from pathlib import Path
import math

import numpy as np
from manifold3d import CrossSection, Manifold, OpType
import trimesh

# Main dimensions and unmeasured board assumptions.
WIDTH, HEIGHT, DEPTH = 100.0, 48.0, 38.0
WALL, FRONT, LID = 1.8, 1.8, 1.8
RADIUS = 4.0
ESP_LENGTH, ESP_WIDTH = 57.0, 28.2
ANTENNA_LENGTH, ANTENNA_WIDTH = 6.2, 18.0
ANTENNA_CLEARANCE = 0.70
SENSOR_LENGTH, SENSOR_WIDTH = 16.5, 25.7
PCB_THICKNESS = 1.60
PCB_PLAY = 0.45
CARRIER_Z = 7.50
CARRIER_THICKNESS = 1.60
PCB_FLOOR = 2.55
PORT_STOP_EDGE_Y = 12.25  # Keep the v1.1 front shell interchangeable.

# WeAct datasheet and PCB drawing. Coordinates are viewed from the rear.
DISPLAY_LENGTH, DISPLAY_HEIGHT = 91.80, 37.50
DISPLAY_SEAT = 3.80
DISPLAY_PCB_THICKNESS = 1.70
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
RETAINING_X = (17, 80)
DISPLAY_INSERTION_PLAY = 0.30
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
    """Self-supporting shelf with an open underside and a chamfered rib."""
    # Leave the full PCB envelope open for rear loading before the carrier.
    ledge_end = DISPLAY_BOTTOM - DISPLAY_INSERTION_PLAY
    assert ledge_end - CARRIER_Y0 >= 0.9, "Insufficient width under carrier"
    return yz_prism([
        (WALL - 0.25, CARRIER_Z - 4.0),
        (ledge_end, CARRIER_Z - 0.65),
        (ledge_end, CARRIER_Z),
        (WALL - 0.25, CARRIER_Z),
    ], x, x + 4.1)


def frame():
    body = rounded_prism(0, 0, 0, WIDTH, HEIGHT, LID_Z, RADIUS)
    cavity = rounded_prism(WALL, WALL, FRONT, WIDTH - WALL, HEIGHT - WALL,
                           LID_Z + 1, RADIUS - WALL)
    window = rounded_prism(WINDOW_X - WINDOW_WIDTH / 2, (HEIGHT - WINDOW_HEIGHT) / 2,
                           -0.5, WINDOW_X + WINDOW_WIDTH / 2,
                           (HEIGHT + WINDOW_HEIGHT) / 2, FRONT + 0.55, 0.85)
    # The shared USB window leaves room for overmoulds and unknown port spacing.
    usb = yz_prism([
        (8.9, 6.8), (39.1, 6.8), (39.1, 18.3), (24, 32.9), (8.9, 18.3),
    ], WIDTH - WALL - 0.3, WIDTH + 0.5)
    reliefs = [
        box(x - 0.45, WALL - 0.85, LID_Z - 5.2,
            x + 11.05, WALL + 0.3, LID_Z - 2.55)
        for x in (18, 71)
    ]
    flex_socket = box(CARRIER_TAB_X + 11.3, WALL - 0.80, CARRIER_Z - 0.24,
                      CARRIER_TAB_X + 14.3, WALL + 0.4, CARRIER_Z + 1.58)
    releases = [box(45, -0.3, LID_Z - 2.1, 55, WALL + 0.35, LID_Z + 0.5)]
    vents = [
        box(x, -0.2, z, x + 2.2, WALL + 0.4, z + 10)
        for x in (13, 17, 21, 25, 29)
        for z in (12, 25)
    ]
    back_wall_vents = [
        box(-0.2, y, z, WALL + 0.4, y + 2.2, z + 10)
        for y in (11, 15, 19, 23, 27)
        for z in (12, 25)
    ]
    body = subtract(body, cavity, window, usb, flex_socket, top_half(flex_socket),
                    *reliefs, *(top_half(p) for p in reliefs),
                    *releases, *vents, *back_wall_vents)

    pegs = []
    for x, y in DISPLAY_CENTERS:
        pegs.extend([
            cylinder(x, y, FRONT - 0.12, DISPLAY_SEAT - FRONT + 0.12, 2.05),
            cylinder(x, y, DISPLAY_SEAT - 0.12, 3.02, DISPLAY_PIN_RADIUS),
            cylinder(x, y, DISPLAY_SEAT + 2.76, 0.32, DISPLAY_PIN_RADIUS,
                     DISPLAY_LATCH_RADIUS),
            cylinder(x, y, DISPLAY_SEAT + 3.08, 0.67, DISPLAY_LATCH_RADIUS, 1.02),
        ])
    ribs = [support_rib(x) for x in RETAINING_X + (36, 55)]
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


def rear_lid():
    # Lid is modeled in printing orientation, outer face on the bed.
    plate = rounded_prism(0, 0, 0, WIDTH, HEIGHT, LID, RADIUS)
    tabs = []
    for x in (18, 71):
        body = box(x, WALL + 0.22, LID - 0.12, x + 10.5, WALL + 1.55, LID + 6.0)
        catch = yz_prism([
            (WALL + 0.45, LID + 2.9), (WALL + 0.22, LID + 2.9),
            (WALL - 0.48, LID + 3.45), (WALL - 0.48, LID + 4.15),
            (WALL + 0.24, LID + 5.15), (WALL + 0.45, LID + 5.15),
        ][::-1], x + 1.2, x + 9.3)
        tabs.append(union(body, catch))
    return union(plate, *tabs, *(top_half(p) for p in tabs))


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
    return union(plate, *rail_pieces, esp_stop, top_half(esp_stop),
                 sensor_stop, arm, top_half(arm))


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
    print(f"Free depth from nominal PCB component face to lid: "
          f"{LID_Z - (CARRIER_Z + PCB_FLOOR + PCB_THICKNESS):.2f} mm")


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
