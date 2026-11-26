"""GM-13 (Facility Finale 5.3): floor policy of the clips that are NOT authored on one flat floor at Y 0
and have no port/tools generator FLOOR table (check_plausible / check_stored read this).

  "room"      clip-space anim that leaves its start floor (falls / jumps between room levels). The flat-floor
              and stock-dY tests do not apply; contact is verified against the real room geometry by the
              generator (ark/anim_pipeline/finale_anims/flib.report: 0 mm floor / wall interpenetration
              beyond the 25 mm capsule skin), and the per-frame root drop must stay under free fall:
              |dY| <= 1.1 * sqrt(2 g h), h = highest - lowest root Y, g = 10.9 raw / frame^2 (30 fps).
  ("end", y)  the game moves the chr ground during the clip (heli cabin floor -> snow): only the last
              frame has to stand on y (same rule as a generator FLOOR ("end", y)).
"""
import math

G_RAW = 9810.0 / 900.0

EXTERNAL = {
    "r65_stair_fall": "room",       # balcony -> down the room-65 stair flight (GM-9, FINALE_SPEC 2.6)
    "r65_rail_fall": "room",        # over the balcony railing onto the hall floor ~4.8 m below
    "p3_glass_jump": "room",        # room-62 window -> catwalk -> hall floor ~4.5 m below
    "bond_heli_cabin": ("end", 0.0),  # SurBunk: cabin floor (0.80 m) -> snow, game re-grounds the chr
    "bond_heli_jump": ("end", 0.0),
}


def freefall_dy(root_ys):
    h = max(root_ys) - min(root_ys)
    return 1.1 * math.sqrt(2.0 * G_RAW * max(0.0, h))
