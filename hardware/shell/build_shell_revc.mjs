// Edge KM Switch rev C shell: base + cover as printable STLs.
// Rev C board is 96 x 46 mm: PC 1 USB-C on the left edge, PC 2 USB-C on the right edge, USB-A at the front, nothing at the back.
// Coordinates in mm: X = board x - 48, Y = board y - 23 (back edge is +Y), Z up from the base's bottom face.
// Run:  node build_shell.mjs   (needs `npm install manifold-3d`; set MANIFOLD to its folder if it isn't next to this file)
import fs from 'fs';
import path from 'path';
const here = path.dirname(new URL(import.meta.url).pathname);
const lib = path.join(process.env.MANIFOLD || here, 'node_modules/manifold-3d/manifold.js');
const Module = (await import(lib)).default;
const wasm = await Module(); wasm.setup();
const { Manifold, CrossSection } = wasm;
wasm.setMinCircularEdgeLength(0.3);

// ---- design numbers (docs: Shell details) ----
const OW = 101, OD = 51, T = 2.2, RC = 4, CH = 0.8, VG = 0.5; // outside, wall, corner radius, top/bottom chamfer, split-line V-groove
const FLOOR = 2, SPLIT = 4, TOPIN = 14.3, TOP = 16.3;          // base floor top, split line, cover plate underside, cover top
const BOARD_Z = 6, BOARD_T = 1.6, BOARD_TOP = BOARD_Z + BOARD_T;
const PLUG_Z = 9.2;                                             // USB-C centre: board top 7.6 + half the 3.2 mm socket
const SIDE_Y = 34.5 - 23;                                       // PC 1 (left) and PC 2 (right) USB-C centres
const SOCK = OW / 2 - T + 1.2;                                  // socket face: 1.5 mm past the board edge = 1.2 mm into the 2.2 mm wall
const FRONT_X = [39 - 48, 56 - 48];                             // USB-A centres
const HOLES = [[3.5, 42.5], [92.5, 42.5], [92.5, 3.5], [67.5, 3.5]].map(([x, y]) => [x - 48, y - 23]);
const BEAD = 0.4, RAIL_GAP = 0.1;                               // snap bead; rail sits 0.1 mm inside the cover wall

// ---- helpers ----
const rr = (w, d, r) => CrossSection.square([w - 2 * r, d - 2 * r], true).offset(r, 'Round', 2, 64);
const ext = (cs, z0, h) => Manifold.extrude(cs, h).translate([0, 0, z0]);
const box = (x0, x1, y0, y1, z0, z1) => Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0]);
const cyl = (r, x, y, z0, z1) => Manifold.cylinder(z1 - z0, r, r, 64).translate([x, y, z0]);
const poly = (pts, z0, z1) => ext(new CrossSection([pts], 'NonZero'), z0, z1 - z0);
const U = (...a) => Manifold.union(a.flat());
// convex outer body with chamfered bottom / top edges (hull of rounded rectangles)
function body(z0, z1, chB, chT) {
  const layer = (inset, z) => ext(rr(OW - 2 * inset, OD - 2 * inset, RC - inset), z, 0.001);
  return Manifold.hull([layer(chB, z0), layer(0, z0 + chB), layer(0, z1 - chT - 0.001), layer(chT, z1 - 0.001)]);
}
const cavity = (z0, z1, grow = 0) => ext(rr(OW - 2 * T + 2 * grow, OD - 2 * T + 2 * grow, RC - T + grow), z0, z1 - z0);

// ================= BASE =================
let base = body(0, SPLIT, CH, VG).subtract(cavity(FLOOR, SPLIT + 1));
const baseAdd = [];
for (const [x, y] of HOLES) {
  baseAdd.push(cyl(2.6, x, y, FLOOR - 0.01, BOARD_Z));      // standoff Ø5.2, 4 mm
  baseAdd.push(cyl(1.4, x, y, BOARD_Z - 0.01, 7.4));        // locating peg Ø2.8 through the board's Ø3.2 hole
}
// snap rail: 1.2 mm rib inside the wall, Z 2..5.8, bead 0.4 at Z 4.9..5.5 with a 45° lead-in on top
const iw = OW / 2 - T - RAIL_GAP, id = OD / 2 - T - RAIL_GAP;   // rail outer faces
// explicit transform: build rails with warp-free affine matrices
function railM(axis, a0, a1, side) {
  const prof = [[0, FLOOR], [1.2, FLOOR], [1.2, 5.8], [0, 5.8], [0, 5.5], [-(BEAD + RAIL_GAP), 5.1], [-(BEAD + RAIL_GAP), 4.9], [0, 4.9]];
  const m = Manifold.extrude(new CrossSection([prof]), a1 - a0); // (u, v, w)
  // world = M * (u, v, w, 1); columns: u-axis, v-axis, w-axis, origin  (Mat4x3 column-major, 12 numbers)
  let ux, uy, wx, wy, ox, oy;
  if (axis === 'x') { ux = 0; uy = -side; wx = 1; wy = 0; ox = a0; oy = side * id; }
  else { ux = -side; uy = 0; wx = 0; wy = 1; ox = side * iw; oy = a0; }
  // Mat4, column-major: u-axis, v-axis (= Z), w-axis, origin
  return m.transform([ux, uy, 0, 0, 0, 0, 1, 0, wx, wy, 0, 0, ox, oy, 0, 1]);
}
const railLen = OD - 2 * T - 8;
// side rails stop at the USB-C notches
for (const side of [-1, 1]) for (const [a0, a1] of [[-railLen / 2, SIDE_Y - 6.75], [SIDE_Y + 6.75, railLen / 2]]) if (a1 - a0 > 1) baseAdd.push(railM('y', a0, a1, side));
for (const [x0, x1] of [[2, 32], [63.2, 94]]) baseAdd.push(railM('x', x0 - 48, x1 - 48, -1));    // front, between the USB-A notches
baseAdd.push(railM('x', 2 - 48, 94 - 48, 1));                                                  // back: one long rail, no ports
// port tabs that fill each cover notch below the opening
// side USB-C: stepped tab, 9.0 wide under the socket hole (inner 1.2 mm of the wall), 12.6 wide under the plug recess (outer 1.0 mm)
for (const s of [-1, 1]) {
  const xi = [s * (OW / 2 - T), s * SOCK].sort((a, b) => a - b), xo = [s * SOCK, s * OW / 2].sort((a, b) => a - b);
  baseAdd.push(box(xi[0], xi[1], SIDE_Y - 4.5, SIDE_Y + 4.5, SPLIT - 0.01, PLUG_Z - 1.8));
  baseAdd.push(box(xo[0], xo[1], SIDE_Y - 6.3, SIDE_Y + 6.3, SPLIT - 0.01, PLUG_Z - 3.75));
}
for (const x of FRONT_X) baseAdd.push(box(x - 6.6, x + 6.6, -OD / 2, -OD / 2 + T, SPLIT - 0.01, SPLIT + 3.35));
base = U(base, ...baseAdd);

// ================= COVER =================
let cover = body(SPLIT, TOP, VG, CH).subtract(cavity(SPLIT - 1, TOPIN));
const cut = [];
// side walls: tight 9.4 x 3.6 hole around the socket (inner 1.2 mm), 13 x 7.5 x 1.0 recess for the plug body (outer 1.0 mm).
// Both are notches open at the bottom edge, so the cover prints without bridges.
for (const s of [-1, 1]) {
  const xi = [s * (OW / 2 - T - 0.5), s * (SOCK + 0.01)].sort((a, b) => a - b), xo = [s * (SOCK - 0.01), s * (OW / 2 + 1)].sort((a, b) => a - b);
  cut.push(box(xi[0], xi[1], SIDE_Y - 4.7, SIDE_Y + 4.7, SPLIT - 1, PLUG_Z + 1.8));
  cut.push(box(xo[0], xo[1], SIDE_Y - 6.5, SIDE_Y + 6.5, SPLIT - 1, PLUG_Z + 3.75));
}
for (const x of FRONT_X) cut.push(box(x - 6.8, x + 6.8, -OD / 2 - 1, -OD / 2 + T + 0.5, SPLIT - 1, SPLIT + 9.55));
// snap groove (0.45 deep, Z 4.85..5.55) and a 45° lead-in on the inside bottom edge
cut.push(cavity(4.85, 5.55, 0.45));
cut.push(Manifold.hull([cavity(SPLIT - 0.01, SPLIT, 0.45), cavity(SPLIT + 0.45, SPLIT + 0.46, 0)]));
// top: button tab (U-slot), hinge thinned to 1 mm, pair-button hole
const cx = 25 - 48, cy = 10.5 - 23;
cut.push(poly([[cx - 4.8, cy - 4.8], [cx + 4.8, cy - 4.8], [cx + 4.8, cy + 4], [cx + 4, cy + 4], [cx + 4, cy - 4], [cx - 4, cy - 4], [cx - 4, cy + 4], [cx - 4.8, cy + 4]], TOPIN - 1, TOP + 1));
cut.push(box(cx - 4, cx + 4, cy + 4, cy + 5.5, TOPIN - 1, TOP - 1));
cut.push(cyl(1.5, 25 - 48, 18 - 23, TOPIN - 1, TOP + 1));                                  // SW2 (pair) Ø3
// rev A's three vent slots sat over its LDO; in rev B that spot is the tab hinge and U7 (AP2112K, ~0.3 W) needs none, so they are left out
// LED windows: Ø3 pocket up to 0.6 mm under the top face, then a 1.0 x 2.6 mm slit through that skin
// (front-to-back), so the LED shows through an open slit and no second filament is needed
const SLIT_W = 1.0, SLIT_L = 2.6;
for (const x of [24.5, 28.5]) {
  cut.push(cyl(1.5, x - 48, 3 - 23, TOPIN - 1, TOP - 0.6));
  cut.push(box(x - 48 - SLIT_W / 2, x - 48 + SLIT_W / 2, 3 - 23 - SLIT_L / 2, 3 - 23 + SLIT_L / 2, TOP - 1, TOP + 1));
}
// cover markings, 0.6 mm deep (rev C: no power bolt; the PC monitors move next to their side ports; all marks follow the 46 mm board)
const MARKS = JSON.parse(fs.readFileSync(path.join(here, 'marks.json'), 'utf8'));
const tris = [];
for (const ic of MARKS.icons) {
  if (ic.key === 'power') continue;
  const dx = ic.key === 'pc-a' ? -32.45 : ic.key === 'pc-b' ? 4.55 : 0, dy = (ic.key === 'pc-a' || ic.key === 'pc-b') ? -9 : 6, f = ic.floor;
  for (let i = 0; i < f.length; i += 6) {
    const t = [[f[i] + dx, f[i + 1] + dy], [f[i + 2] + dx, f[i + 3] + dy], [f[i + 4] + dx, f[i + 5] + dy]];
    const area = (t[1][0] - t[0][0]) * (t[2][1] - t[0][1]) - (t[2][0] - t[0][0]) * (t[1][1] - t[0][1]);
    if (Math.abs(area) < 1e-6) continue;
    tris.push(area > 0 ? t : [t[0], t[2], t[1]]);
  }
}
const markCS = CrossSection.union(tris.map(t => new CrossSection([t]))).offset(0.005, 'Miter');
cut.push(ext(markCS, TOP - MARKS.depth, 1));
cover = cover.subtract(U(...cut));
const add = [];
for (const [x, y] of HOLES) add.push(cyl(2.6, x, y, BOARD_TOP - 0.1, TOPIN + 0.01).subtract(cyl(1.7, x, y, BOARD_TOP - 0.2, BOARD_TOP + 1)));
add.push(cyl(1.6, cx, cy, 12.1, TOPIN + 0.01));                                           // plunger, 0.2 mm above SW1
for (const x of [24.5, 28.5]) add.push(box(x - 48 - 2, x - 48 + 2, 3 - 23 - 2, 3 - 23 + 2, 7.9, TOPIN + 0.01)
  .subtract(box(x - 48 - 1.5, x - 48 + 1.5, 3 - 23 - 1.5, 3 - 23 + 1.5, 7, TOPIN + 0.1)));  // light tubes, open into the window
cover = U(cover, ...add);

// ================= checks against the board =================
const parts = {
  board: ext(rr(96, 46, 2), BOARD_Z, BOARD_T),
  usbA1: box(FRONT_X[0] - 6.55, FRONT_X[0] + 6.55, -30, -16, BOARD_TOP, BOARD_TOP + 5.7),
  usbA2: box(FRONT_X[1] - 6.55, FRONT_X[1] + 6.55, -30, -16, BOARD_TOP, BOARD_TOP + 5.7),
  // USB-C sockets on the side edges (face 1.5 mm past the board edge), 3.2 mm tall on the board, and plug bodies pushed in to the face
  usbC1: box(-SOCK, -SOCK + 7.3, SIDE_Y - 4.47, SIDE_Y + 4.47, BOARD_TOP, BOARD_TOP + 3.2),
  usbC2: box(SOCK - 7.3, SOCK, SIDE_Y - 4.47, SIDE_Y + 4.47, BOARD_TOP, BOARD_TOP + 3.2),
  plug1: box(-60, -SOCK, SIDE_Y - 6.2, SIDE_Y + 6.2, PLUG_Z - 3.45, PLUG_Z + 3.45),
  plug2: box(SOCK, 60, SIDE_Y - 6.2, SIDE_Y + 6.2, PLUG_Z - 3.45, PLUG_Z + 3.45),
  esp32: box(1.81 - 48, 19.81 - 48, 0.5 - 23, 26 - 23, BOARD_TOP, BOARD_TOP + 3.1),
  sw1: box(22 - 48, 28 - 48, 7.5 - 23, 13.5 - 23, BOARD_TOP, BOARD_TOP + 4.3),
  sw2: box(22.5 - 48, 27.5 - 48, 15.5 - 23, 20.5 - 23, BOARD_TOP, BOARD_TOP + 1.5),
};
const report = {};
for (const [k, p] of Object.entries(parts)) {
  report[k] = { base: +base.intersect(p).volume().toFixed(3), cover: +cover.intersect(p).volume().toFixed(3) };
}
// pegs pass through the board holes, so subtract them from the board check
report.board.base = +base.intersect(parts.board).subtract(U(...HOLES.map(([x, y]) => cyl(1.6, x, y, 0, 20)))).volume().toFixed(3);
report.board.cover = +cover.intersect(parts.board).subtract(U(...HOLES.map(([x, y]) => cyl(2.7, x, y, 0, 20)))).volume().toFixed(3);
report.baseCover = +base.intersect(cover).volume().toFixed(3);

// ================= STL export =================
function stl(m, file) {
  const mesh = m.getMesh(), v = mesh.vertProperties, t = mesh.triVerts, n = mesh.numProp, nt = t.length / 3;
  const buf = Buffer.alloc(84 + nt * 50); buf.write('Edge KM Switch rev C', 0); buf.writeUInt32LE(nt, 80);
  for (let i = 0; i < nt; i++) {
    const o = 84 + i * 50, P = [0, 1, 2].map(k => [0, 1, 2].map(c => v[t[3 * i + k] * n + c]));
    const a = P[1].map((x, c) => x - P[0][c]), b = P[2].map((x, c) => x - P[0][c]);
    const N = [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], L = Math.hypot(...N) || 1;
    N.forEach((x, c) => buf.writeFloatLE(x / L, o + 4 * c));
    P.forEach((p, k) => p.forEach((x, c) => buf.writeFloatLE(x, o + 12 + 12 * k + 4 * c)));
  }
  fs.writeFileSync(file, buf);
  return nt;
}
const out = process.argv[2] || here;
// base prints as built (bottom on the bed); cover prints upside down (top face on the bed)
const coverPrint = cover.rotate([180, 0, 0]).translate([0, 0, TOP]);
const info = {
  base: { tris: stl(base, path.join(out, 'EdgeKM_RevC_base.stl')), genus: base.genus(), volume: +base.volume().toFixed(1), bbox: base.boundingBox() },
  cover: { tris: stl(coverPrint, path.join(out, 'EdgeKM_RevC_cover.stl')), genus: cover.genus(), volume: +cover.volume().toFixed(1), bbox: coverPrint.boundingBox() },
  interference_mm3: report,
};
console.log(JSON.stringify(info, (k, v) => typeof v === 'number' ? +v.toFixed(2) : v, 1));
// debug: does each top-plate cut go through?
if (process.env.DEBUG) for (const [n, b] of Object.entries({ slot: box(cx - 4.8, cx + 4.8, cy - 4.8, cy - 4, TOPIN, TOP), sw2: cyl(1.4, 25 - 48, 18 - 23, TOPIN, TOP), slitA: box(24.5-48-0.45, 24.5-48+0.45, -20-1.25, -20+1.25, TOPIN, TOP), slitB: box(28.5-48-0.45, 28.5-48+0.45, -20-1.25, -20+1.25, TOPIN, TOP), marksVsSlits: ext(markCS, TOP - 1, 2).intersect(box(24.5-48-0.6, 28.5-48+0.6, -20-1.4, -20+1.4, TOP-1, TOP+1)) })) console.log(n, (n === "marksVsSlits" ? b : cover.intersect(b)).volume().toFixed(3));
if (process.env.DEBUG) {
  const comps = cover.decompose(); for (const c of comps) console.log('cover comp', c.volume().toFixed(1), JSON.stringify(c.boundingBox()));
  console.log('base components', base.decompose().length);
  const bi = cover.intersect(parts.board).subtract(U(...HOLES.map(([x, y]) => cyl(2.7, x, y, 0, 20))));
  for (const c of bi.decompose()) console.log('board hit', JSON.stringify(c.boundingBox()), c.volume().toFixed(3));
}
