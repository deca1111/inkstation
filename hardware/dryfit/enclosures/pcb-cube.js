// PCB cube (v4): the bevelled cube of v3, with one made PCB behind the screen.
//   BODY (one piece, open at the bottom): in the bevel, the screen and the PCB
//   stacked on the same 4 holes, components toward the inside; the button in the
//   top, the switch in the back; the vents of the sensor in the right side, those
//   of the charger in the back. Air comes in through the bottom, under the charger.
//   BOTTOM (a plate, two tongues at the front, two screws at the back): the cell
//   holder, so that the weight is low, and the wall that shelters the sensor.
// Needs the v4 circuit (the variant "PCB cube v4"), with the mini TP4056 (17.6 × 13.8 mm).
// Run:  await ink.run('enclosures/pcb-cube.js', { gap: 6 })
// mm; x = width, y = height, z+ = toward the front.
const P = {
  t: 2.5, W: 98, D: 53, H: 52, ang: 60, Ls: 46,
  gap: 6, // spacers between screen and PCB: the white connector of the screen is 4.5 mm high
  pinH: 2.5, // plastic of the pin headers under the modules
  btnX: -38, btnZ: -16, // button, in the top
  swX: 41, swY: 37, // switch, upright in the back
  foot: 3, // height of the feet: the air of the charger comes in under the case
  ...args,
};
const { t, W, D, H, ang, Ls, gap, pinH } = P;
const Zf = D / 2, rad = (ang * Math.PI) / 180, rise = Ls * Math.sin(rad), run = Ls * Math.cos(rad), hf = H - rise;
const back = Zf - D + t, front = Zf - t, left = -W / 2 + t, right = W / 2 - t, floor = t;
const PRINT = '#c9b6ff', HOLE = '#ff6b5e', BRASS = '#d8b04a';

ink.clearShapes();
ink.shape({
  type: 'extrude', name: 'Shell', color: '#a98bff', opacity: 0.14, wall: t,
  profile: [[Zf, 0], [Zf, hf], [Zf - run, H], [Zf - D, H], [Zf - D, 0]],
  dims: [D, H, W], p: [0, 0, Zf - D / 2], r: [0, -90, 0],
});

// ---- the stack in the bevel: screen, spacers, PCB
const ny = Math.cos(rad), nz = Math.sin(rad); // outward normal of the bevel
const mz = Zf - run / 2, my = hf + rise / 2; // middle of the slope (outside)
const gy = my - ny * (t + 0.3), gz = mz - nz * (t + 0.3); // front of the glass
const scr = [0, gy - ny * 8.2, gz - nz * 8.2];
ink.set('screen', { p: scr, r: [ang, 0, 0], mount: 'screws' });
ink.shape({ type: 'box', name: 'Window · screen', color: HOLE, opacity: 0.5, dims: [70, t + 0.6, 32], p: [-3.5, my - ny * (t + 0.3), mz - nz * (t + 0.3)], r: [ang, 0, 0] });

// the PCB turns its back to the screen: same size, same 4 holes. dryfit places on a
// 2.54 mm grid: the 2 × 4 pads of the screen fall 0.5 mm off their real place.
await ink.board({
  cols: 36, rows: 14, mm: [91.8, 37.5], pcb: true, standoff: { len: 0, side: 'under' },
  items: {
    screen: { at: [0, 5] }, charger: { at: [7, 4] }, inPlus: { at: [1, 4] }, inMinus: { at: [1, 9] },
    esp: { at: [16, 6], rot: 1, mount: 'solder' }, pullup: { at: [25, 7], rot: 1 },
    divider: { at: [10, 6] }, usbSense: { at: [2, 0] }, sensor: { at: [32, 5], conn: 'solder' },
    // wires soldered near the bottom edge; the plugs of the button and the switch are along the cables
    battery: { at: [8, 1], conn: 'solder' }, switch: { at: [24, 1], conn: 'solder' }, button: { at: [12, 1], conn: 'solder' },
  },
});
// (the origin of a board is under it, that of the screen 6 mm behind it)
const br = [ang + 180, 0, 0], bp = [0, scr[1] + ny * (6 - gap), scr[2] + nz * (6 - gap)];
ink.set('board', { p: bp, r: br });
// a point of the board: x, h = height above its component side, v = up along the slope
const at = (x, h, v) => [x, bp[1] - ny * (1.6 + h) + Math.sin(rad) * v, bp[2] - nz * (1.6 + h) - Math.cos(rad) * v];
for (const sx of [-1, 1]) for (const sv of [-1, 1]) {
  ink.shape({ type: 'cylinder', name: `Spacer ${gap} mm · screen to PCB`, color: BRASS, opacity: 1, dims: [4.5, gap, 4.5], p: at(sx * 43.1, -1.6, sv * 15.95), r: [ang, 0, 0] });
}

// ---- on the PCB: charger at the left end, on pin headers (the 8 pins of the screen
// are soldered under it), its USB-C against the left side
const tpX = left + 11.05; // 0.3 mm of play for its nose when the stack goes in
ink.set('tp', { p: at(tpX, pinH, 0), r: br });
// sensor at the right end, upright on a right-angle header, chips toward the vents
const chipX = right - 1;
ink.set('sensor', { p: at(chipX, 1.6 + 5.6, 0), r: [ang - 90, 0, 90], header: 'none' });
ink.shape({ type: 'box', name: 'Right-angle header 1×4 · sensor', color: '#1b1b1d', opacity: 1, dims: [2.5, 2.5, 10.2], p: at(39.2, 0, 0), r: br });
// the other headers: 2 × 4 pins between screen and PCB, and those that carry the charger
const PLASTIC = '#1b1b1d';
ink.shape({ type: 'box', name: 'Pin header 2×4 · screen', color: PLASTIC, opacity: 1, dims: [5.1, gap - 1.2, 10.2], p: at(-42.7, -2.7, 0), r: [ang, 0, 0] });
for (const s of [-1, 1]) {
  ink.shape({ type: 'box', name: 'Pin header · charger (IN)', color: PLASTIC, opacity: 1, dims: [2.5, pinH - 0.95, 2.5], p: at(tpX - 5.95, 0.9, s * 6.05), r: br });
  ink.shape({ type: 'box', name: 'Pin header 1×2 · charger (OUT, B)', color: PLASTIC, opacity: 1, dims: [2.5, pinH - 0.95, 5], p: at(tpX + 8, 0.9, s * 4.78), r: br });
}

// ---- button in the top, switch in the back (I up)
ink.set('button', { p: [P.btnX, H - t - 11.6, P.btnZ], r: [0, 0, 0] });
ink.set('switch', { p: [P.swX, P.swY, back + 15], r: [-90, -90, 0] });

// ---- bottom: the cell holder, screwed through the hole in its bottom
const batZ = back + 0.5 + 10.5;
ink.set('battery', { p: [0, floor, batZ], r: [0, 0, 0] });
for (const s of [-1, 1]) {
  ink.shape({ type: 'cylinder', name: 'Body boss (M3 insert) · bottom screw', color: PRINT, opacity: 0.55, dims: [7, 9, 7], p: [s * (right - 3.5), floor, back + 3.5] });
  ink.shape({ type: 'box', name: 'Tongue of the bottom · front', color: PRINT, opacity: 0.55, dims: [14, 3, 2], p: [s * 28, floor, front - 1.2] });
}
// between the cell and the sensor, against the warm air of the charger; it comes with the bottom
ink.shape({ type: 'box', name: 'Shelter wall · sensor', color: PRINT, opacity: 0.4, dims: [1.2, 17, 20], p: at(41.3, 5, -4), r: br });

// ---- openings
// USB-C: the overmold of a plug is 12.35 × 6.5 at most; the hole guides it and takes the side loads
ink.shape({ type: 'box', name: 'Hole · charging USB-C (left side, tilted like the screen)', color: HOLE, opacity: 0.6, dims: [t + 0.6, 7.1, 12.9], p: at(-W / 2 + t / 2, pinH + 2.6 - 3.55, 0), r: br });
ink.shape({ type: 'cylinder', name: 'Hole · button', color: HOLE, opacity: 0.6, dims: [7.5, t + 0.6, 7.5], p: [P.btnX, H - t - 0.3, P.btnZ] });
ink.shape({ type: 'box', name: 'Hole · switch', color: HOLE, opacity: 0.6, dims: [8.6, 13, t + 0.6], p: [P.swX, P.swY - 6.5, back - t / 2] });
ink.shape({ type: 'box', name: 'Vents · sensor (slots)', color: HOLE, opacity: 0.6, dims: [t + 0.6, 7, 11], p: at(W / 2 - t / 2, 7.5, 0), r: br });
// the charger gives off about 1.5 W at 1 A: cool air in under it, warm air out higher, in the back
for (let k = 0; k < 6; k++) {
  ink.shape({ type: 'box', name: 'Vents · charger, in (bottom)', color: HOLE, opacity: 0.6, dims: [2, t + 0.6, 13], p: [-36 + 4 * k, -0.3, 12] });
  ink.shape({ type: 'box', name: 'Vents · charger, out (back)', color: HOLE, opacity: 0.6, dims: [2, 16, t + 0.6], p: [-42 + 4 * k, 27, back - t / 2] });
}

// ---- four feet, part of the bottom; the two screws go up through those at the back.
// Everything above was placed with the case on the mat: lift it onto its feet.
ink.move([...ink.status().parts, ...ink.state().shapes.map((s) => s.id)], [0, P.foot, 0]);
for (const s of [-1, 1]) {
  for (const z of [back + 3.5, front - 3]) ink.shape({ type: 'cylinder', name: 'Foot of the bottom', color: PRINT, opacity: 0.8, dims: [10, P.foot, 10], p: [s * (right - 3.5), 0, z] });
  ink.shape({ type: 'cylinder', name: 'Hole · bottom screw (M3, head sunk in the foot)', color: HOLE, opacity: 0.6, dims: [6.2, P.foot + 0.2, 6.2], p: [s * (right - 3.5), -0.1, back + 3.5] });
}

const OPEN = /^(Shell|Hole|Window|Vents)/;
const hits = (id, skip) => ink.collisions({ shapes: true, show: false })
  .filter((c) => c.a === id || c.b === id).map((c) => (c.a === id ? c.b : c.a))
  .map((o) => ({ id: o, name: ink.describe(o).name }))
  .filter((o) => !skip.includes(o.id) && !OPEN.test(o.name)).map((o) => o.name);
const probe = (o, skip) => {
  ink.shape({ opacity: 0.3, color: '#ffb020', ...o });
  const { id } = ink.state().shapes.find((s) => s.name === o.name);
  const r = hits(id, skip);
  if (!args.showProbes) ink.remove(id);
  return r;
};
// ---- the USB plug of the ESP (12 × 6.5, 25 long), bottom and cell removed
const espX = 3.81, usb = probe({ type: 'box', name: 'Probe · USB plug of the ESP', dims: [12, 6.5, 25], p: at(espX, pinH + 2.6 - 3.25, -3.6 - 12.5).map((v, k) => (k === 1 ? v + P.foot : v)), r: br }, ['battery']);

// ---- checks
const st = ink.state().shapes, shell = st.find((s) => s.name === 'Shell');
const solid = new Set(st.filter((s) => !OPEN.test(s.name)).map((s) => s.id));
const bumps = ink.collisions({ shapes: true, show: false })
  .filter((c) => !OPEN.test(c.names[0]) && !OPEN.test(c.names[1])).filter((c) => !(solid.has(c.a) && solid.has(c.b)));
return {
  size: `${W} × ${D} × ${H} mm (W × D × H), ${H + P.foot} mm high on its feet`,
  collisions: bumps.map((c) => `${c.names.join(' ↔ ')}: ${c.depth} mm`),
  outside: ink.fits(shell.id).filter((f) => !f.fits),
  espUsb: usb.length ? `blocked by: ${usb.join(', ')}` : 'free once the bottom is off',
  board: ink.board().warnings,
  routes: ink.route(),
  cables: ink.cables().filter((c) => !c.ok).map((c) => `${c.cable}: ${c.problems.join('; ')}`),
};
