// What stands by the track in the 1.4.0's worlds, drawn from shapes: gen-sprites.mjs packs them with the rest.
// Each world has something tall, something small, a sign, a corner marker and one or two landmarks.
const sq = (v) => v * v;
const ell = (x, y, cx, cy, rx, ry) => sq((x - cx) / rx) + sq((y - cy) / ry) <= 1;
const box = (x, y, x0, y0, x1, y1) => x >= x0 && x < x1 && y >= y0 && y < y1;
const hash = (a, b) => { let h = Math.imul(a + 1, 374761393) + Math.imul(b + 1, 668265263); h = Math.imul(h ^ (h >>> 13), 1274126177); return (h ^ (h >>> 16)) >>> 0; };
const LETTER_K = ["W...W", "W..W.", "W.W..", "WW...", "W.W..", "W..W.", "W...W"];

/** @param shape (w, h, paint) => sprite, given its ink outline; @param K the palette's keys. */
export function worldSprites(shape, K) {
  const letter = (x, y, x0, y0, px) => {
    const u = Math.floor((x - x0) / px), v = Math.floor((y - y0) / px);
    return u >= 0 && u < 5 && v >= 0 && v < 7 && LETTER_K[v][u] === "W";
  };
  return {
    // ---- inside the Kode: a can capacitor, a chip resistor, a chip with the K, an LED; a coil and a crystal.
    capacitor: shape(16, 22, (x, y) => {
      if (y > 19) return (x > 4 && x < 6) || (x > 10 && x < 12) ? K.M : 0;
      if (ell(x, y, 8, 4, 6.8, 2.8)) return Math.abs(x - 8) < 0.6 || Math.abs(y - 4) < 0.5 ? K.X : K.M;
      if (!(x > 1.2 && x < 14.8 && y > 4 && y < 17) && !ell(x, y, 8, 17, 6.8, 2.6)) return 0;
      if (x > 10.5) return y > 7 && y < 15 && Math.floor(y) % 4 === 0 && x < 13.5 ? K.V : K.M;
      return x < 3.5 ? K.C : x < 5 ? K.K : K.V;
    }),
    resistor: shape(16, 9, (x, y) => {
      if (y < 1 || y > 8 || x < 1 || x > 15) return 0;
      if (x < 4 || x > 12) return y < 3 ? K.W : K.M;
      if (y < 2.5) return K.X;
      return [K.T, K.R, K.G][Math.floor((x - 5) / 2)] && Math.floor(x) % 2 ? [K.T, K.R, K.G, K.G][Math.floor((x - 5) / 2)] : K.X;
    }),
    chip: shape(28, 20, (x, y) => {
      if (y >= 15) return y < 19 && Math.floor(x - 2) % 4 < 2 && x > 2 && x < 26 ? K.M : 0;
      if (!box(x, y, 1, 1, 27, 15)) return 0;
      if (y < 2.5) return K.M;
      if (ell(x, y, 4.5, 5.5, 1.3, 1.3)) return K.G;
      if (letter(x, y, 11.5, 5, 1.2)) return K.G;
      return K.U;
    }),
    led: shape(10, 15, (x, y) => {
      if (y > 10) return (x > 2.5 && x < 4) || (x > 6 && x < 7.5) ? K.M : 0;
      if (y > 8) return x > 0.8 && x < 9.2 ? K.R : 0;
      if (!(ell(x, y, 5, 4.5, 3.8, 3.8) || box(x, y, 1.2, 4.5, 8.8, 8))) return 0;
      if (ell(x, y, 5, 5, 1.6, 2)) return K.W;
      return x < 3.4 ? K.H : ell(x, y, 5, 5, 2.8, 3) ? K.H : K.A;
    }),
    coil: shape(40, 34, (x, y) => {
      if (y > 29) return y < 33 && x > 5 && x < 35 ? K.U : 0;
      const d = Math.hypot((x - 20) / 1.15, y - 15), a = Math.atan2(y - 15, x - 20);
      if (d > 14.6 || d < 5.4) return 0;
      const t = ((a / Math.PI) * 11 + d * 0.06 + 22) % 1;
      return t < 0.18 ? K.B : t < 0.5 ? K.O : t < 0.75 ? K.Y : K.H;
    }),
    battery: shape(46, 30, (x, y) => {
      if (box(x, y, 41, 9, 45, 21)) return K.M;
      if (!box(x, y, 1, 2, 41, 28)) return 0;
      if (y < 4) return K.W;
      if (x < 5 || x > 38) return K.M;
      if (letter(x, y, 8, 7, 2.4)) return K.W;
      for (let i = 0; i < 3; i++) if (box(x, y, 23 + i * 5, 9, 26.5 + i * 5, 23)) return i < 2 ? K.L : K.G;
      return y > 24 ? K.K : K.V;
    }),
    // ---- the city: a tower of flats, a hover cab, a hanging sign, a light post; a skyscraper and a noodle cart.
    flats: shape(20, 32, (x, y) => {
      if (box(x, y, 9, 0, 10.5, 4)) return y < 1.5 ? K.R : K.X;
      if (!box(x, y, 1, 4, 19, 32)) return 0;
      if (y < 5.5) return K.P;
      if (x > 15.5) return K.U;
      const u = Math.floor((x - 2) / 3), v = Math.floor((y - 7) / 3);
      if (y > 7 && (x - 2) % 3 > 1 && (y - 7) % 3 > 1) return [K.G, K.C, K.U, K.H, K.U, K.P][hash(u, v) % 6];
      return K.V;
    }),
    cab: shape(20, 12, (x, y) => {
      if (y > 9 && y < 11) return x > 3 && x < 17 ? K.C : 0;
      if (box(x, y, 8, 0, 12, 2)) return K.W;
      if (y < 5 && x > 4.5 + (4 - y) * 0.4 && x < 15.5 - (4 - y) * 0.4 && y > 1.5) return Math.abs(x - 10) < 0.7 ? K.S : K.C;
      if (y >= 5 && y < 9 && x > 1 && x < 19) return x < 3 ? K.H : x > 17 ? K.R : Math.floor(y) === 7 ? ((Math.floor(x) % 2) ? K.I : K.H) : K.Y;
      return 0;
    }),
    neonsign: shape(18, 30, (x, y) => {
      if (y > 23) return box(x, y, 8, 23, 10, 30) ? K.X : 0;
      if (!box(x, y, 1, 1, 17, 23)) return 0;
      if (x < 2.5 || x > 15.5 || y < 2.5 || y > 21.5) return K.P;
      if (letter(x, y, 5, 4, 1.6)) return K.C;
      if (y > 17 && y < 20) return Math.floor(x) % 3 ? K.H : K.U;
      return K.U;
    }),
    bollard: shape(8, 14, (x, y) => {
      if (y > 11) return y < 13 && x > 1 && x < 7 ? K.X : 0;
      if (!box(x, y, 2, 1, 6, 11.5)) return 0;
      return y < 4 ? K.W : Math.floor(y / 2) % 2 ? K.P : K.C;
    }),
    tower: shape(30, 60, (x, y) => {
      const ax = Math.abs(x - 15);
      if (y < 10) return ax < 0.8 ? (y < 2 ? K.R : K.M) : 0;
      if (ell(x, y, 15, 17, 14, 2.6) && !ell(x, y - 0.4, 15, 16.6, 11.6, 1.3)) return K.C;
      const w = y < 14 ? 3 : y < 30 ? 7 : y < 44 ? 10 : 13;
      if (ax > w) return 0;
      if (y === Math.floor(y) || (y > 29.9 && y < 31) || (y > 43.9 && y < 45)) return K.P;
      if (ax > w - 1.2) return K.C;
      const u = Math.floor(x / 3), v = Math.floor(y / 3);
      if (x % 3 > 1 && y % 3 > 1 && y > 15) return [K.G, K.H, K.V, K.C, K.V, K.V][hash(u + 7, v) % 6];
      return K.U;
    }),
    cart: shape(30, 24, (x, y) => {
      if (y < 7 && y > 1) return x > 1 + (6 - y) * 0.5 && x < 29 - (6 - y) * 0.5 ? (Math.floor(x / 4) % 2 ? K.W : K.R) : 0;
      if (y < 13) { if (x < 3 || x > 27) return x > 1.5 && x < 28.5 ? K.X : 0; if (ell(x, y, 9, 9.5, 1.8, 2.2) || ell(x, y, 21, 9.5, 1.8, 2.2)) return K.O; return K.H; }
      if (y < 19) return x > 1.5 && x < 28.5 ? (y < 14.2 ? K.G : Math.floor(x) % 6 === 0 ? K.S : K.P) : 0;
      return ell(x, y, 7, 20, 2.8, 2.8) || ell(x, y, 23, 20, 2.8, 2.8) ? K.X : 0;
    }),
    // ---- the volcano: a burnt tree, a hot rock, a warning board, a shard of glass; a lava fountain and a stone head.
    burnt: shape(18, 24, (x, y) => {
      const line = (x0, y0, x1, y1, w) => { const l = Math.hypot(x1 - x0, y1 - y0), t = Math.max(0, Math.min(1, ((x - x0) * (x1 - x0) + (y - y0) * (y1 - y0)) / (l * l))); return Math.hypot(x - x0 - t * (x1 - x0), y - y0 - t * (y1 - y0)) < w * (1 - 0.55 * t); };
      if (line(9, 24, 9, 9, 2.4) || line(9, 15, 3, 6, 1.6) || line(9, 12, 15, 3, 1.6) || line(5, 9, 1.5, 9, 0.9) || line(9, 10, 8, 1, 1.4) || line(12, 7.5, 16.5, 8, 0.9))
        return (Math.floor(x) + Math.floor(y * 2)) % 5 === 0 && y > 11 ? K.F : x > 9.4 ? K.Q : K.X;
      return 0;
    }),
    hotrock: shape(18, 11, (x, y) => {
      if (!(ell(x, y, 9, 10, 8.4, 8.6) && y < 10)) return 0;
      const c = Math.abs(((x * 1.3 + 2 * Math.sin(y)) % 6) - 3);
      if (c < 0.6 && y > 3) return y > 6 ? K.G : K.F;
      return y < 4 || x < 5 ? K.X : K.Q;
    }),
    warning: shape(20, 18, (x, y) => {
      if (y > 14) return (x > 4 && x < 6) || (x > 14 && x < 16) ? K.X : 0;
      if (!box(x, y, 1, 1, 19, 14)) return 0;
      if (y < 2.2 || y > 12.8) return Math.floor(x / 2) % 2 ? K.I : K.Y;
      const h = 11.5 - Math.abs(x - 10) * 1.1;   // a little volcano, spitting
      if (y > 12 - h * 0.62 && Math.abs(x - 10) < 7) return Math.abs(x - 10) < 1.2 ? K.F : K.Q;
      if (Math.hypot(x - 10, y - 3.8) < 1.2 || Math.hypot(x - 7, y - 5) < 0.8 || Math.hypot(x - 13, y - 5) < 0.8) return K.F;
      return K.Y;
    }),
    shard: shape(12, 13, (x, y) => {
      const s = (cx, top, w) => y > top && y < 12 && Math.abs(x - cx) < Math.min(w, (y - top) * 0.55);
      if (s(6, 0.5, 2.6)) return x < 6 ? K.F : K.R;
      if (s(2.8, 5, 1.9)) return x < 2.8 ? K.O : K.R;
      if (s(9.4, 4, 1.9)) return x < 9.4 ? K.O : K.R;
      return 0;
    }),
    fountain: shape(36, 48, (x, y) => {
      const ax = Math.abs(x - 18);
      if (y > 36) return ax < 5 + (y - 36) * 1.05 ? (ax < 2.4 - (y - 36) * 0.05 || (Math.floor(x + y * 0.6) % 9 === 0 && y > 39) ? K.F : x < 16 ? K.X : K.Q) : 0;
      const plume = 2.2 + 1.2 * Math.sin(y * 0.7) + Math.max(0, 14 - y) * 0.45;
      if (y > 3 && ax < plume) return ax < plume * 0.35 ? K.H : ax < plume * 0.7 ? K.G : K.F;
      // Two sprays falling to the sides.
      for (const r of [8, 14]) { const top = r === 8 ? 5 : 11, yy = top + sq(ax - r * 0.55) * (r === 8 ? 0.62 : 0.34); if (ax > 2 && ax < r + 1 && Math.abs(y - yy) < 1.7) return Math.abs(y - yy) < 0.7 ? K.G : K.F; }
      if (hash(Math.floor(x / 2), Math.floor(y / 2)) % 23 === 0 && ax < 15) return K.O;
      return 0;
    }),
    idol: shape(30, 40, (x, y) => {
      const ax = Math.abs(x - 15);   // a beaver's head cut in the black stone, its eyes alight
      if (Math.hypot(ax - 9, y - 6) < 4.4) return Math.hypot(ax - 9, y - 6) < 2 ? K.F : K.X;
      if (!((ell(x, y, 15, 17, 13, 14)) || (y > 17 && y < 39 && ax < 12.5 + (y > 34 ? 1.5 : 0)))) return 0;
      if (ax > 4 && ax < 8.6 && y > 13 && y < 17.5) return y < 14.2 ? K.G : K.F;
      if (ell(x, y, 15, 20.5, 2.8, 1.7)) return K.I;
      if (ax < 3.4 && y > 24 && y < 31) return ax < 0.5 ? K.I : K.T;
      if (ax < 9 && y > 22.8 && y < 24.2) return K.I;
      if (y > 33.6 && y < 35) return K.F;
      return x < 9 || y < 7 ? K.X : (Math.floor(x * 0.5) + Math.floor(y * 0.33)) % 7 === 0 ? K.X : K.Q;
    }),
    // ---- the sea: a kelp, a branching coral, a buoyed board, a shell; a wreck and a jellyfish.
    kelp: shape(16, 30, (x, y) => {
      for (const [cx, top, ph, c] of [[5, 7, 0, K.N], [11, 11, 2, K.D], [8, 1, 4, K.L]]) {
        const w = cx + 1.8 * Math.sin(y * 0.45 + ph);
        if (y > top && Math.abs(x - w) < 0.9) return c;
        const leaf = Math.floor(y / 4), side = leaf % 2 ? 1 : -1, ly = y - leaf * 4;
        if (y > top + 1 && (x - w) * side > 0 && (x - w) * side < 3.6 - ly * 0.7 && ly > 0.5) return c;
      }
      return 0;
    }),
    coral: shape(20, 16, (x, y) => {
      const b = [[10, 16, 10, 6], [10, 12, 4, 7], [4, 7, 3, 2], [10, 10, 16, 6], [16, 6, 17, 1.5], [10, 7, 7, 2], [10, 7, 13, 2]];
      for (const [x0, y0, x1, y1] of b) {
        const l = sq(x1 - x0) + sq(y1 - y0), t = Math.max(0, Math.min(1, ((x - x0) * (x1 - x0) + (y - y0) * (y1 - y0)) / l));
        const d = Math.hypot(x - x0 - t * (x1 - x0), y - y0 - t * (y1 - y0));
        if (d < 1.5) return d < 0.7 && y < 9 ? K.E : y < 4 ? K.E : K.Z;
      }
      return 0;
    }),
    seasign: shape(20, 19, (x, y) => {
      if (y > 13) return (x > 4 && x < 6) || (x > 14 && x < 16) ? K.B : 0;
      if (!box(x, y, 1, 1, 19, 13.5)) return 0;
      if (Math.floor(y) === 5 || Math.floor(y) === 9) return K.B;
      const ax = x - 9;
      if (ell(x, y, 9, 7, 4.6, 3)) return ax < -2 && Math.abs(y - 6.4) < 0.7 && ax > -3.2 ? K.I : K.C;
      if (x > 12.5 && x < 16.5 && Math.abs(y - 7) < (x - 12.5) * 0.9) return K.C;
      return K.T;
    }),
    shell: shape(12, 11, (x, y) => {
      if (y > 9) return y < 10.5 && x > 4 && x < 8 ? K.Z : 0;
      if (!(Math.hypot(x - 6, (y - 9.5) * 0.8) < 5.4)) return 0;
      return Math.floor((Math.atan2(9.8 - y, x - 6) / Math.PI) * 9) % 2 ? K.E : K.W;
    }),
    wreck: shape(56, 44, (x, y) => {
      const X = x + (y - 30) * 0.18, Y = y + (x - 28) * 0.12;   // heeled over
      if (box(X, Y, 19, 4, 21, 28)) return K.B;
      if (box(X, Y, 36, 10, 38, 28)) return K.B;
      if (box(X, Y, 11, 9, 29, 10.4) || box(X, Y, 30, 14, 44, 15.4)) return K.S;
      if (box(X, Y, 12, 10.4, 28, 20) && (X < 17 || X > 22 || Y < 14)) return hash(Math.floor(x / 3), Math.floor(y / 3)) % 7 === 0 ? 0 : Y > 17 && Math.floor(X) % 3 === 0 ? 0 : K.M;
      const deck = 27 + (X < 10 ? -(10 - X) * 0.7 : X > 46 ? -(X - 46) * 1 : 0);
      if (Y > deck && Y < 42 && X > 3 + (Y - 27) * 0.5 && X < 54 - (Y - 27) * 0.6) {
        if (Y < deck + 1.6) return K.T;
        for (const cx of [15, 25, 35]) if (Math.hypot(X - cx, Y - 33) < 2) return K.I;
        if (Math.hypot(X - 44, Y - 35) < 3.4) return K.I;
        return Math.floor(Y) % 4 === 0 ? K.I : Math.floor(Y) % 4 === 1 ? K.S : K.B;
      }
      return 0;
    }),
    jelly: shape(24, 34, (x, y) => {
      const ax = Math.abs(x - 12);
      if (y < 13 && ell(x, y, 12, 12.5, 11, 11.5)) return ell(x, y, 8, 6, 2.6, 2) ? K.W : y > 10.8 ? (Math.floor(x / 2) % 2 ? K.E : K.P) : ax > 7.5 ? K.V : ell(x, y, 12, 10, 5, 5) ? K.E : K.P;
      for (const [cx, len, ph] of [[4, 27, 0], [8.5, 33, 1.5], [12, 30, 3], [15.5, 33, 4.4], [20, 26, 5.6]])
        if (y >= 12 && y < len && Math.abs(x - cx - 1.5 * Math.sin(y * 0.5 + ph)) < (cx > 8 && cx < 16 ? 1.1 : 0.7)) return cx === 12 ? K.E : K.P;
      return 0;
    }),
  };
}
