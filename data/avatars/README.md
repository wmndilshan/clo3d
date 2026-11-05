# Avatar assets

`antonia-low.obj` is the low-resolution Antonia Polygon human mesh, vendored
for the desktop garment fitting scene.

- Source: https://github.com/odf/Antonia.Polygon-1.2-MeshOnly
- License: CC0 1.0 / public domain
- Local license copy: `ANTONIA_CC0_LICENSE.txt`
- Runtime scale: 2.5 source units to approximately 1.75 metres

The desktop application imports this asset through `ObjImporter` with the
strict validation path plus opt-in ear-clipping for non-convex authored faces.
