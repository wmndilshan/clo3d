# Measured fabrics

Source: [MeasuredFabric.h](../../cpp/fitting/MeasuredFabric.h), [FabricMeasurementData.h](../../cpp/physics/FabricMeasurementData.h), command `set_fabric_measurement` in [PatternCommands.h](../../cpp/fitting/PatternCommands.h). Added in Phase 19.

A fabric starts with an estimated preset. It can also carry a laboratory record. The values the record has then replace the preset's, one by one, and the application says for each value where it comes from.

| Source | Meaning |
|---|---|
| `measured` | read from the record |
| `derived` | computed from the record by the rule shown with the value |
| `estimated` | the record does not have it; the preset's value, or a stated rule |

**A record makes the cloth's numbers traceable. It does not validate a garment.** That needs a finished garment compared with a real one. The fabric's status is at most "measured, unverified"; no command raises it.

## What is read

| Property | From the record | If missing |
|---|---|---|
| Weight | `areal_density` | preset |
| Stretch, warp and weft | force per width of the tensile curve at the largest strain up to 5 %, divided by that strain (derived) | preset |
| Shear | `shear_measurement.shear_rigidity` | a tenth of the mean stretch stiffness (estimate), with a warning |
| Bending, warp and weft | `bending_measurements[].flexural_rigidity`, or from a cantilever reading: weight x (overhang / 2)^3 (derived) | preset |
| Friction on skin | `friction_measurements[]` with `against: "skin"` | preset |

Stretch is linear per direction in the solver. The curve's stiffening beyond 5 % is not used. Hysteresis, thickness, creep and wetness are not simulated.

Two optional parts were added to the record format, so older records stay valid:

```json
"shear_measurement": {"test_method": "KES_FB3_SHEAR", "shear_rigidity": {"value": 60.0, "unit": "N/m"}},
"friction_measurements": [{"against": "skin", "test_method": "sled", "coefficient": 0.33}]
```

The numbers in this example show the format. They are not data.

## Using it

- **Application:** Fabrics tab, or Fabric library in the pattern panel, "Measured properties": choose a record of the library or load a file. The table shows value and source; the pointer on a source shows the test method or rule. "Compare with the readings" pulls simulated strips beside the measured points. "Back to the preset" removes the record.
- **Command:** `{"op": "set_fabric_measurement", "fabric": "f1", "record": {...}}`. `record` can also be the id of a record in `data/fabrics`, or `null` to remove it. It can be undone and previewed like every design command. Choosing another preset removes the record.
- **Assistant:** `list_fabric_records` and `check_fabric_record` (read only), then the command above, which needs approval.
- **Engine:** `fabric_records`, `fabric_measurement_check`.

The record is stored in the document (`physical.measurement`), so the garment builds the same without the file. A document whose status does not match its record's origin is refused.

## Records that come with the application

| Record | Origin | Note |
|---|---|---|
| `TRI_KES_COTTON_TWILL_79` | literature, unverified | **contradicts itself**: it states a 5 % secant modulus of 1,850 N/m in the warp, its own curve gives 2,840 N/m; the weft differs too. The curve is used and a warning shown |
| `CSIRO_FAST_WOOL_SUITING_W01` | literature, unverified | curve points reconstructed from a summary |
| `SYNTHETIC_FIXTURE_C1`, `SYNTHETIC_ORTHOTROPIC_FIXTURE_O1` | synthetic | for tests; shown as synthetic |

None has measured shear or skin friction. No new measurement was made in Phase 19.
