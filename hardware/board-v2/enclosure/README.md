# Enclosure for board v2

Two-part 3D-printed case for the ESPCanBox board v2 (100 × 77 mm, 4 layers). Black PETG with a white
logo inlay on the roof. Status: **designed and checked in software, first print pending.**

![preview](preview.png)

| File | Content |
|---|---|
| `enclosure_bottom.3mf` / `.stl` | bottom part, printed floor down |
| `enclosure_top_2colors.3mf` | top part printed roof down, with the logo inlay as a second part (filament 2) |
| `enclosure_top.stl`, `enclosure_top_logo_inlay.stl` | the same top part as two meshes, in print orientation |
| `gen_enclosure.py` | generator (Python + manifold3d); every dimension is a named constant with its source (comments in Polish) |
| `preview.png`, `preview_openings.png` | renders |

Regenerate: `uv run --with manifold3d --with numpy python gen_enclosure.py`

## Design
- Outside **109.4 × 86.4 × 36.2 mm**. Walls 4.2 mm, floor 3.36 mm, roof 3.78 mm (multiples of a 0.42 mm line).
- Split at the underside of the board: the bottom is a tray with a ledge, six supports and the insert posts; the top
  is the whole shell, so every connector opening is closed on all four sides.
- Held by three **M3 × 30** DIN 912 screws from the top, through the board holes, into M3 × 5.7 heat-set inserts in
  the bottom. Screw heads sit flush with the roof. Screw tubes and posts are joined to the walls (no free-standing
  towers). A tongue and four light snaps hold the top before the screws go in.
- Styling inspired by a ribbed Seeed XIAO ESP32S3 case (own geometry, no files copied): vertical grooves
  2.0 × 0.5 mm on all four walls. The groove pitch is chosen per wall (6.21 / 5.57 / 5.71 mm) so that every
  connector opening sits symmetrically between grooves. Openings have a soft 72° lead-in. Roof grooves run along
  the long side; every second one has a through slot for ventilation. The logo plate carries the ESPCanBox
  connector icon (see `hardware/brand`, CC BY 4.0).

## Printing (Bambu X1C, 0.4 mm nozzle, 0.2 mm layers)
- No supports. Every downward-facing surface is steeper than 70° from horizontal or a bridge of at most 2.4 mm;
  shallower chamfers (55°) left loose single lines in an earlier test print.
- Wall order inner/outer (inner/outer/inner gave more stringing and blobs in PETG).
- The logo is in the first three layers of the top part only (three filament changes).
- Re-slice the 3MF files for your own printer profile.

## Checked in software
| Check | Result |
|---|---|
| Collisions with the board (151 parts from the KiCad 3D models) | 0 |
| Load test, linear FEA, 1 mm mesh, PETG E = 2 GPa | roof 100 N: 0.70 mm; sides 2 × 100 N: 0.10 mm; floor 100 N: 0.15 mm; highest stress between layers 10.2 MPa (roof) |
| Overhangs | only the 70° roof chamfer and short bridges |

## To check on the first print
Wire entry height of the screw terminals (J5), the harness plug with latch (J1), the height of the wires leaving
the XH plugs, and the height of the PTC fuse F1 after soldering (a pocket in the roof allows 25.4 mm).
