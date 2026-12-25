# Garments from a design description

Source: [GarmentComposer.h](../../cpp/fitting/GarmentComposer.h), command `compose_garment` in [PatternCommands.h](../../cpp/fitting/PatternCommands.h). Added in Phase 17; construction details, seams that behave like sewn cloth and contact friction in Phase 18; bust darts, slim legs and garments that move on the body in Phase 19.

A design is a small object. The composer turns it, together with the avatar's measurements, into an ordinary pattern document: pieces with curved edges, seams, grain, placement around the body and fabrics. Nothing downstream knows that a pattern was composed. It is edited, saved, fitted, simulated and drawn like one that was drawn by hand.

```json
{"op": "compose_garment", "design": {"type": "jumpsuit", "shoulders": "left", "inseam": 0.08, "fabric": "silk_like", "color": [0.7, 0.1, 0.1]}}
```

| Property | Values |
|---|---|
| `type` | `top`, `dress`, `skirt`, `trousers` (also shorts), `jumpsuit` (also playsuits) |
| `neckline` | `crew`, `scoop`, `v`, `boat`, `square` |
| `shoulders` | `both`, `left`, `right` (one shoulder, the wearer's), `none` (strapless) |
| `sleeve_left`, `sleeve_right` | `none`, `cap`, `short`, `elbow`, `long` |
| `neck_depth`, `strap_width` | metres |
| `chest_ease`, `waist_ease`, `hip_ease`, `leg_ease` | share of the body girth: 0.08 is 8 % wider than the body |
| `torso_ease` | jumpsuit: extra length from shoulder to crotch, metres (0.06 unless said) |
| `length` | skirt: waist to hem. Top: below the natural waist. Metres |
| `inseam` | crotch to hem, metres; 0.70 and more is full length |
| `flare` | hem girth minus hip girth, metres |
| `waist_height` | skirt, trousers: `mid` (at the hip bones), `high` (the natural waist) |
| `waist_finish` | skirt, trousers: `elastic` (held by its own edge), `band` (a double waistband) |
| `bust_dart` | bodices: `auto` (a side bust dart in woven cloth, none in jersey), `side`, `none` |
| `leg_shape` | trousers, jumpsuit: `straight`, `slim` (full length only) |
| `darts` | dress, skirt: `none`, `waist` (front and back, on both sides of a waist seam) |
| `gather` | dress, or a skirt with a band: the skirt's waist edge is cut 1.0 to 1.5 times as long and drawn up |
| `cuffs` | `none`, `band`: sleeves gathered into a double cuff, which is part of the sleeve length |
| `collar` | `none`, `stand`: needs both shoulders and a crew neckline |
| `closure` | `none`, `zip_back`, `zip_front`: the panel is cut in two; not in front of a V-neck |
| `seat_rise` | legs: extra length at the centre back, metres (0.04 unless said) |
| `fabric`, `bottom_fabric`, `color`, `bottom_color` | physical preset (estimated values), `[r, g, b]` in 0-1 |

A part the garment has no place for (cuffs without sleeves, darts together with gathers) is an error with the reason.

**Ease of legs.** Legs that say nothing get 50 % at the thigh and 23 % at the hip for full-length trousers, 42 % and 20 % for full-length one-piece garments, 30 % and 18 % for shorts. Phase 17 used 16 % and 8 %, which fitted standing and bound in a squat.

**Slim legs** (`leg_shape: slim`) get 28 % at the thigh, 16 % at the hip, at least 55 cm at the knee and 38 cm at the hem: the least room found with which a woven leg passes a squat with margin. Closer values can be given; the composer then warns that a woven leg may bind.

Unknown properties, unknown choices and numbers outside their range are errors. They are never clamped silently.

## Rules

- **Undo and preview** work as for every design command: one revision, checked before it is applied.
- **Hand edits are protected.** The design is stored in `pattern.design`. Any later change to a piece or seam marks it `edited`. Composing over an edited pattern is refused (`HAND_EDITS`) unless the command says `"replace_edits": true`.
- **Assistant**: a language model changes an open design with the tool `change_garment`, which holds only what changes. The agent ([design_changes.py](../../python/agent/design_changes.py)) copies the rest of the design from the document and turns the call into a preview and an apply that needs approval, both `compose_garment`. Hand edits stay protected by the engine.
- **Outfits**: the document's own settings apply to every garment in it; the switches are in the outfit panel under "Seams and friction". `add_garment` takes a `design`; `garment_command` reaches `compose_garment` for one garment of the outfit.

## How the bodice is shaped

These lengths come from the avatar's measured outline. No constant is tuned to a garment.

| Part | Rule | Without it |
|---|---|---|
| Waist edge, hem of a top | the front and back are longer at the centre than at the sides by the extra length of a taut tape over the bust and over the shoulder blades (5.5 cm and 3.7 cm on this avatar) | the waist seam was pulled 5 to 7 cm up in front, and 3 cm of spare side seam stood out under the arms |
| Side seam | passes through the body's girth, plus the ease, at one third and two thirds of its height | the panel had 29 cm per quarter where the body has 22 cm; the rest stood out like wings |
| Top edge without shoulders | the girth of the body at that height, plus the ease | too wide for the edge that holds the garment up |
| Skirt of a dress | laid out below the bodice's lowest point before sewing | the waist seam started folded under: up to 94 crossing triangles, now 0 |

**Bust dart.** The front is cut longer by what the bust needs, and that length is taken up in the side seam by a dart that points at the bust. Its two legs are equally long. It gives the front the shape of a tailored bodice. It does not lower the measured stretch: 2.9 % with and without it on a woven dress at rest, 8.8 % with and 7.2 % without in Walk. What lowered the stretch of the bodice is the way seams meet the body (`joinedSeams`, below). On bodies whose bust needs no extra length, none is cut.

## Placement and seams added for it

| Item | Purpose |
|---|---|
| Placement `sleeve` | a tube around the upper arm, in the A-pose |
| Placement `leg` | front and back panels around one leg, joined at the centre through the crotch |
| Placement `wrap` | a panel that follows the body's cross-section (skirts, strapless bodices) |
| Seam `ply` | one more layer on an edge that is already sewn. Without it a second seam on an edge is an error |
| Seam `gather` | along the stitch line the longer edge is drawn up to the length of the shorter one |
| Seam `closure` | `zip`: an opening. It is sewn shut in the simulation and drawn with teeth and tape stitching |
| Edge `faced` (`set_edge_facing`) | a facing: one more layer of cloth, 4 cm deep. The composer faces open neck and armhole edges of woven bodices |
| Piece `layers` (`set_piece_layers`) | 1 to 4 loose layers: mass and stiffness are multiplied. Interfacing and quilting are not modelled |

## Seams and friction

Two document settings, off by default and on for garments the designer creates. Older documents build exactly as before.

| Setting | What it does | Basis |
|---|---|---|
| `simulation.pressedSeams` | the cloth on both sides of a seam bends across it with twice the fabric's stiffness, instead of turning like a hinge; sewn points of a held waist are bound at one point; a held waist or waistband is spread evenly round the body's convex outline and held at its height before the rest is sewn to it; one seam pass after contact | an estimate from the construction: a pressed seam has its allowances as extra layers |
| `simulation.contactFriction` | cloth slides on the skin as far as contact pressure lets it (Coulomb), instead of losing 30 % of its slip in every substep | `skinFriction` of each fabric is an estimate; no measured value is used |

## Joined seams and moving on the body

Two more document settings (Phase 19), off by default and on for garments the designer creates. Documents saved before keep their behaviour.

| Setting | What it does |
|---|---|
| `simulation.joinedSeams` | the points sewn into one stitch meet the body as one point. Before, the two sides were pushed apart by contact and pulled together afterwards, which put tension into armholes and side seams that nothing balanced |
| `simulation.movingFit` | cloth and waist slide when they are pulled hard enough; see below |

`movingFit` contains:

- **Friction against tension.** Cloth stays on the skin only as far as friction can hold its pull. Friction is measured against the skin's own motion in every substep.
- **A waist that rides.** A closed waist slides down and tilts as one ring when the pull on it exceeds its grip. It never waves. Lower down the body is wider: the ring tightens, pushes back up and grips harder, and stops there. An elastic edge is taut from the start and gives easily. A doubled or faced band is firm and first uses up its ease. It does not climb back when the wearer stands up. The upper edge of a strapless garment stays where it was fitted, as if boned.
- **Squeezed cloth** between an arm and the trunk rests halfway between them when two contact offsets do not fit.
- **Legs are put in one each.** While the seams close, the cloth of each leg stays on its own side of the body's middle.
- **In outfits**, the outer garment is also kept off the points and edges of the inner one, so a waistband does not come through the top. The garments keep 9 mm between them instead of 6 mm, because the outer one also has to clear the raised edges of the inner one.

**These numbers are estimates**, not measurements: grip of a resting band 5 N per metre, resistance of an elastic 30 N and of a sewn band 200 N (at twice its length), friction 0.4, largest slide 8 cm. The result depends on them: with twice the grip, slim trousers reach 20.9 % in a squat and exceed the limit of 20 %.

## Meshing

If the ordinary mesher cannot reproduce a piece's outline at any rotation, the piece is meshed again with the outline as fixed edges ([ConstrainedTriangulation.h](../../cpp/garment/ConstrainedTriangulation.h)). This is a last resort inside `buildGarment`, noted in the document's build notes, so garments that already built keep their exact mesh.

## Self-contact

`simulation.selfCollision` (off by default, on for garments the designer creates) stops folds from passing through each other. It uses the existing cloth-triangle contact at its usual 3 mm, with one addition, `weldSeams`: particles sewn together are one point. Contact ignores a seam's own two sides, and a push on one sewn particle moves the whole group. Without the second rule contact opened the crotch seams of trousers by 3.6 mm and of a long jumpsuit by 8.5 mm; with it they stay as closed as without contact.

After contact, the cloth it moved is checked against the body once more, because a push away from a fold can end inside the skin (15.8 mm on a walking dress before, 8.0 mm now). Where such a push would move a sewn point into the body, the push is dropped for the whole sewn group, so the seam stays closed.

Measured after 420 fitting steps at 25 mm spacing:

| Garment | Crossing triangles, off / on | Largest seam gap, off / on |
|---|---|---|
| Very full skirt (1.8 m extra hem) | 285 / 42 | 0.00 / 0.95 mm |
| Trousers | 11 / 2 | 0.01 / 0.01 mm |
| V-neck playsuit | 10 / 2 | 0.18 / 0.18 mm |
| Long jumpsuit, short sleeves | 0 / 0 | 0.23 / 0.22 mm |
| Strapless dress | 0 / 0 | 0.06 / 0.07 mm |
| Long-sleeved dress | 0 / 0 | 0.02 / 0.02 mm |

- It reduces crossings and does not guarantee none. It costs about 65 % more fit time.
- 5 mm gave mixed results and was not adopted: fewer crossings on the full skirt (12) and trousers (0), more on the playsuit (8), and a worse overall score on the full skirt.
- Contact inside the solver iterations tore the garment (seam gap 67-69 mm) and was rejected.

## Not covered

- No buttons, pockets, lapels, linings, pleats or grading. The blocks are simplified.
- A zip is an opening in the pattern. It is not opened and closed in the simulation. The composer says when a dress or jumpsuit without an opening would have to stretch to be put on, and by how much.
- A waist slides at most 8 cm and does not climb back by itself. Without `movingFit` it is bound to the skin.
- The flare of a skirt is cut in at the side seams and falls into a fold there.
- Skirts with more than about 1.2 m of extra hem can hang up on themselves in light cloth.
