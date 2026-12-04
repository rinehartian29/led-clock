# Enclosure

The housing is 3D printed in PLA. I modeled it in Autodesk Inventor and sliced it in PrusaSlicer for a Prusa XL (5-toolhead).

![Enclosure parts](../../images/enclosure-parts.png)

## Parts

| Part | Size (mm) | Files |
|---|---|---|
| Housing | 254 × 101.6 × 90.7 | `cad/front.ipt`, `stl/front.stl` |
| Back lid (screw holes + cable hole) | 251.1 × 98.7 × 2.9 | `cad/lid.ipt`, `stl/lid.stl` |
| Segment insert, one per segment | 34.4 × 6.6 × 15.2 | `cad/LED_inserts.ipt`, `stl/LED_inserts.stl` |
| Colon insert (round) | Ø 9.8 × 15.2 | `cad/Segment_hole.ipt`, `stl/Segment_hole.stl` |
| Two-digit layout template | 101.6 × 112.8 × 1.0 | `cad/template.ipt`, `stl/template.stl` |
| Segment and colon sketches | — | `cad/segment.ipt`, `cad/Colon.ipt` |
| Full assembly | — | `cad/Clock.iam` |

## How it goes together

The segment windows on the face of the housing are white so they diffuse the LEDs into solid bars. Each segment gets a light-guide insert holding a 5-LED piece of strip, and the template keeps the inserts spaced while they're wired. Heat-set brass inserts in the housing corners take the screws for the back lid.

![Printed parts](../../images/build/20260929_103308.jpg)
![Heat-set inserts](../../images/build/20260929_113615.jpg)

## Printing

- `print/LED_inserts_plate.3mf`: the PrusaSlicer project with the full plate of inserts (plus the other parts). 0.4 mm nozzle, 0.2 mm layers, 15% infill, 220 °C / 60 °C bed, supports on.
- `print/LED_inserts_0.4n_0.2mm_PLA_XLIS_13h55m.bgcode`: the sliced file for a Prusa XL (about 14 hours).
- `print/template.3mf`: the layout template.

The `.stl` files print on any printer; the `.ipt`/`.iam` files are the editable Inventor sources.

## Design timeline

The enclosure came first: the template and inserts were sliced in late September 2026, before the electronics and firmware started at the end of October.
