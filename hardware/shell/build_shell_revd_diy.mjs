// Twindesk rev D DIY kit case: base + cover + button cap as printable STLs. Both dev boards measured with calipers (C3-Zero 2026-12-17, DevKitC clone 2026-12-18).
// The 85 x 40 mm carrier holds an ESP32-DevKitC V4 and an ESP32-C3-Zero on 8.5 mm female headers. One port: the C3's USB-C
// on the back edge. Two 3 mm LEDs and a 13 mm tactile switch along the front; a pinhole over the C3-Zero's BOOT button.
// Every board number comes from docs/revd-diy/board.json (origin at the board's bottom-left, +y to the back, z from its top face).
// Coordinates here in mm: X = board x - w/2, Y = board y - d/2 (back edge is +Y), Z up from the base's bottom face.
// Same method as build_shell_revc.mjs: convex chamfered body, split line with a V-groove, snap bead, port notch open at the
// cover's bottom edge and filled below the plug by a base tab, cover printed upside down, no supports.
// Run:  node build_shell_revd_diy.mjs [outdir]   (needs `npm install manifold-3d@3` (3.5.5 used; 4.x dropped setMinCircularEdgeLength);
//       set MANIFOLD to its folder if it isn't next to this file)
// Writes Twindesk_RevD_DIY_{base,cover,button}.stl and docs/revd-diy/shell.json, then runs the self-check (exit 1 on failure).
import fs from 'fs';
import path from 'path';
const here = path.dirname(new URL(import.meta.url).pathname);
const repo = path.join(here, '../..');
const lib = path.join(process.env.MANIFOLD || here, 'node_modules/manifold-3d/manifold.js');
const Module = (await import(lib)).default;
const wasm = await Module(); wasm.setup();
const { Manifold, CrossSection } = wasm;
wasm.setMinCircularEdgeLength(0.3);

// ---- board (docs/revd-diy/board.json) ----
const B = JSON.parse(fs.readFileSync(path.join(repo, 'docs/revd-diy/board.json'), 'utf8'));
const bx = x => x - B.w / 2, by = y => y - B.d / 2;

// ---- design numbers ----
const GAP = 0.3, T = 2.2, RC = 3, CH = 0.8, VG = 0.5;           // board-to-wall gap, wall, corner radius, top/bottom chamfer, split-line V-groove
// RC 3 (rev C: 4): the carrier has square corners, so the cavity corner radius RC - T must stay under ~1 mm
const OW = B.w + 2 * (GAP + T), OD = B.d + 2 * (GAP + T);       // 87 x 45
const FLOOR = 2, SPLIT = 4;                                     // base floor top, split line
const BOARD_Z = 6, BOARD_T = 1.6, BOARD_TOP = BOARD_Z + BOARD_T; // 4 mm standoffs (header tails and solder joints under the board)
const bz = z => BOARD_TOP + z;
// USB-C height tolerance +-ZT (board.json usbc.z_tol): the socket hole and the plug recess grow by ZT above and below,
// and every fit check runs at both ends of the range. 0 since the C3-Zero was measured (2026-12-17).
const ZT = B.usbc.z_tol || 0;
const PLUG_X = bx(B.usbc.x), PLUG_Z = bz(B.usbc.z_center);      // USB-C centre
const RECESS_H = 3.75, RECESS_LIP = 1.35;                        // plug recess half-height; wall kept above it (outer top chamfer is 0.8)
// cavity: at least 1 mm over the socketed DevKit, and high enough that the plug recess keeps RECESS_LIP under the top.
// With the measured C3-Zero (1.6 mm PCB, 2026-12-17) the USB-C sits 0.6 mm higher, so the recess sets it: DevKit + 1.6 mm.
const TOPIN = Math.max(bz(B.devkit.top_z_est + 1), PLUG_Z + RECESS_H + ZT + RECESS_LIP - 2), TOP = TOPIN + 2;   // 2 mm top plate
const SOCK = by(B.usbc.face_y);                                 // socket face, inside the back wall
const HOLES = B.holes.map(([x, y]) => [bx(x), by(y)]);
const HOLE_R = B.hole_d / 2, PEG_R = HOLE_R - 0.2, POST_R = 2.6; // peg 0.2 mm smaller than the hole (rev C: 2.8 in 3.2)
const BEAD = 0.4, RAIL_GAP = 0.1;                               // snap bead; rail sits 0.1 mm inside the cover wall
const LEDS = B.leds.map(([x, y, z]) => [bx(x), by(y), bz(z)]);
const BTN = [bx(B.button.x), by(B.button.y)], BTN_TOP = bz(B.button.top_z);
const BOOT = [bx(B.c3_boot.x), by(B.c3_boot.y)];
// button cap: Ø8 body guided by a tube under the top, Ø5.5 stem through a Ø6.1 hole, 0.6 mm proud of the top.
// Its bottom has a Ø4.0 x 1.0 bore that sits over the switch's Ø3.5 actuator (assumed; the drawing gives only the height).
const CAP = { body_r: 4.0, stem_r: 2.75, hole_r: 3.05, bore_r: 2.0, bore: 1.0, proud: 0.6, lift: 0.3, tube_r: 4.3, tube_t: 0.9, tube_z: BTN_TOP - 0.5 };
const PIN_D = 1.2;                                              // BOOT pinhole (brief: 1.2 mm)
const SLIT_W = 1.0, SLIT_L = 2.6, LT_IN = 3.0, LT_T = 0.8;      // LED slit; light tube inner size and wall
if (!(SOCK > OD / 2 - T && SOCK < OD / 2)) throw new Error(`USB-C face Y ${SOCK} is not inside the back wall`);

// ---- helpers ----
const rr = (w, d, r) => CrossSection.square([w - 2 * r, d - 2 * r], true).offset(r, 'Round', 2, 64);
const ext = (cs, z0, h) => Manifold.extrude(cs, h).translate([0, 0, z0]);
const box = (x0, x1, y0, y1, z0, z1) => Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0]);
const cyl = (r, x, y, z0, z1, r2 = r) => Manifold.cylinder(z1 - z0, r, r2, 64).translate([x, y, z0]);
const U = (...a) => Manifold.union(a.flat());
function body(z0, z1, chB, chT) {
  const layer = (inset, z) => ext(rr(OW - 2 * inset, OD - 2 * inset, RC - inset), z, 0.001);
  return Manifold.hull([layer(chB, z0), layer(0, z0 + chB), layer(0, z1 - chT - 0.001), layer(chT, z1 - 0.001)]);
}
const cavity = (z0, z1, grow = 0) => ext(rr(OW - 2 * T + 2 * grow, OD - 2 * T + 2 * grow, RC - T + grow), z0, z1 - z0);

// dev boards in plan (board.json footprints), used as keep-outs for the cover posts and as interference parts
const dk = B.devkit, c3 = B.c3, dkCy = (dk.y0 + dk.y1) / 2;
const DEV = [
  [bx(dk.pcb_x0), bx(dk.x1), by(dk.y0), by(dk.y1), bz(0), bz(dk.top_z_est)],    // DevKit PCB (headers under it)
  [bx(dk.x0), bx(dk.pcb_x0), by(dkCy - 9), by(dkCy + 9), bz(dk.bottom_z), bz(dk.top_z_est)], // WROOM antenna end, 18 mm wide
  [bx(c3.x0), bx(c3.x1), by(c3.y0), by(c3.y1), bz(0), bz(c3.top_z)],           // C3-Zero (headers under it)
];

// ================= BASE =================
let base = body(0, SPLIT, CH, VG).subtract(cavity(FLOOR, SPLIT + 1));
const baseAdd = [];
for (const [x, y] of HOLES) {
  baseAdd.push(cyl(POST_R, x, y, FLOOR - 0.01, BOARD_Z));          // standoff Ø5.2, 4 mm
  baseAdd.push(cyl(PEG_R, x, y, BOARD_Z - 0.01, BOARD_TOP - 0.2));  // locating peg through the board's hole
}
// snap rail: 1.2 mm rib inside the wall, Z 2..5.8, bead 0.4 at Z 4.9..5.5 with a 45° lead-in on top
const iw = OW / 2 - T - RAIL_GAP, id = OD / 2 - T - RAIL_GAP;
function railM(axis, a0, a1, side) {
  const prof = [[0, FLOOR], [1.2, FLOOR], [1.2, 5.8], [0, 5.8], [0, 5.5], [-(BEAD + RAIL_GAP), 5.1], [-(BEAD + RAIL_GAP), 4.9], [0, 4.9]];
  const m = Manifold.extrude(new CrossSection([prof]), a1 - a0);
  let ux, uy, wx, wy, ox, oy;
  if (axis === 'x') { ux = 0; uy = -side; wx = 1; wy = 0; ox = a0; oy = side * id; }
  else { ux = -side; uy = 0; wx = 0; wy = 1; ox = side * iw; oy = a0; }
  return m.transform([ux, uy, 0, 0, 0, 0, 1, 0, wx, wy, 0, 0, ox, oy, 0, 1]);
}
const sideLen = OD - 2 * T - 8, xEnd = OW / 2 - T - 4;
for (const side of [-1, 1]) baseAdd.push(railM('y', -sideLen / 2, sideLen / 2, side));   // left and right: no ports
baseAdd.push(railM('x', -xEnd, xEnd, -1));                                               // front: no ports
for (const [a0, a1] of [[-xEnd, PLUG_X - 6.75], [PLUG_X + 6.75, xEnd]]) if (a1 - a0 > 1) baseAdd.push(railM('x', a0, a1, 1)); // back: stops at the USB-C notch
// USB-C tab that fills the cover notch below the opening. Full wall thickness, 12.6 wide, up to the plug recess;
// then only the inner 1.2 mm (under the socket hole), 9.0 wide, up to 1.8 mm under the plug centre.
// (rev C used the 9.0 x 1.2 step all the way down; here the tab is 15 mm tall, so its lower part is the full 2.2 x 12.6.)
const TAB_LO = PLUG_Z - RECESS_H - ZT, TAB_HI = PLUG_Z - 1.8 - ZT;
baseAdd.push(box(PLUG_X - 6.3, PLUG_X + 6.3, OD / 2 - T, OD / 2, SPLIT - 0.01, TAB_LO));
baseAdd.push(box(PLUG_X - 4.5, PLUG_X + 4.5, OD / 2 - T, SOCK, SPLIT - 0.01, TAB_HI));
base = U(base, ...baseAdd);

// ================= COVER =================
let cover = body(SPLIT, TOP, VG, CH).subtract(cavity(SPLIT - 1, TOPIN));
const cut = [];
// back wall, USB-C: inner 1.2 mm a 9.4 x (3.6 + 2 ZT) hole around the socket, outer 1.0 mm a 13 x (7.5 + 2 ZT) recess for the plug body;
// below the plug recess the notch is 13 wide through the whole wall for the tab. All open at the bottom edge (no bridges).
cut.push(box(PLUG_X - 4.7, PLUG_X + 4.7, OD / 2 - T - 0.5, SOCK + 0.01, SPLIT - 1, PLUG_Z + 1.8 + ZT));
cut.push(box(PLUG_X - 6.5, PLUG_X + 6.5, SOCK - 0.01, OD / 2 + 1, SPLIT - 1, PLUG_Z + RECESS_H + ZT));
cut.push(box(PLUG_X - 6.5, PLUG_X + 6.5, OD / 2 - T - 0.5, OD / 2 + 1, SPLIT - 1, TAB_LO + 0.2));
// snap groove (0.45 deep, Z 4.85..5.55) and a 45° lead-in on the inside bottom edge
cut.push(cavity(4.85, 5.55, 0.45));
cut.push(Manifold.hull([cavity(SPLIT - 0.01, SPLIT, 0.45), cavity(SPLIT + 0.45, SPLIT + 0.46, 0)]));
// button cap hole
cut.push(cyl(CAP.hole_r, BTN[0], BTN[1], TOPIN - 1, TOP + 1));
// BOOT pinhole with a 0.4 mm countersink on top
cut.push(cyl(PIN_D / 2, BOOT[0], BOOT[1], bz(c3.top_z) + 0.3, TOP + 1));
cut.push(cyl(PIN_D / 2, BOOT[0], BOOT[1], TOP - 0.4, TOP + 0.001, PIN_D / 2 + 0.4 + 0.001));
// LED windows: Ø3 pocket up to 0.6 mm under the top face, then a 1.0 x 2.6 mm slit through that skin (rev C)
for (const [x, y] of LEDS) {
  cut.push(cyl(1.5, x, y, TOPIN - 1, TOP - 0.6));
  cut.push(box(x - SLIT_W / 2, x + SLIT_W / 2, y - SLIT_L / 2, y + SLIT_L / 2, TOP - 1, TOP + 1));
}
// cover markings, 0.6 mm deep (docs/cover-markings/make_markings.py, "revd_diy" entry)
const MK = JSON.parse(fs.readFileSync(path.join(repo, 'docs/cover-markings/markings.json'), 'utf8')).revd_diy;
if (MK.face[0] !== OW || MK.face[1] !== OD) throw new Error(`markings face ${MK.face} is not ${OW} x ${OD}`);
const tris = [];
for (const ic of MK.icons) {
  const f = ic.floor;
  for (let i = 0; i < f.length; i += 6) {
    const t = [[f[i], f[i + 1]], [f[i + 2], f[i + 3]], [f[i + 4], f[i + 5]]];
    const area = (t[1][0] - t[0][0]) * (t[2][1] - t[0][1]) - (t[2][0] - t[0][0]) * (t[1][1] - t[0][1]);
    if (Math.abs(area) < 1e-6) continue;
    tris.push(area > 0 ? t : [t[0], t[2], t[1]]);
  }
}
const markCS = CrossSection.union(tris.map(t => new CrossSection([t]))).offset(0.005, 'Miter');
cut.push(ext(markCS, TOP - MK.depth, 1));
cover = cover.subtract(U(...cut));
const add = [];
// posts that press the board onto the standoffs; flattened where they would meet a dev board (0.5 mm clear)
const keep = U(...DEV.map(([x0, x1, y0, y1]) => box(x0 - 0.5, x1 + 0.5, y0 - 0.5, y1 + 0.5, 0, TOP + 1)));
for (const [x, y] of HOLES) add.push(cyl(POST_R, x, y, BOARD_TOP - 0.1, TOPIN + 0.01).subtract(keep)
  .subtract(cyl(PEG_R + 0.3, x, y, BOARD_TOP - 0.2, BOARD_TOP + 1)));
// LED light tubes from 0.3 mm above each LED dome up into the window
for (const [x, y, z] of LEDS) {
  const o = LT_IN / 2 + LT_T, i = LT_IN / 2;
  add.push(box(x - o, x + o, y - o, y + o, z + 0.3, TOPIN + 0.01).subtract(box(x - i, x + i, y - i, y + i, z, TOPIN + 0.1)));
}
// button guide: tube around the cap body, open over a 80° arc towards the DevKit (+Y) so it stays out of its footprint;
// the opening (5.5 mm chord) is narrower than the Ø8 body, so the cap stays captured. A web ties the tube to the front wall.
{
  const [x, y] = BTN, ri = CAP.tube_r, ro = ri + CAP.tube_t, z0 = CAP.tube_z;
  let tube = cyl(ro, x, y, z0, TOPIN + 0.01).subtract(cyl(ri, x, y, z0 - 1, TOPIN + 1))
    .subtract(cyl(ri, x, y, z0 - 0.01, z0 + 0.5, ri + 0.5));                                     // lead-in chamfer at the bottom
  const a0 = 50 * Math.PI / 180, a1 = 130 * Math.PI / 180, R = ro + 2;
  const wedge = new CrossSection([[[x, y], [x + R * Math.cos(a0), y + R * Math.sin(a0)], [x, y + R * 1.6], [x + R * Math.cos(a1), y + R * Math.sin(a1)]]]);
  tube = tube.subtract(ext(wedge, z0 - 1, TOPIN + 1 - z0 + 1));
  add.push(tube, box(x - 2.5, x + 2.5, -OD / 2 + T - 0.1, y - ri - 0.4, z0, TOPIN + 0.01));
}
// BOOT pin guide: Ø3.2 boss down to 0.5 mm above the C3-Zero's top
add.push(cyl(1.6, BOOT[0], BOOT[1], bz(c3.top_z) + 0.5, TOPIN + 0.01).subtract(cyl(PIN_D / 2, BOOT[0], BOOT[1], 0, TOP + 1)));
cover = U(cover, ...add);

// ================= BUTTON CAP (assembled position) =================
const capZ0 = BTN_TOP - CAP.bore;                                 // bore ceiling sits on the actuator top
const capBodyTop = TOPIN - CAP.lift;                              // 0.3 mm under the top plate at rest
const capTop = TOP + CAP.proud;
const cap = U(cyl(CAP.body_r, BTN[0], BTN[1], capZ0, capBodyTop),
  cyl(CAP.stem_r, BTN[0], BTN[1], capBodyTop - 0.01, capTop - 0.4),
  cyl(CAP.stem_r, BTN[0], BTN[1], capTop - 0.41, capTop, CAP.stem_r - 0.4))                    // 0.4 mm chamfer on top
  .subtract(cyl(CAP.bore_r, BTN[0], BTN[1], capZ0 - 1, BTN_TOP));

// ================= checks against the board =================
const parts = {
  board: box(bx(0), bx(B.w), by(0), by(B.d), BOARD_Z, BOARD_TOP)
    .subtract(U(...B.cutouts.map(c => box(bx(c.x0), bx(c.x1), by(c.y0), by(c.y1), 0, 20)))),
  devkit: box(...DEV[0]), antenna: box(...DEV[1]), c3: box(...DEV[2]),
  // USB-C socket (8.94 x 3.21, 7.3 deep from its face) and a plug body (12.4 x 6.9) pushed in to the face, at both ends
  // of the height range (+-ZT); the socket also 0.45 mm further out (Waveshare's drawing reads 1.7 past the C3, the
  // 3D models 1.25-1.37), where it still sits inside the plug recess
  ...Object.fromEntries([-1, 1].flatMap(s => [
    [`usbc_${s < 0 ? 'lo' : 'hi'}`, box(PLUG_X - 4.47, PLUG_X + 4.47, SOCK - 7.3, SOCK, PLUG_Z + s * ZT - 1.605, PLUG_Z + s * ZT + 1.605)],
    [`usbc_far_${s < 0 ? 'lo' : 'hi'}`, box(PLUG_X - 4.47, PLUG_X + 4.47, SOCK - 6.85, SOCK + 0.45, PLUG_Z + s * ZT - 1.605, PLUG_Z + s * ZT + 1.605)],
    [`plug_${s < 0 ? 'lo' : 'hi'}`, box(PLUG_X - 6.2, PLUG_X + 6.2, SOCK, SOCK + 20, PLUG_Z + s * ZT - 3.45, PLUG_Z + s * ZT + 3.45)],
  ])),
  sw1: U(box(BTN[0] - 3, BTN[0] + 3, BTN[1] - 3, BTN[1] + 3, BOARD_TOP, BOARD_TOP + 3.5), cyl(1.75, BTN[0], BTN[1], BOARD_TOP, BTN_TOP)),
  leds: U(...LEDS.map(([x, y, z]) => U(cyl(1.9, x, y, BOARD_TOP, BOARD_TOP + 1), cyl(1.5, x, y, BOARD_TOP, z)))),
};
const vol = m => +m.volume().toFixed(3);
const report = {};
for (const [k, p] of Object.entries(parts)) report[k] = { base: vol(base.intersect(p)), cover: vol(cover.intersect(p)), cap: vol(cap.intersect(p)) };
// pegs pass through the board holes and the posts press 0.1 mm into the board's top around them
report.board.base = vol(base.intersect(parts.board).subtract(U(...HOLES.map(([x, y]) => cyl(HOLE_R, x, y, 0, 40)))));
report.board.cover = vol(cover.intersect(parts.board).subtract(U(...HOLES.map(([x, y]) => cyl(POST_R + 0.1, x, y, 0, 40)))));
report.baseCover = vol(base.intersect(cover));
report.capCover = vol(cap.intersect(cover));

// ================= STL export =================
function stl(m, file) {
  const mesh = m.getMesh(), v = mesh.vertProperties, t = mesh.triVerts, n = mesh.numProp, nt = t.length / 3;
  const buf = Buffer.alloc(84 + nt * 50); buf.write('Twindesk rev D DIY', 0); buf.writeUInt32LE(nt, 80);
  for (let i = 0; i < nt; i++) {
    const o = 84 + i * 50, P = [0, 1, 2].map(k => [0, 1, 2].map(c => v[t[3 * i + k] * n + c]));
    const a = P[1].map((x, c) => x - P[0][c]), b = P[2].map((x, c) => x - P[0][c]);
    const N = [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], L = Math.hypot(...N) || 1;
    N.forEach((x, c) => buf.writeFloatLE(x / L, o + 4 * c));
    P.forEach((p, k) => p.forEach((x, c) => buf.writeFloatLE(x, o + 12 + 12 * k + 4 * c)));
  }
  fs.writeFileSync(file, buf);
  return { nt, buf };
}
const out = process.argv[2] || here;
// base prints as built; cover prints upside down (top face on the bed); cap prints as built (body down), moved to the origin
const coverPrint = cover.rotate([180, 0, 0]).translate([0, 0, TOP]);
const capPrint = cap.translate([-BTN[0], -BTN[1], -capZ0]);
const files = {
  base: [base, base, 'Twindesk_RevD_DIY_base.stl'],
  cover: [cover, coverPrint, 'Twindesk_RevD_DIY_cover.stl'],
  button: [cap, capPrint, 'Twindesk_RevD_DIY_button.stl'],
};
const info = { outside_mm: [OW, OD, TOP], board_top_z: BOARD_TOP, cover_underside_z: TOPIN, split_z: SPLIT, usbc_centre: [PLUG_X, SOCK, PLUG_Z] };
const written = {};
for (const [k, [m, pm, name]] of Object.entries(files)) {
  const { nt, buf } = stl(pm, path.join(out, name));
  written[k] = buf;
  info[k] = { file: name, tris: nt, genus: m.genus(), pieces: m.decompose().length, volume_mm3: +m.volume().toFixed(1), bbox: pm.boundingBox() };
}
info.interference_mm3 = report;

// docs/revd-diy/shell.json for the design page (rev C format, plus the button cap and where it goes)
if (!process.argv[2]) fs.writeFileSync(path.join(repo, 'docs/revd-diy/shell.json'), JSON.stringify({
  note: `Twindesk rev D DIY case: binary STL files from hardware/shell (build_shell_revd_diy.mjs), base64. ` +
    `Cover is in print orientation (top face down): flip it about X and lift it by top (${TOP.toFixed(1)} mm) to assemble. ` +
    `Button cap is in print orientation (upright, bottom at z 0, centred on x/y 0): move it to button_at to assemble.`,
  base: written.base.toString('base64'),
  cover: written.cover.toString('base64'),
  button: written.button.toString('base64'),
  top: +TOP.toFixed(2),
  button_at: [BTN[0], BTN[1], +capZ0.toFixed(2)],
}));
console.log(JSON.stringify(info, (k, v) => typeof v === 'number' ? +v.toFixed(2) : v, 1));

// ================= self-check =================
const fail = [];
// 1. every mesh is a closed 2-manifold: no manifold-3d error, one piece, and in the written STL every edge is used
//    exactly twice, once in each direction
function edgeCheck(buf) {
  const nt = buf.readUInt32LE(80), key = p => p.map(x => Math.round(x * 1e4)).join(','), E = new Map();
  for (let i = 0; i < nt; i++) {
    const o = 84 + i * 50, P = [0, 1, 2].map(k => key([0, 1, 2].map(c => buf.readFloatLE(o + 12 + 12 * k + 4 * c))));
    for (let k = 0; k < 3; k++) { const e = P[k] + '>' + P[(k + 1) % 3]; E.set(e, (E.get(e) || 0) + 1); }
  }
  let bad = 0;
  for (const [e, c] of E) { const [a, b] = e.split('>'); if (c !== 1 || E.get(b + '>' + a) !== 1) bad++; }
  return bad;
}
for (const [k, [m]] of Object.entries(files)) {
  if (m.status() !== 'NoError' || m.isEmpty()) fail.push(`${k}: manifold status ${m.status()}`);
  if (info[k].pieces !== 1) fail.push(`${k}: ${info[k].pieces} separate pieces`);
  const bad = edgeCheck(written[k]);
  if (bad) fail.push(`${k}: ${bad} open or non-manifold edges in the STL`);
}
// 2. USB-C notch: measure the opening in the cover's back wall (inner layer, under the socket) from the meshes:
//    bottom = top of the base tab, top = bottom of the cover above the notch, sides = the cover on either side.
{
  const yi = [OD / 2 - T + 0.1, SOCK - 0.1];
  const col = box(PLUG_X - 0.5, PLUG_X + 0.5, yi[0], yi[1], 0, TOP + 1);
  const zLo = base.intersect(col).boundingBox().max[2], zHi = cover.intersect(col).boundingBox().min[2];
  const row = cover.intersect(box(PLUG_X - 10, PLUG_X + 10, yi[0], yi[1], PLUG_Z - 0.2, PLUG_Z + 0.2)).decompose()
    .map(c => c.boundingBox()).sort((a, b) => a.min[0] - b.min[0]);
  const xLo = row[0].max[0], xHi = row[row.length - 1].min[0];
  const zc = (zLo + zHi) / 2, xc = (xLo + xHi) / 2, want = B.usbc.z_center + BOARD_TOP;
  console.log(`USB-C notch: opening Z ${zLo.toFixed(2)}..${zHi.toFixed(2)} (centre ${zc.toFixed(2)}, want ${want.toFixed(2)} = usbc.z_center ${B.usbc.z_center} + board top ${BOARD_TOP}), ` +
    `X ${xLo.toFixed(2)}..${xHi.toFixed(2)} (centre ${xc.toFixed(2)}, want ${PLUG_X.toFixed(2)})`);
  if (!(Math.abs(zc - want) <= 0.3)) fail.push(`USB-C notch centre Z ${zc.toFixed(2)} differs from ${want.toFixed(2)} by more than 0.3 mm`);
  if (!(Math.abs(xc - PLUG_X) <= 0.3)) fail.push(`USB-C notch centre X ${xc.toFixed(2)} differs from ${PLUG_X.toFixed(2)} by more than 0.3 mm`);
}
// 3. nothing printed overlaps the board, its parts or the other printed parts (allowing 0.01 mm³ of rounding)
for (const [k, r] of Object.entries(report)) {
  const vals = typeof r === 'number' ? { [k]: r } : r;
  for (const [w, v] of Object.entries(vals)) if (v > 0.01) fail.push(`interference ${k} / ${w}: ${v} mm³`);
}
// 4. wall left above the USB-C plug recess
{ const lip = TOP - (PLUG_Z + RECESS_H + ZT); console.log(`USB-C recess: ${lip.toFixed(2)} mm of wall above it`);
  if (lip < RECESS_LIP - 0.01) fail.push(`only ${lip.toFixed(2)} mm of wall above the USB-C plug recess (want ${RECESS_LIP})`); }
if (fail.length) { console.log('self-check FAILED:\n  ' + fail.join('\n  ')); process.exit(1); }
console.log('self-check ok');
