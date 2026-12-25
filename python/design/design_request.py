"""
Reading a garment request in plain English into design descriptions (Phase 17).

A deterministic word-list reader, not a language model. It is what the assistant uses without a configured model (mock
mode) and the fallback when a planner passes the request text without structured garments. Everything it had to assume
and everything it recognised but the engine cannot make is returned, so that the answer can say so.

A design is the object the C++ composer takes (cpp/fitting/GarmentComposer.h); the C++ parser is authoritative.
"""
import re
from dataclasses import dataclass, field
from typing import Any, Dict, List, Optional, Tuple

CHOICES: Dict[str, Tuple[str, ...]] = {
    "type": ("top", "dress", "skirt", "trousers", "jumpsuit"),
    "neckline": ("crew", "scoop", "v", "boat", "square"),
    "shoulders": ("both", "left", "right", "none"),
    "sleeve_left": ("none", "cap", "short", "elbow", "long"),
    "sleeve_right": ("none", "cap", "short", "elbow", "long"),
    # construction (Phase 18)
    "waist_height": ("mid", "high"),
    "waist_finish": ("elastic", "band"),
    "darts": ("none", "waist"),
    # shaping (Phase 19)
    "bust_dart": ("auto", "none", "side"),
    "leg_shape": ("straight", "slim"),
    "cuffs": ("none", "band"),
    "collar": ("none", "stand"),
    "closure": ("none", "zip_back", "zip_front"),
}
RANGES: Dict[str, Tuple[float, float]] = {   # clo3d::compose::numericRanges()
    "neck_depth": (0.02, 0.24), "strap_width": (0.03, 0.12), "chest_ease": (0.0, 0.40), "waist_ease": (0.0, 0.60),
    "hip_ease": (0.0, 0.40), "leg_ease": (0.08, 0.60), "torso_ease": (0.0, 0.12), "length": (0.10, 1.10), "inseam": (0.05, 0.80), "flare": (0.0, 2.0),
    "seat_rise": (0.0, 0.08), "gather": (1.0, 1.5),
}
DEFAULTS: Dict[str, float] = {"chest_ease": 0.08, "waist_ease": 0.08, "hip_ease": 0.08, "leg_ease": 0.16, "torso_ease": 0.04, "flare": 0.30, "inseam": 0.10,
                              "seat_rise": 0.04, "gather": 1.0, "strap_width": 0.055}

EASES = ("chest_ease", "waist_ease", "hip_ease", "leg_ease", "torso_ease", "seat_rise")
_BODICE = ("top", "dress", "jumpsuit")
_SKIRT = ("dress", "skirt")
_LEGS = ("trousers", "jumpsuit")

# garment word -> type and what the word itself implies
_GARMENTS: Tuple[Tuple[str, Dict[str, Any]], ...] = (
    (r"play ?suits?|rompers?", {"type": "jumpsuit", "inseam": 0.08}),
    (r"(?:one|all)[- ](?:piece|in[- ]one)", {"type": "jumpsuit"}),
    (r"boiler ?suits?|coveralls", {"type": "jumpsuit", "inseam": 0.75, "sleeve_left": "long", "sleeve_right": "long"}),
    (r"jump ?suits?|overalls", {"type": "jumpsuit", "inseam": 0.75}),
    (r"gowns?", {"type": "dress", "length": 1.0}),
    (r"sun ?dress(?:es)?", {"type": "dress", "neckline": "scoop"}),
    (r"dress(?:es)?|frocks?", {"type": "dress"}),
    (r"skirts?", {"type": "skirt"}),
    (r"bermudas?(?: shorts)?", {"type": "trousers", "inseam": 0.33}),
    (r"shorts|cut-?offs", {"type": "trousers", "inseam": 0.10}),
    (r"culottes", {"type": "trousers", "inseam": 0.50, "leg_ease": 0.58}),
    (r"jeans", {"type": "trousers", "inseam": 0.75, "fabric": "denim"}),
    (r"leggings", {"type": "trousers", "inseam": 0.75, "leg_shape": "slim", "fabric": "cotton_jersey"}),
    (r"(?:pyjama|pajama|lounge) bottoms", {"type": "trousers", "inseam": 0.75}),
    (r"trousers|pants|slacks|joggers|chinos|khakis", {"type": "trousers", "inseam": 0.75}),
    (r"tees?|t-?shirts?", {"type": "top", "neckline": "crew", "sleeve_left": "short", "sleeve_right": "short", "fabric": "cotton_jersey"}),
    (r"tube ?tops?", {"type": "top", "shoulders": "none"}),
    (r"cami(?:sole)?s?", {"type": "top", "neckline": "scoop", "strap_width": 0.03}),
    (r"tank(?: top)?s?|vests?", {"type": "top", "neckline": "scoop"}),
    (r"blouses?|shirts?|tunics?|sweaters?|jumpers?|sweatshirts?", {"type": "top", "sleeve_left": "long", "sleeve_right": "long"}),
    (r"tops?|bodices?", {"type": "top"}),
)
_COLORS: Dict[str, Tuple[float, float, float]] = {
    "black": (0.05, 0.05, 0.06), "white": (0.94, 0.94, 0.92), "ivory": (0.93, 0.90, 0.82), "cream": (0.93, 0.89, 0.78), "beige": (0.80, 0.72, 0.58),
    "grey": (0.50, 0.51, 0.53), "gray": (0.50, 0.51, 0.53), "red": (0.72, 0.08, 0.10), "burgundy": (0.40, 0.05, 0.13), "maroon": (0.40, 0.05, 0.13),
    "pink": (0.92, 0.55, 0.66), "coral": (0.93, 0.45, 0.38), "orange": (0.90, 0.45, 0.10), "yellow": (0.93, 0.80, 0.22), "mustard": (0.78, 0.58, 0.12),
    "green": (0.13, 0.45, 0.24), "olive": (0.38, 0.40, 0.18), "emerald": (0.03, 0.45, 0.32), "teal": (0.05, 0.42, 0.45), "turquoise": (0.15, 0.66, 0.66),
    "navy": (0.07, 0.11, 0.28), "blue": (0.14, 0.30, 0.65), "purple": (0.36, 0.17, 0.52), "lilac": (0.74, 0.64, 0.86), "lavender": (0.74, 0.68, 0.88),
    "brown": (0.36, 0.22, 0.13), "tan": (0.72, 0.55, 0.36),
}
_FABRICS: Tuple[Tuple[str, str, Optional[str]], ...] = (   # words, preset, note when the preset only comes closest
    (r"denim", "denim", None), (r"jersey|knit(?:ted)?|stretch(?:y)?", "cotton_jersey", None),
    (r"silk(?:y)?|satin", "silk_like", None), (r"chiffon|georgette|rayon|viscose", "silk_like", "the silk-like preset is the closest there is"),
    (r"cotton", "woven_blouse", None), (r"linen|poplin", "woven_blouse", "the woven blouse preset is the closest there is"),
    (r"wool(?:len)?|tweed|leather|velvet", "denim", "the engine has no such cloth; denim is the closest in weight"),
)
_NOT_MADE: Tuple[Tuple[str, str], ...] = (
    (r"zips?|zippers?", "zips"), (r"buttons?|buttoned", "buttons"), (r"pockets?", "pockets"), (r"collars?|lapels?", "collars"), (r"hoods?|hooded", "hoods"),
    (r"ruffles?|frills?|ruched|gathers?|gathered", "ruffles and gathers"), (r"pleats?|pleated", "pleats"), (r"darts?", "darts"),
    (r"belts?|sash", "belts"), (r"slits?", "slits"), (r"lace|embroider(?:y|ed)|sequins?|beads?|beaded|crystals?", "surface decoration"),
    (r"lin(?:ed|ing)", "linings"), (r"backless|open back|cut-?outs?", "open backs and cut-outs"), (r"puff(?:ed|y)?|balloon|bell sleeves?|raglan", "shaped sleeve heads"),
    (r"halter(?: ?neck)?", "halter necks"), (r"asymmetric(?:al)? hem|high-low", "asymmetric hems"), (r"print(?:ed)?|floral|striped?|stripes|polka|check(?:ed|ered)|plaid", "printed patterns"),
    (r"cuffs?", "cuffs"), (r"jackets?|coats?|blazers?|hoodies?|cardigans?|waistcoats?", "jackets and coats"),
    (r"bikinis?|swimsuits?|bras?|underwear|lingerie", "swimwear and underwear"),
)
# "remove the ...", "no ...", "without ..."
_NO = r"\b(?:no|without|remove|drop|lose|skip|delete|get rid of|take (?:off|out|away))(?: (?:the|any|an?|its|those|these|all))*(?: more)? "
# What is wrong with a garment, turned into what is asked for: "too tight" asks for "looser".
_TOO: Tuple[Tuple[str, str], ...] = (
    (r"too (?:tight|small|narrow|snug|close)", "looser"), (r"(?:pulls|pulling|digs in|digging in|binds|binding)", "looser"), (r"too (?:loose|big|wide|baggy|large|roomy)", "tighter"),
    (r"too long", "shorter"), (r"too short", "longer"), (r"too (?:low|deep)", "higher"), (r"too high", "lower"),
)
_TO_METRES = {"mm": 0.001, "cm": 0.01, "m": 1.0, "in": 0.0254, "inch": 0.0254, "inches": 0.0254}
_COUNT = {"a": 1, "one": 1, "two": 2, "three": 3, "four": 4, "five": 5, "six": 6, "eight": 8, "ten": 10}
_AMOUNT = r"(\d+(?:\.\d+)?)\s*(mm|cm|m|inches|inch|in)\b"


@dataclass
class DesignRequest:
    designs: List[Dict[str, Any]] = field(default_factory=list)
    explicit: List[List[str]] = field(default_factory=list)   # per garment: the properties the request itself asked for
    assumptions: List[str] = field(default_factory=list)
    not_made: List[str] = field(default_factory=list)


def applies(design: Dict[str, Any], prop: str) -> bool:
    """Whether a property has an effect on this type of garment."""
    t = design.get("type")
    return {
        "neckline": t in _BODICE, "shoulders": t in _BODICE, "sleeve_left": t in _BODICE, "sleeve_right": t in _BODICE, "neck_depth": t in _BODICE,
        "strap_width": t in _BODICE, "chest_ease": t in _BODICE, "flare": t in _SKIRT, "length": t in _SKIRT or t == "top",
        "leg_ease": t in _LEGS, "torso_ease": t == "jumpsuit", "inseam": t in _LEGS, "seat_rise": t in _LEGS, "gather": t in _SKIRT, "darts": t in _SKIRT,
        "cuffs": t in _BODICE, "collar": t in _BODICE, "waist_finish": t in ("skirt", "trousers"), "waist_height": t in ("skirt", "trousers"),
        "bust_dart": t in _BODICE, "leg_shape": t in _LEGS,
    }.get(prop, True)


def default_of(design: Dict[str, Any], prop: str) -> float:
    """The value a property has when the design does not give it (clo3d::compose::parse; legs get ease to sit and squat)."""
    if design.get("type") in _LEGS and prop in ("leg_ease", "hip_ease", "torso_ease"):
        full = float(design.get("inseam", DEFAULTS["inseam"])) >= 0.70
        if full and design.get("leg_shape") == "slim":
            return {"leg_ease": 0.28, "hip_ease": 0.16, "torso_ease": 0.06}[prop]
        trousers = design["type"] == "trousers"
        return {"leg_ease": 0.30 if not full else 0.50 if trousers else 0.42, "hip_ease": 0.18 if not full else 0.23 if trousers else 0.20, "torso_ease": 0.06}[prop]
    if prop == "neck_depth":
        neck = design.get("neckline", "scoop")
        return 0.045 if neck == "crew" and design.get("collar") == "stand" else {"crew": 0.07, "v": 0.16, "boat": 0.04}.get(neck, 0.12)
    if prop == "length":
        return 0.20 if design.get("type") == "top" else 0.55
    return DEFAULTS.get(prop, 0.0)


def _construction(s: str, d: Dict[str, Any]) -> Dict[str, Any]:
    """Construction details a text asks for, where this type of garment has a place for them."""
    t = d["type"]
    a: Dict[str, Any] = {}
    if re.search(_NO + r"(?:\w+ )?(?:zips?|zippers?|closures?|opening)\b", s):
        a["closure"] = "none"
    elif re.search(r"\b(?:zips?|zippers?|zip(?:ped)?[- ](?:up|front|back)|fly)\b", s):
        front = t == "trousers" or re.search(r"\bfront\b[^,.]{0,12}\bzip|\bzip\w*[^,.]{0,24}\bfront\b|\bzip-?up\b", s)
        a["closure"] = "zip_front" if front and not re.search(r"\bback\b[^,.]{0,12}\bzip|\bzip\w*[^,.]{0,24}\bback\b", s) else "zip_back"
    if t in _SKIRT and re.search(r"\b(?:gathers?|gathered|dirndl)\b", s):
        a["gather"] = 1.35
        if t == "skirt":
            a["waist_finish"] = "band"
    elif t in _SKIRT and re.search(r"(?<!bust )\bdarts?\b|\bdarted\b", s) and not re.search(_NO + r"(?:waist )?darts?\b", s):
        a["darts"] = "waist"
    if t in _BODICE and re.search(r"\bbust darts?\b|\bdarts? (?:at|over|under|for|to) the bust\b", s):
        a["bust_dart"] = "none" if re.search(_NO + r"bust darts?\b", s) else "side"
    if t in _SKIRT and re.search(_NO + r"waist darts?\b", s):
        a["darts"] = "none"
    if re.search(_NO + r"darts?\b|\bdartless\b", s):
        a.update({k: "none" for k in ("darts", "bust_dart") if applies(d, k)})
    if t in ("skirt", "trousers"):
        if re.search(_NO + r"waist ?bands?\b", s):
            a["waist_finish"] = "elastic"
        elif re.search(r"\b(?:waist ?bands?|tailored)\b", s) and not re.search(r"\belastic(?:ated)? waist", s):
            a["waist_finish"] = "band"
        elif re.search(r"\belastic(?:ated)?\b|\bpull-on\b", s):
            a["waist_finish"] = "elastic"
        if re.search(r"\bhigh[- ](?:waist(?:ed)?|rise)\b", s):
            a["waist_height"] = "high"
    if t in _BODICE:
        if re.search(_NO + r"cuffs?\b", s):
            a["cuffs"] = "none"
        elif re.search(r"\b(?:cuffs?|cuffed)\b", s):
            a["cuffs"] = "band"
        if re.search(_NO + r"(?:[\w-]+ )?collars?\b", s):
            a["collar"] = "none"
        elif re.search(r"\b(?:stand(?:-up|ing)?|mandarin|nehru|band|grandad) collars?\b", s):
            a.update(collar="stand", neckline="crew")
    return a


def made_by(designs: List[Dict[str, Any]]) -> set:
    """Names in _NOT_MADE that these designs do have."""
    has = lambda k, *v: any(d.get(k) in v for d in designs)
    made = set()
    if has("closure", "zip_back", "zip_front"): made.add("zips")
    if has("darts", "waist") or has("bust_dart", "side"): made.add("darts")
    if has("cuffs", "band"): made.add("cuffs")
    if has("collar", "stand"): made.add("collars")
    if any(float(d.get("gather", 1.0)) > 1.0 for d in designs): made.add("ruffles and gathers")
    return made


def clamp(prop: str, value: float) -> float:
    lo, hi = RANGES[prop]
    return round(min(max(value, lo), hi), 4)


def unsupported(text: str) -> List[str]:
    return [name for words, name in _NOT_MADE if re.search(rf"\b(?:{words})\b", text)]


def _garment_in(segment: str) -> Optional[Tuple[int, int, Dict[str, Any]]]:
    best = None
    for words, implied in _GARMENTS:
        m = re.search(rf"\b(?:{words})\b", segment)
        if m and (best is None or m.start() < best[0]):
            best = (m.start(), m.end(), implied)
    return best


def _attributes(s: str, d: Dict[str, Any], out: DesignRequest) -> Dict[str, Any]:
    """The properties a piece of text asks for, for a garment of d['type']."""
    t = d["type"]
    a: Dict[str, Any] = {}
    if t in _BODICE:
        for words, neck in ((r"v[- ]?neck(?:line)?|plunging", "v"), (r"scoop|u[- ]?neck|round[- ]?neck", "scoop"), (r"boat|bateau", "boat"),
                            (r"square[- ]?neck(?:line)?|square", "square"), (r"crew|high[- ]?neck", "crew")):
            if re.search(rf"\b(?:{words})\b", s):
                a["neckline"] = neck
                break
        if re.search(r"\b(?:deep|plunging|low)\b[^,.]{0,20}\bneck", s) or "plunging" in s:
            a["neck_depth"] = 0.22
        if re.search(r"\b(?:strapless|bandeau|off[- ]the[- ]shoulders?)\b", s):
            a.update(shoulders="none", sleeve_left="none", sleeve_right="none")
            if "off" in s and "strapless" not in s and "bandeau" not in s:
                out.assumptions.append("An off-the-shoulder garment is made strapless.")
        elif re.search(r"\b(?:one|single|a?symmetric(?:al)?)[- ]shoulder(?:ed)?\b", s):
            side = "right" if re.search(r"\bright\b", s) else "left"
            a["shoulders"] = side
            if not re.search(r"\b(?:left|right)\b", s):
                out.assumptions.append("One shoulder: the wearer's left, because no side was given.")
        for words, sleeve in ((r"sleeveless|(?:no|without|remove(?: the)?|take off(?: the)?) sleeves|spaghetti", "none"), (r"cap[- ]sleeved?s?", "cap"),
                              (r"(?:elbow|half|3/4|three[- ]quarter)(?:[- ]length)?[- ]sleeved?s?", "elbow"), (r"short[- ]sleeved?s?", "short"),
                              (r"(?:long|full)(?:[- ]length)?[- ]sleeved?s?", "long")):
            m = re.search(rf"\b(?:{words})\b", s)
            if not m:
                continue
            one = re.search(r"\b(?:one|single|left|right)\b[^,.]{0,14}$", s[:m.start()])
            sides = ("sleeve_right",) if one and "right" in one.group(0) else ("sleeve_left",) if one else ("sleeve_left", "sleeve_right")
            for side in sides:
                a[side] = sleeve
            break
        bare = re.search(r"\bbare (left|right) shoulder\b", s)
        only = re.search(r"\bonly (?:the |on the |one )?(left|right) shoulder\b", s)
        if bare:
            a["shoulders"] = "left" if bare.group(1) == "right" else "right"
        elif only:
            a["shoulders"] = only.group(1)
        if re.search(r"\b(?:spaghetti|(?:thin|narrow|skinny) (?:shoulder )?straps?)\b", s):
            a["strap_width"] = 0.03
        if a.get("shoulders") in ("left", "right"):   # a sleeve needs its shoulder
            a["sleeve_right" if a["shoulders"] == "left" else "sleeve_left"] = "none"
    if t in _SKIRT:
        for words, length in ((r"micro|mini", 0.42), (r"knee[- ]length|knee", 0.58), (r"midi|calf[- ]length|tea[- ]length", 0.80), (r"maxi|floor[- ]length|full[- ]length|ankle[- ]length", 1.0)):
            if re.search(rf"\b(?:{words})\b", s):
                a["length"] = length
                break
        else:   # "a long denim skirt", but not "long sleeves" or "60 cm long"
            m = re.search(r"\b(long|short)\b(?![- ]*sleev)", re.sub(_AMOUNT + r"[ -]*long", " ", s))
            if m:
                a["length"] = 1.0 if m.group(1) == "long" else 0.42
        for words, flare in ((r"full circle|circle", 1.6), (r"full skirt|full-skirted|twirl[a-z]*|swing[a-z]*|skater|flowing|flowy", 1.0),
                             (r"flared?|a-?line", 0.6), (r"pencil|straight|column|bodycon|sheath", 0.05)):
            if re.search(rf"\b(?:{words})\b", s):
                a["flare"] = flare
                break
    if t in _LEGS:
        for words, inseam in ((r"bermudas?|knee[- ]length", 0.33), (r"capris?|cropped", 0.50), (r"hot ?pants|very short", 0.06), (r"shorts?(?![- ]*sleev)", 0.10), (r"full[- ]length|ankle[- ]length|long(?! sleeve|-sleeve)", 0.75)):
            if re.search(rf"\b(?:{words})\b", s):
                a["inseam"] = inseam
                break
        if re.search(r"\b(?:wide[- ]leg(?:ged)?|palazzo|culottes)\b", s):
            a["leg_ease"] = 0.58
        if re.search(r"\bstraight[- ]?(?:leg(?:s|ged)?|cut)\b", s):
            a["leg_shape"] = "straight"
    if t == "top" and re.search(r"\b(?:cropped|crop)\b", s):
        a["length"] = 0.10
    if re.search(r"\b(?:loose|oversized|relaxed|baggy|roomy|boxy)\b", s):
        a.update({k: v for k, v in (("chest_ease", 0.22), ("waist_ease", 0.28), ("hip_ease", 0.28 if t in _LEGS else 0.20), ("leg_ease", 0.58)) if applies(d, k) and k not in a})
    elif re.search(r"\b(?:fitted|tight|slim(?:[- ]fit(?:ting|ted)?)?|close[- ]fitting|snug|bodycon|skinny|tapered|cigarette|drainpipe)\b", s):
        full = float(a.get("inseam", d.get("inseam", DEFAULTS["inseam"]))) >= 0.70
        if t in _LEGS and full:
            a["leg_shape"] = "slim"   # with the least ease a woven leg can squat in
            if re.search(r"\b(?:skinny|tight)\b", s):
                out.assumptions.append("The legs are cut slim, not skin-tight: closer than that a cloth without stretch binds when the wearer squats.")
        legs = (("hip_ease", 0.12), ("leg_ease", 0.22)) if not full else ()
        a.update({k: v for k, v in (("chest_ease", 0.04), ("waist_ease", 0.04)) + (legs if t in _LEGS else (("hip_ease", 0.05),)) if applies(d, k) and k not in a})
    a.update(_construction(s, d))
    if a.get("cuffs") == "band" and all((a.get(k) or d.get(k, "none")) == "none" for k in ("sleeve_left", "sleeve_right")):
        a.update({k: "long" for k, side in (("sleeve_left", "left"), ("sleeve_right", "right")) if a.get("shoulders", d.get("shoulders", "both")) in ("both", side)})
        if a.get("shoulders", d.get("shoulders")) == "none":
            del a["cuffs"]
        else:
            out.assumptions.append("Cuffs need sleeves: long ones were taken.")
    if a.get("closure") == "zip_front" and t in _BODICE and (a.get("neckline") or d.get("neckline")) == "v":
        a["closure"] = "zip_back"
        out.assumptions.append("A zip at the front is not drafted for a V-neck; it was put at the back.")
    for words, preset, note in _FABRICS:
        m = re.search(rf"\b(?:{words})\b", s)
        if m:
            a["fabric"] = preset
            if note:
                out.assumptions.append(f"'{m.group(0)}': {note}.")
            break
    m = re.search(rf"\b({'|'.join(_COLORS)})\b", s)
    if m:
        rgb = _COLORS[m.group(1)]
        if re.search(rf"\b(?:light|pale|pastel)\b[ -]*{m.group(1)}", s):
            rgb = tuple(round(c + 0.5 * (1.0 - c), 3) for c in rgb)
        elif re.search(rf"\b(?:dark|deep)\b[ -]*{m.group(1)}", s):
            rgb = tuple(round(0.55 * c, 3) for c in rgb)
        a["color"] = list(rgb)
    # "60 cm long", "length 60 cm", "inseam of 30 cm"
    for pattern, prop in ((rf"\binseam\b[^\d,.]{{0,8}}{_AMOUNT}", "inseam"), (rf"{_AMOUNT}[ -]*inseam", "inseam"),
                          (rf"\blength\b[^\d,.]{{0,8}}{_AMOUNT}", "length"), (rf"{_AMOUNT}[ -]*(?:long|in length)\b", "length")):
        m = re.search(pattern, s)
        if m and applies(d, prop):
            value = float(m.group(1)) * _TO_METRES[m.group(2)]
            a[prop] = clamp(prop, value)
            if abs(a[prop] - value) > 1e-6:
                out.assumptions.append(f"{prop} {value:.2f} m is outside what can be made; used {a[prop]:.2f} m.")
    return a


def parse_request(text: str) -> DesignRequest:
    """Garments of a request ("a red one-shoulder playsuit", "a white tee with a long denim skirt"). `designs` is empty
    when no garment that can be made is named."""
    s = " " + re.sub(r"\s+", " ", text.lower())[:2000].strip() + " "
    out = DesignRequest(not_made=unsupported(s))
    # One group of text per garment. Text without a garment word belongs to the garment before it; "with a full skirt"
    # after a dress describes the dress.
    groups: List[Tuple[Dict[str, Any], str]] = []
    lead = ""
    parts = re.split(r"(,|;|\.\s|\band\b|\bwith\b|\bover\b|\bplus\b|\bpaired\b|\bworn\b|\binto\b)", s)
    joiner = ""
    for part in parts:
        if re.fullmatch(r",|;|\.\s|and|with|over|plus|paired|worn|into", part):
            joiner = part
            continue
        found = _garment_in(part)
        if found and groups and joiner != "over":
            last = groups[-1][0]["type"]
            kind = found[2]["type"]
            detail = (last in ("dress",) and kind in ("skirt", "top")) or (last == "jumpsuit" and kind in ("trousers", "top"))
            if detail and joiner in ("with", "and", ","):
                found = None
        if found:
            groups.append((dict(found[2]), lead + part))
            lead = ""
        elif groups:
            groups[-1] = (groups[-1][0], groups[-1][1] + " " + joiner + " " + part)
        else:
            lead += part + " "
    for implied, words in groups:
        asked = _attributes(words, implied, out)
        out.designs.append({**implied, **asked})
        out.explicit.append(sorted(asked))
    if len(out.designs) > 1 and re.search(r"\b(?:matching|same (?:fabric|colou?r)|co-?ord|set)\b", s):
        first = next((d for d in out.designs if "color" in d or "fabric" in d), None)
        if first:
            for d in out.designs:
                for k in ("color", "fabric"):
                    if k in first:
                        d.setdefault(k, first[k])
    for d in out.designs:
        if d["type"] in _SKIRT and "length" not in d:
            out.assumptions.append(f"{d['type'].capitalize()} length: knee length, because none was given.")
            d["length"] = 0.58
    made = made_by(out.designs)
    out.not_made = [n for n in out.not_made if n not in made]
    return out


def parse_change(text: str, design: Dict[str, Any]) -> Tuple[Dict[str, Any], List[str]]:
    """Changes to an existing design ("make it 5 cm longer", "looser", "add long sleeves", "make it navy"): the changed
    properties only, and what cannot be made. Empty when the text asks for no change it can read."""
    s = " " + re.sub(r"\s+", " ", text.lower())[:2000].strip() + " "
    for wrong, wanted in _TOO:
        s = re.sub(rf"\b(?:{wrong})\b", wanted, s)
    s = re.sub(r"\bskinnier\b", "slimmer", s)
    s = re.sub(r"\btake (?:(?:it|them|the \w+) )?in\b", "tighter", s)
    s = re.sub(r"\blet (?:(?:it|them|the \w+) )?out\b", "looser", s)
    s = re.sub(r"\b(" + "|".join(_COUNT) + r") (centi|milli)met(?:re|er)s?\b", lambda m: f"{_COUNT[m.group(1)]} {m.group(2)[0]}m", s)
    s = re.sub(r"\badd (" + _AMOUNT + r")(?= (?:to|of|at|on)\b)", lambda m: "longer by " + m.group(1), s) if re.search(r"\b(?:sleeves?|hems?|legs?|length)\b", s) else s
    s = re.sub(r"\braise the waist(?:line)?\b", "high waist", s)
    s = re.sub(r"\b(?:to|reach|reaches|down to|touch) (?:the |my |her |his |their )?(ankle|knee|floor)s?\b", r"\1 length", s)
    s = re.sub(r"\btake (" + _AMOUNT + r") off\b|\bcut (" + _AMOUNT + r") off\b", lambda m: "shorter by " + (m.group(1) or m.group(4)), s)
    note = DesignRequest()
    a = _attributes(s, design, note)
    t = design["type"]
    m = re.search(_AMOUNT + r"\s*(?:more|longer|shorter|wider)?", s)
    amount = float(m.group(1)) * _TO_METRES[m.group(2)] if m else None

    def change(prop: str, delta: float, default: float) -> None:
        a[prop] = clamp(prop, float(design[prop] if design.get(prop) else default) + delta)

    if re.search(r"\b(?:longer|lengthen|shorter|shorten)\b", s):
        sign = 1.0 if re.search(r"\b(?:longer|lengthen)\b", s) else -1.0
        order = CHOICES["sleeve_left"]
        if t == "jumpsuit" and re.search(r"\b(?:torso|body|upper part)\b", s):
            change("torso_ease", sign * 0.03, default_of(design, "torso_ease"))
            a.pop("inseam", None)
        elif re.search(r"\bsleeves?\b", s) and t in _BODICE:
            for side in ("sleeve_left", "sleeve_right"):
                i = order.index(design.get(side, "none"))
                if i > 0:
                    a[side] = order[min(max(i + int(sign), 1), len(order) - 1)]
            if amount is not None:
                note.assumptions.append("Sleeves come in fixed lengths (cap, short, elbow, long); the next one was taken instead of an exact amount.")
        elif t in _LEGS:
            change("inseam", sign * (amount or 0.08), 0.10)
        else:
            change("length", sign * (amount or 0.08), default_of(design, "length"))
    if re.search(r"\b(?:looser|roomier|bigger|wider|more (?:room|ease))\b", s) or re.search(r"\b(?:tighter|slimmer|closer|smaller|narrower|less ease)\b", s):
        sign = 1.0 if re.search(r"\b(?:looser|roomier|bigger|wider|more (?:room|ease))\b", s) else -1.0
        named = [p for words, p in (("chest|bust|bodice", "chest_ease"), ("waist", "waist_ease"), ("hips?", "hip_ease"), ("legs?|thighs?", "leg_ease"), ("torso|body length", "torso_ease"), ("seat|bottom|behind|crotch", "seat_rise"), ("hem", "flare"))
                 if re.search(rf"\b(?:{words})\b", s)]
        if (t in _LEGS and sign < 0 and re.search(r"\bslimmer\b", s) and (not named or named == ["leg_ease"]) and design.get("leg_shape") != "slim"
                and float(design.get("inseam", DEFAULTS["inseam"])) >= 0.70 and "leg_ease" not in design):
            a["leg_shape"] = "slim"   # the drafted slim leg, not only less width at the thigh
            wanted_of = []
        else:
            wanted_of = named or ["chest_ease", "waist_ease", "hip_ease", "leg_ease"]
        for p in wanted_of:
            if applies(design, p):
                change(p, sign * (0.2 if p == "flare" else 0.03 if p == "torso_ease" else 0.02 if p == "seat_rise" else 0.05), default_of(design, p))
    if t in _SKIRT and re.search(r"\b(?:fuller|more flare|flarier|more flared)\b", s):
        change("flare", 0.3, DEFAULTS["flare"])
    if t in _SKIRT and re.search(r"\b(?:less (?:flare|flared|full|fullness|volume)|narrower hem)\b", s):
        change("flare", -0.2, DEFAULTS["flare"])
    if t in _BODICE and re.search(r"\b(?:lower|deeper)\b[^,.]{0,12}\bneck|\bneck\w*[^,.]{0,12}\b(?:lower|deeper)\b", s):
        change("neck_depth", 0.04, default_of(design, "neck_depth"))
    if t in _BODICE and re.search(r"\b(?:flattened|flattens|squashed|squashes|more shap(?:e|ing))\b", s) and re.search(r"\b(?:bust|chest)\b", s):
        a["bust_dart"] = "side"
    if t in _BODICE and re.search(r"\b(?:higher)\b[^,.]{0,12}\bneck|\bneck\w*[^,.]{0,12}\bhigher\b", s):
        change("neck_depth", -0.04, default_of(design, "neck_depth"))
    changed = {k: v for k, v in a.items() if design.get(k) != v}
    return changed, note.assumptions + [f"not available: {n}" for n in unsupported(s) if n not in made_by([{**design, **a}])]
