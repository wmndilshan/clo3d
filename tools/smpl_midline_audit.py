"""SMPL crotch-midline skin-weight audit (2026-11-22, SMPL_AVATAR_DEFORMATION_VALIDATION.md section 4.3).

Read-only analysis of data/avatars/smpl: lists the vertices whose weights differ from their mirror vertex's (left/right
swapped), their weights, neighbourhoods and tessellation, the left/right hip-weight profile across the midline, and the
surface deformation of single-leg, bilateral and knee poses (independent numpy SMPL: pose correctives + LBS). The
"EXPERIMENT" rows average the hip weights of the midline strip IN MEMORY ONLY to test whether symmetrising them would
help; nothing is written. Usage: python tools/smpl_midline_audit.py   (numpy required)
"""
import os
import numpy as np
REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

d = os.path.join(REPO, "data", "avatars", "smpl") + os.sep
V = np.fromfile(d + "v_template_f32.bin", dtype=np.float32).reshape(-1, 3).astype(np.float64)
F = np.fromfile(d + "faces_u16.bin", dtype=np.uint16).reshape(-1, 3).astype(np.int64)
W = np.fromfile(d + "lbs_weights_f32.bin", dtype=np.float32).reshape(-1, 24).astype(np.float64)
R = np.fromfile(d + "joint_regressor_f32.bin", dtype=np.float32).reshape(24, -1).astype(np.float64)
names = ["Pelvis","L_Hip","R_Hip","Spine1","L_Knee","R_Knee","Spine2","L_Ankle","R_Ankle","Spine3","L_Foot","R_Foot","Neck","L_Collar","R_Collar","Head","L_Shoulder","R_Shoulder","L_Elbow","R_Elbow","L_Wrist","R_Wrist","L_Hand","R_Hand"]
swap = [0,2,1,3,5,4,6,8,7,9,11,10,12,14,13,15,17,16,19,18,21,20,23,22]
V[:, 1] -= V[:, 1].min()          # engine floor lift (y only)
J = R @ V
cx = J[0, 0]
M = V.copy(); M[:, 0] = 2 * cx - M[:, 0]
mir = np.empty(len(V), int); terr = np.empty(len(V))
for i in range(0, len(V), 500):
    dd = np.linalg.norm(M[i:i+500, None, :] - V[None, :, :], axis=2)
    mir[i:i+500] = dd.argmin(1); terr[i:i+500] = dd.min(1)
werr = np.abs(W - W[mir][:, swap]).sum(1)
asym = np.where(werr > 0.5)[0]
crotch_y = None
# neighbours
nbr = [set() for _ in range(len(V))]
inc = [[] for _ in range(len(V))]
for t, (a, b, c) in enumerate(F):
    nbr[a] |= {b, c}; nbr[b] |= {a, c}; nbr[c] |= {a, b}
    inc[a].append(t); inc[b].append(t); inc[c].append(t)
print(f"pelvis x = {cx*1000:.2f} mm; template mirror err p50 {np.median(terr)*1e3:.2f} mm")
print(f"asymmetric (mirror L1 > 0.5): {len(asym)} vertices")
print("vertex | mirror | rest x-cx (mm), y, z | L_Hip | R_Hip | other nonzero | sum | mirror L1 | neighbours dominant (L/R/other) | incident tris")
rows = []
for v in asym:
    oth = {names[j]: W[v, j] for j in range(24) if W[v, j] > 0 and j not in (1, 2)}
    nd = [np.argmax(W[n]) for n in nbr[v]]
    nl = sum(1 for k in nd if k == 1); nr = sum(1 for k in nd if k == 2)
    print(f"{v} | {mir[v]} | {(V[v,0]-cx)*1000:+.2f}, {V[v,1]:.4f}, {V[v,2]:+.4f} | {W[v,1]:.3f} | {W[v,2]:.3f} | " +
          ", ".join(f"{k} {x:.3f}" for k, x in oth.items()) + f" | {W[v].sum():.6f} | {werr[v]:.2f} | {nl}/{nr}/{len(nd)-nl-nr} | {len(inc[v])}")
# Midline strip in the crotch region: all vertices within 6 mm of the plane, y in [0.65, 0.85]
strip = np.where((np.abs(V[:, 0] - cx) < 0.006) & (V[:, 1] > 0.65) & (V[:, 1] < 0.85))[0]
print(f"\ncrotch midline strip (|x-cx|<6 mm, 0.65<y<0.85): {len(strip)} vertices")
dom = np.argmax(W[strip], 1)
for side, sel in [("x<cx (body right)", V[strip, 0] < cx), ("x>=cx (body left)", V[strip, 0] >= cx)]:
    s = strip[sel]; dd = np.argmax(W[s], 1)
    print(f"  {side}: n={len(s)} dominant L_Hip {np.sum(dd==1)} R_Hip {np.sum(dd==2)} Pelvis {np.sum(dd==0)} other {np.sum((dd>2))}; mean L-R hip weight {np.mean(W[s,1]-W[s,2]):+.3f}")
on = strip[np.abs(V[strip, 0] - cx) < 0.0005]
print(f"  on the plane (|x-cx|<0.5 mm): n={len(on)}; dominant L {np.sum(np.argmax(W[on],1)==1)} R {np.sum(np.argmax(W[on],1)==2)} pelvis {np.sum(np.argmax(W[on],1)==0)}")
# Is the left/right weight boundary on the midline? Count crossings: vertices whose dominant hip is on the opposite body side
cross = [v for v in strip if (np.argmax(W[v]) == 2 and V[v,0] - cx > 0.001) or (np.argmax(W[v]) == 1 and V[v,0] - cx < -0.001)]
print(f"  vertices >1 mm off the plane whose dominant hip is the OTHER side: {len(cross)} {cross[:20]}")
# hip-weight profile across x for y-bands
print("\nhip weight balance (L_Hip - R_Hip) vs x, crotch band 0.70<y<0.81:")
band = np.where((V[:, 1] > 0.70) & (V[:, 1] < 0.81) & (np.abs(V[:, 0]-cx) < 0.03) & (V[:, 2] > -0.10) & (V[:, 2] < 0.12))[0]
for lo in np.arange(-0.03, 0.03, 0.005):
    s = band[(V[band, 0]-cx >= lo) & (V[band, 0]-cx < lo+0.005)]
    if len(s): print(f"  x-cx [{lo*1000:+.0f},{(lo+0.005)*1000:+.0f}) mm n={len(s):3d}  L-R = {np.mean(W[s,1]-W[s,2]):+.3f}  (min {np.min(W[s,1]-W[s,2]):+.2f}, max {np.max(W[s,1]-W[s,2]):+.2f})")
# local tessellation quality around the asymmetric vertices vs the rest of the lower body
def tri_quality(t):
    a, b, c = V[F[t]]
    e = [np.linalg.norm(b-a), np.linalg.norm(c-b), np.linalg.norm(a-c)]
    A = 0.5 * np.linalg.norm(np.cross(b-a, c-a))
    return A, max(e), 4*np.sqrt(3)*A/sum(x*x for x in e)
ta = sorted({t for v in asym for t in inc[v]})
lower = [t for t in range(len(F)) if all(np.argmax(W[i]) in (0,1,2) for i in F[t])]
qa = np.array([tri_quality(t) for t in ta]); ql = np.array([tri_quality(t) for t in lower])
print(f"\ntriangles incident to asymmetric vertices: {len(ta)}; area median {np.median(qa[:,0])*1e6:.1f} mm^2, max edge median {np.median(qa[:,1])*1e3:.1f} mm, quality median {np.median(qa[:,2]):.2f} min {qa[:,2].min():.2f}")
print(f"pelvis/thigh triangles: {len(lower)}; area median {np.median(ql[:,0])*1e6:.1f} mm^2, max edge median {np.median(ql[:,1])*1e3:.1f} mm, quality median {np.median(ql[:,2]):.2f} min {ql[:,2].min():.2f}")

# ---- part 2: deformation of single-leg, bilateral and knee poses ----

d = os.path.join(REPO, "data", "avatars", "smpl") + os.sep
V = np.fromfile(d + "v_template_f32.bin", dtype=np.float32).reshape(-1, 3).astype(np.float64)
F = np.fromfile(d + "faces_u16.bin", dtype=np.uint16).reshape(-1, 3).astype(np.int64)
W0 = np.fromfile(d + "lbs_weights_f32.bin", dtype=np.float32).reshape(-1, 24).astype(np.float64)
R = np.fromfile(d + "joint_regressor_f32.bin", dtype=np.float32).reshape(24, -1).astype(np.float64)
P = np.fromfile(d + "parents_i32.bin", dtype=np.int32)
PD = np.fromfile(d + "posedirs_207_f16.bin", dtype=np.float16).astype(np.float64).reshape(207, -1)
V[:, 1] -= V[:, 1].min()
J = R @ V
cx = J[0, 0]
asym = np.where(werr > 0.5)[0]
names = ["Pelvis","L_Hip","R_Hip","Spine1","L_Knee","R_Knee"]

def rx(a): c, s = np.cos(a), np.sin(a); return np.array([[1,0,0],[0,c,-s],[0,s,c]])
def ry(a): c, s = np.cos(a), np.sin(a); return np.array([[c,0,s],[0,1,0],[-s,0,c]])
def rz(a): c, s = np.cos(a), np.sin(a); return np.array([[c,-s,0],[s,c,0],[0,0,1]])
def lbs(rots, W, corr=True):
    Vb = V.copy()
    if corr:
        f = np.zeros(207)
        for j in range(1, 24):
            f[(j-1)*9:(j-1)*9+9] = (rots.get(j, np.eye(3)) - np.eye(3)).reshape(-1)
        Vb = V + (f @ PD).reshape(-1, 3)
    G = [None]*24
    for j in range(24):
        T = np.eye(4); T[:3, :3] = rots.get(j, np.eye(3)); T[:3, 3] = J[j] - (J[P[j]] if P[j] >= 0 else 0)
        G[j] = T if P[j] < 0 else G[P[j]] @ T
    Sk = np.stack([g @ np.block([[np.eye(3), -J[j][:, None]], [np.zeros((1, 3)), np.ones((1, 1))]]) for j, g in enumerate(G)])
    M = np.einsum('vj,jab->vab', W, Sk)
    X = np.einsum('vab,vb->va', M, np.c_[Vb, np.ones(len(V))])[:, :3]
    return X, Sk

def strain(X0, X):
    A0, B0, C0 = X0[F[:,0]], X0[F[:,1]], X0[F[:,2]]
    A, B, C = X[F[:,0]], X[F[:,1]], X[F[:,2]]
    u0, v0 = B0-A0, C0-A0
    e1 = u0 / np.linalg.norm(u0, axis=1)[:, None]
    n0 = np.cross(u0, v0); n0 /= np.linalg.norm(n0, axis=1)[:, None]
    e2 = np.cross(n0, e1)
    D0 = np.stack([np.stack([np.sum(u0*e1,1), np.sum(v0*e1,1)],1), np.stack([np.sum(u0*e2,1), np.sum(v0*e2,1)],1)],1)
    Di = np.linalg.inv(D0)
    Ds = np.stack([B-A, C-A], 2)               # (n,3,2)
    Fm = Ds @ Di
    Cm = np.transpose(Fm, (0,2,1)) @ Fm
    ev = np.linalg.eigvalsh(Cm)
    l2, l1 = np.sqrt(np.maximum(ev[:,0], 0)), np.sqrt(np.maximum(ev[:,1], 0))
    n = np.cross(B-A, C-A); n /= np.linalg.norm(n, axis=1)[:, None]
    return l1, l2, n0, n

def flips(X, W, Sk, n0, n):
    # normal relative to the rest normal carried by the triangle's blended rotation: dot < 0 means the triangle turned over
    Rb = np.einsum('vj,jab->vab', W, Sk[:, :3, :3])
    Rt = (Rb[F[:,0]] + Rb[F[:,1]] + Rb[F[:,2]]) / 3
    m = np.einsum('tab,tb->ta', Rt, n0)
    m /= np.linalg.norm(m, axis=1)[:, None]
    return np.sum(m*n, 1)

tri_asym = np.array([any(v in set(asym) for v in f) for f in F])
dom = np.argmax(W0, 1)
lowert = np.array([all(dom[v] in (0,1,2) for v in f) for f in F])
X0, _ = lbs({}, W0)
f60, k90 = np.radians(-60), np.radians(90)
poses = {
    "identity": {},
    "L hip flex 60": {1: rx(f60)},
    "R hip flex 60": {2: rx(f60)},
    "bilateral hip flex 60": {1: rx(f60), 2: rx(f60)},
    "L knee 90": {4: rx(k90)},
    "R knee 90": {5: rx(k90)},
    "pelvis yaw 30 (root)": {0: ry(np.radians(30))},
    "L hip 60 + L knee 90": {1: rx(f60), 4: rx(k90)},
    "L hip 90 + knee 90": {1: rx(np.radians(-90)), 4: rx(k90)},
}
# Experimental weights (diagnostic only, never used in production): crotch midline strip L/R hip weights replaced by their mean.
Wx = W0.copy()
strip = np.where((np.abs(V[:,0]-cx) < 0.006) & (V[:,1] > 0.65) & (V[:,1] < 0.85))[0]
m = 0.5*(Wx[strip,1] + Wx[strip,2]); Wx[strip,1] = m; Wx[strip,2] = m
print(f"experimental strip: {len(strip)} vertices (|x-cx|<6 mm, 0.65<y<0.85), L/R hip weights averaged")
print("pose | weights | lower-body l1-1 p95 | max l1 (where) | min l2 | tris l1>2 | tris l2<0.2 | turned-over tris | asym-incident tris: l1 p95 / max | area ratio p05 / p95 | max normal rotation vs rest frame (deg)")
for name, rots in poses.items():
    for wl, W in (("asset", W0), ("EXPERIMENT", Wx)):
        if wl == "EXPERIMENT" and name not in ("L hip flex 60", "bilateral hip flex 60", "L hip 90 + knee 90"): continue
        X, Sk = lbs(rots, W)
        l1, l2, n0, n = strain(X0, X)
        dt = flips(X, W, Sk, n0, n)
        ar = l1*l2
        lo = lowert
        i = np.argmax(np.where(lo, l1, 0))
        where = f"{names[dom[F[i,0]]] if dom[F[i,0]]<6 else dom[F[i,0]]}{' asym' if tri_asym[i] else ''}"
        rot = np.degrees(np.arccos(np.clip(dt, -1, 1)))
        print(f"{name} | {wl} | {np.percentile(l1[lo]-1,95):.3f} | {l1[lo].max():.2f} ({where}) | {l2[lo].min():.3f} | {np.sum(l1[lo]>2)} | {np.sum(l2[lo]<0.2)} | {np.sum(dt[lo]<0)} | "
              f"{np.percentile(l1[tri_asym]-1,95):.3f} / {l1[tri_asym].max():.2f} | {np.percentile(ar[lo],5):.2f} / {np.percentile(ar[lo],95):.2f} | {rot[lo].max():.0f}")
# Mirror displacement: L-only vs R-only pose, excluding the midline band (where vertex-level mirror pairs do not exist)
Mv = V.copy(); Mv[:,0] = 2*cx - Mv[:,0]
mir = np.empty(len(V), int)
for i in range(0, len(V), 500):
    dd = np.linalg.norm(Mv[i:i+500, None, :] - V[None, :, :], axis=2); mir[i:i+500] = dd.argmin(1)
for corr in (False, True):
    XL, _ = lbs({1: rx(f60)}, W0, corr); XR, _ = lbs({2: rx(f60)}, W0, corr)
    XLm = XL.copy(); XLm[:,0] = 2*cx - XLm[:,0]
    e = np.linalg.norm(XLm - XR[mir], axis=1) - np.linalg.norm(Mv - V[mir], axis=1)
    moved = np.linalg.norm(XL - X0, axis=1) > 0.01
    off = np.abs(V[:,0]-cx) > 0.006
    print(f"mirror excess (correctives={int(corr)}): moved & off-midline p50 {np.median(e[moved&off])*1e3:.2f} p99 {np.percentile(e[moved&off],99)*1e3:.2f} max {e[moved&off].max()*1e3:.1f} mm (n={np.sum(moved&off)}); midline band p50 {np.median(e[moved&~off])*1e3:.1f} max {e[moved&~off].max()*1e3:.1f} mm (n={np.sum(moved&~off)})")
