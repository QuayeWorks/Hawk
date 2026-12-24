# QW Hawk v1.0 · Render notes

The [gallery](../README.md) uses both December 24, 2026 EasyEDA Pro STEP exports. Open CASCADE supplied the assembly transforms, solid geometry and surface groups. Blender rendered the boards, with solder mask colors, metal finishes and lighting chosen for readability. The Rev 4 layout supplies the exposed pad masks and the coordinates used for callouts. The [QuayeWorks logo](images/QuayeWorks.png) is the original artwork.

## What the views show

- [Flight controller](images/Hawk-Flight-3D.png) · [USB probe](images/Hawk-Probe-3D.png) · [Card socket](images/Hawk-Card-3D.png)
- [Power and I/O](images/Hawk-Power-3D.png) · [Top view](images/Hawk-Power-Top-3D.png)
- [Two-board view](images/Hawk-Boards-3D.png) · [Exploded stack](images/Hawk-Stack-3D.png) · [README banner](images/QW-Hawk-v1.0.png)
- [Bench checks](images/QW-Hawk-Bench-Checks.png) · [Circuit review](QW-Hawk-Circuit-Review.pdf)

The exploded view leaves an illustrative gap and mirrors PCB2 by turning it over so the rear headers face each other. Use measured hardware and mechanical drawings to design an enclosure. The images do not establish connector engagement, component clearances or thermal performance.

## Model differences

The [origin comparison](../hardware/STEP-placements.csv) covers 163 modeled references on PCB1 and all 74 references on PCB2. For each matched item, the planar distance between its STEP origin and its rounded layout center is below 0.025 mm. This compares placement origins only. A model can be the wrong size at the right location.

- **PCB1 U3** · The export places the SOT-223 regulator at the correct origin but its body is about 27.96 mm long. The model lead pitch is about 9.89 mm. Its Rev 4 footprint has 2.30 mm spacing. For the images only, the model was centered, seated and uniformly scaled by approximately 0.2325 to match the pad pitch. Correct the 3D model association or scale before using this export for mechanical fit tests.
- **PCB1 U14, H15 and H16** · These have valid layout footprints and no solid bodies in the supplied export. The renders leave these spots visible. Include the components according to the design. The twelve TP references are exposed pads.
- **PCB2 D1–D5** · The package stripes and the layout polarity markings are on the pad 1 side. The original A/K text survives in the pin map for traceability. The corrected interpretation appears in its Note column.

## Stripe check

Distances are in millimeters in the board plane. X increases to the right and Y toward the input holes. For each SS34-MS instance the center of the stripe’s bounding box was transformed to board coordinates and compared with the two copper pad centers. The stripe is offset inward from the pad center on the molded body.

| Ref | Stripe X | Stripe Y | Distance to pad 1 | Distance to pad 2 |
| --- | ---: | ---: | ---: | ---: |
| D1 | 10.353 | 31.178 | 0.533 | 3.326 |
| D2 | -18.161 | 11.811 | 0.532 | 3.326 |
| D3 | -13.686 | -39.285 | 0.533 | 3.326 |
| D4 | 26.953 | -21.435 | 0.532 | 3.326 |
| D5 | 20.000 | 6.414 | 0.533 | 3.326 |

The inspection applies to design data. Check actual part markings and machine placement rotations before power. No source EDA or STEP file was modified.

## Source file fingerprints

SHA-256 identifies the three private source exports used to prepare this documentation. They remain separate from the public image bundle.

```text
e63a98d4c736786e54dd82f4ac7f6e1ffea18a7da23a2f9c32975ee86343d3d2  Hawk_H7_FC_Rev4_USB(1).epro2
f84075f13fd0d4d9ae6c0de0a83c2a0b45d05ed8eb346196523e8ef9623725b1  3D_PCB1_2026-12-24.step
410264c518ca3d25c4bd2ce89ad56b085e14e61b15d9165aa8a2aeae70375dd3  3D_PCB2_2026-12-24.step
```
