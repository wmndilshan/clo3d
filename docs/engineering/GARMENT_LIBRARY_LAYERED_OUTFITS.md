# Garment Library: Layered Outfits

Status on 2026-11-10. **None of the new layered combinations has been built or tested.** These are underwear + trousers, salwar kameez (+ dupatta), lungi + undershirt, abaya or burqa + inner garment, hijab + outer garment, a military shirt + trousers (+ boots), and a long frock + underwear or a shawl. Their component garments do not exist yet, except the boxer shorts.

Existing layered outfits that keep passing on the current source:

- the saree outfits;
- `test_layered_outfit`, which passed in the full CTest run (234 s). It was a historical failure; it was checked on the current source rather than assumed unrelated;
- the school uniform's frock/tie layer pair.

**Approach for new combinations:** use `ClothCollisionConfig::layerPairs` within one garment, or the `SareeOutfit` multi-garment simulation, with collision pairs chosen per combination from measurement, not enabled globally (GARMENT_LIBRARY_ARCHITECTURE.md). The first candidate is boxer shorts under the jeans or shorts. It needs a two-garment simulation path for trouser-block garments, which does not exist yet.

## 2026-11-10 (briefs)

Briefs under trousers: **not tested.** As above, no two-garment simulation path exists for trouser-block garments.
