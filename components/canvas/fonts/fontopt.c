/* fontopt.c - re-fit TrueType (quadratic) glyph outlines with as few bytes as possible.
 *
 * contour -> nodes (on-curve points, optionally the middle of every quadratic) with one-sided tangents and samples
 *         -> cheapest path over the nodes. An edge i->j is a line, one quadratic, or two quadratics that share an
 *            implied on-curve midpoint. It is allowed only if both curves stay within `tol` of each other.
 *            The cost is the real number of bytes in 'glyf' (flag + 0/1/2 bytes for dx and dy).
 *         -> implied on-curve points dropped, rounded, straight runs merged
 *         -> contour order and start points chosen for the fewest delta bytes
 * Built by build_fonts.py:  gcc -O2 -shared -fPIC fontopt.c -o fontopt.so -lm        (own work, MIT-0)
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct { double x, y; } V;
typedef struct { V a, c, b; int line; } Seg;
typedef struct { int x, y, on; } P;

static V sub(V a, V b) { V r = {a.x - b.x, a.y - b.y}; return r; }
static V mid(V a, V b) { V r = {(a.x + b.x) / 2, (a.y + b.y) / 2}; return r; }
static V mad(V a, double k, V b) { V r = {a.x + k * b.x, a.y + k * b.y}; return r; }
static double dot(V a, V b) { return a.x * b.x + a.y * b.y; }
static double crs(V a, V b) { return a.x * b.y - a.y * b.x; }
static double len(V a) { return sqrt(a.x * a.x + a.y * a.y); }
static int unit(V *a) { double n = len(*a); if (n < 1e-9) return 0; a->x /= n; a->y /= n; return 1; }
static V qat(V a, V c, V b, double t) {
    double s = 1 - t, u = s * s, v = 2 * s * t, w = t * t;
    V r = {u * a.x + v * c.x + w * b.x, u * a.y + v * c.y + w * b.y}; return r;
}
static double d2seg(V p, V a, V b) {
    V d = sub(b, a), v = sub(p, a); double L = dot(d, d), t = L > 1e-12 ? dot(v, d) / L : 0;
    if (t < 0) t = 0; else if (t > 1) t = 1;
    double ex = v.x - t * d.x, ey = v.y - t * d.y; return ex * ex + ey * ey;
}
/* largest squared distance of pts to the polyline; stops early above lim */
static double dev(const V *pts, int n, const V *pl, int m, double lim) {
    double worst = 0; int k0 = 0;
    for (int i = 0; i < n; i++) {
        double b = 1e30;
        for (int q = 0; q < m - 1; q++) { /* start near the previous hit: the points are in order */
            int k = (k0 + q) % (m - 1);
            double d = d2seg(pts[i], pl[k], pl[k + 1]);
            if (d < b) { b = d; if (b <= worst) { k0 = k; break; } }
        }
        if (b > worst) { worst = b; if (worst > lim) return worst; }
    }
    return worst;
}
static int nb(int d) { return d == 0 ? 0 : (d >= -255 && d <= 255 ? 1 : 2); }
static int ri(double v) { return (int)floor(v + 0.5); }

#define SPAN 24
#define NS 8

static int isect(V p, V u, V q, V w, V *o) { /* p + a*u == q - b*w with a, b > 0 */
    double det = crs(u, w); if (fabs(det) < 1e-4) return 0;
    V d = sub(q, p); double a = crs(d, w) / det, b = crs(u, d) / det;
    if (a <= 1e-6 || b <= 1e-6) return 0;
    *o = mad(p, a, u); return 1;
}
static void two_poly(V p, V c1, V c2, V q, V *o) {
    V m = mid(c1, c2);
    for (int i = 0; i < 6; i++) o[i] = qat(p, c1, m, i / 6.0);
    for (int i = 0; i <= 6; i++) o[6 + i] = qat(m, c2, q, i / 6.0);
}
static int two(V p, V u, V q, V w, const V *S0, int ns0, double tol2, const V *C, V *o1, V *o2) {
    double ch = len(sub(q, p)); if (ch < 1e-6) return 0;
    V S[26]; int ns = ns0; const V *full = S0; /* search on at most 25 samples, verify on all */
    if (ns0 > 25) { for (int i = 0; i < 25; i++) S[i] = S0[i * (ns0 - 1) / 24]; ns = 25; } else memcpy(S, S0, sizeof(V) * ns0);
    double La = ch, Lb = ch;
    if (C) { double a = len(sub(*C, p)), b = len(sub(*C, q)); La = a < 2 * ch ? a : 2 * ch; Lb = b < 2 * ch ? b : 2 * ch; }
    double fa = .55, fb = .55, step = .15, be = 1e30; V bp[13], pl[13];
    for (int it = 0; it < 6; it++) {
        double ca = fa, cb = fb;
        for (int i = -2; i <= 2; i++) for (int k = -2; k <= 2; k++) {
            double a = ca + i * step, b = cb + k * step;
            if (a < .02 || b < .02 || a > 1.6 || b > 1.6) continue;
            V c1 = mad(p, a * La, u), c2 = mad(q, -b * Lb, w);
            two_poly(p, c1, c2, q, pl);
            double e = dev(S, ns, pl, 13, be);
            if (e < be) { be = e; fa = a; fb = b; *o1 = c1; *o2 = c2; memcpy(bp, pl, sizeof pl); }
        }
        if (be > tol2 * 900) return -1;
        if (be > tol2 * 60 && it >= 1) return 0;
        if (be <= tol2 * .7) break;
        step /= 2;
    }
    return be <= tol2 && (ns0 <= 25 || dev(full, ns0, bp, 13, tol2) <= tol2) && dev(bp, 13, full, ns0, tol2) <= tol2;
}

/* one contour in target units (float) -> integer points; returns count, 0 if it vanishes */
static int contour(const V *in, const unsigned char *on, int n, double tol, double implied, int split, double smooth, P *out) {
    if (n < 2) return 0;
    V *fp = malloc(sizeof(V) * (2 * n + 2)); unsigned char *fo = malloc(2 * n + 2); int m = 0, k = -1;
    for (int i = 0; i < n; i++) {
        fp[m] = in[i]; fo[m++] = on[i] & 1;
        if (!(on[i] & 1) && !(on[(i + 1) % n] & 1)) { fp[m] = mid(in[i], in[(i + 1) % n]); fo[m++] = 1; }
    }
    for (int i = 0; i < m; i++) if (fo[i]) { k = i; break; }
    if (k < 0) { free(fp); free(fo); return 0; }
    Seg *sg = malloc(sizeof(Seg) * (2 * m + 2)); int ns = 0;
    double x0 = 1e30, x1 = -1e30, y0 = 1e30, y1 = -1e30;
    for (int i = 0; i < m;) {
        V a = fp[(k + i) % m], b = fp[(k + i + 1) % m]; Seg s; int st;
        if (fo[(k + i + 1) % m]) { s.a = a; s.b = b; s.c = mid(a, b); s.line = 1; st = 1; }
        else { s.a = a; s.c = b; s.b = fp[(k + i + 2) % m]; s.line = 0; st = 2;
               if (d2seg(s.c, s.a, s.b) < 1e-6) s.line = 1; }
        i += st;
        if (a.x < x0) x0 = a.x; if (a.x > x1) x1 = a.x; if (a.y < y0) y0 = a.y; if (a.y > y1) y1 = a.y;
        if (len(sub(s.b, s.a)) < 1e-6 && (s.line || len(sub(s.c, s.a)) < 1e-6)) continue;
        if (!s.line && split) { V p = mid(s.a, s.c), q = mid(s.c, s.b), r = mid(p, q); Seg t = {r, q, s.b, 0}; s.c = p; s.b = r; sg[ns++] = s; sg[ns++] = t; }
        else sg[ns++] = s;
    }
    free(fp); free(fo);
    if (ns < 2 || (x1 - x0 < tol && y1 - y0 < tol)) { free(sg); return 0; }
    V *ti = malloc(sizeof(V) * (ns + 1) * 2), *to = ti + ns + 1; double *turn = malloc(sizeof(double) * ns);
    for (int i = 0; i < ns; i++) {
        V o = sub(sg[i].line ? sg[i].b : sg[i].c, sg[i].a); if (!unit(&o)) { o = sub(sg[i].b, sg[i].a); unit(&o); }
        V e = sub(sg[i].b, sg[i].line ? sg[i].a : sg[i].c); if (!unit(&e)) { e = sub(sg[i].b, sg[i].a); unit(&e); }
        to[i] = o; ti[(i + 1) % ns] = e;
    }
    int s0 = 0;
    for (int i = 0; i < ns; i++) { turn[i] = fabs(atan2(crs(ti[i], to[i]), dot(ti[i], to[i]))); if (turn[i] > turn[s0]) s0 = i; }
    for (int i = 0; i < ns; i++) if (turn[i] > 0 && turn[i] < smooth) {
        V t = {ti[i].x + to[i].x, ti[i].y + to[i].y}; unit(&t);
        int pl = sg[(i + ns - 1) % ns].line, nl = sg[i].line;
        if (nl && !pl) t = to[i]; else if (pl && !nl) t = ti[i];
        ti[i] = to[i] = t;
    }
    Seg *s2 = malloc(sizeof(Seg) * ns); V *t2 = malloc(sizeof(V) * (ns + 1) * 2), *tI = t2, *tO = t2 + ns + 1;
    for (int i = 0; i < ns; i++) { s2[i] = sg[(i + s0) % ns]; tI[i] = ti[(i + s0) % ns]; tO[i] = to[(i + s0) % ns]; }
    tI[ns] = tI[0]; tO[ns] = tO[0]; free(sg); free(ti); free(turn);
    double *best = malloc(sizeof(double) * (ns + 1)); int *pv = malloc(sizeof(int) * (ns + 1) * 2), *kd = pv + ns + 1; V *c1 = malloc(sizeof(V) * (ns + 1) * 2), *c2 = c1 + ns + 1;
    for (int i = 0; i <= ns; i++) best[i] = 1e18; best[0] = 0;
    double tol2 = tol * tol; V S[SPAN * NS + 2], qd[13];
#define NODE(i) ((i) == ns ? s2[0].a : s2[i].a)
    for (int i = 0; i < ns; i++) {
        V p = NODE(i); int n1 = 0, bad = 0;
        for (int j = i + 1; j <= ns && j <= i + SPAN; j++) {
            const Seg *sj = &s2[j - 1];
            if (sj->line) { S[n1++] = sj->a; S[n1++] = mid(sj->a, sj->b); } else for (int q = 0; q < NS; q++) S[n1++] = qat(sj->a, sj->c, sj->b, q / (double)NS);
            V q = NODE(j); S[n1] = q; int nS = n1 + 1;
            int dx = ri(q.x) - ri(p.x), dy = ri(q.y) - ri(p.y); double cl = best[i] + 1 + nb(dx) + nb(dy);
            int closed = i == 0 && j == ns, one = j == i + 1;
            if (one && sj->line) { if (cl < best[j]) { best[j] = cl; pv[j] = i; kd[j] = 0; } continue; }
            if (!closed) { V l[2] = {p, q}; if (dev(S, nS, l, 2, tol2) <= tol2) { if (cl < best[j]) { best[j] = cl; pv[j] = i; kd[j] = 0; } continue; } }
#define QC(c) (best[i] + 2 + nb(ri((c).x) - ri(p.x)) + nb(ri((c).y) - ri(p.y)) + nb(ri(q.x) - ri((c).x)) + nb(ri(q.y) - ri((c).y)))
            if (one) { double c = QC(sj->c); if (c < best[j]) { best[j] = c; pv[j] = i; kd[j] = 1; c1[j] = sj->c; } continue; }
            if (closed) continue;
            V C; int hc = isect(p, tO[i], q, tI[j], &C);
            if (hc) {
                for (int z = 0; z <= 12; z++) qd[z] = qat(p, C, q, z / 12.0);
                if (dev(S, nS, qd, 13, tol2) <= tol2 && dev(qd, 13, S, nS, tol2) <= tol2) { double c = QC(C); if (c < best[j]) { best[j] = c; pv[j] = i; kd[j] = 1; c1[j] = C; } continue; }
            }
            if (best[i] + 7 >= best[j]) continue;
            V a, b;
            int r2 = two(p, tO[i], q, tI[j], S, nS, tol2, hc ? &C : 0, &a, &b);
            if (r2 < 0) { if (++bad >= 3) break; } else bad = 0;
            if (r2 > 0) {
                double c = best[i] + 3 + nb(ri(a.x) - ri(p.x)) + nb(ri(a.y) - ri(p.y)) + nb(ri(b.x) - ri(a.x)) + nb(ri(b.y) - ri(a.y)) + nb(ri(q.x) - ri(b.x)) + nb(ri(q.y) - ri(b.y));
                if (c < best[j]) { best[j] = c; pv[j] = i; kd[j] = 2; c1[j] = a; c2[j] = b; }
            }
        }
    }
    /* walk back: points in reverse, node i first of each primitive */
    int cnt = 0; V *ov = malloc(sizeof(V) * (3 * ns + 3)); unsigned char *oo = malloc(3 * ns + 3);
    for (int j = ns; j > 0; j = pv[j]) {
        if (kd[j] == 2) { ov[cnt] = c2[j]; oo[cnt++] = 0; }
        if (kd[j] >= 1) { ov[cnt] = c1[j]; oo[cnt++] = 0; }
        ov[cnt] = NODE(pv[j]); oo[cnt++] = 1;
    }
    free(best); free(pv); free(c1); free(s2); free(t2);
    int o = 0, onc = 0; for (int i = 0; i < cnt; i++) onc += oo[i];
    for (int i = cnt - 1; i >= 0; i--) {
        if (oo[i] && cnt > 2) {
            int a = (i + 1) % cnt, b = (i + cnt - 1) % cnt;
            if (!oo[a] && !oo[b] && onc > 1) { V h = mid(ov[a], ov[b]); if (fabs(h.x - ov[i].x) <= implied && fabs(h.y - ov[i].y) <= implied) { onc--; continue; } }
        }
        out[o].x = ri(ov[i].x); out[o].y = ri(ov[i].y); out[o++].on = oo[i];
    }
    free(ov); free(oo);
    for (int ch = 1; ch && o >= 3;) {
        ch = 0;
        for (int i = 0; i < o; i++) {
            P a = out[(i + o - 1) % o], b = out[i], c = out[(i + 1) % o]; int rm = 0;
            long cr = (long)(b.x - a.x) * (c.y - b.y) - (long)(b.y - a.y) * (c.x - b.x), dt = (long)(b.x - a.x) * (c.x - b.x) + (long)(b.y - a.y) * (c.y - b.y);
            int ab = a.x == b.x && a.y == b.y, bc = b.x == c.x && b.y == c.y;
            if (b.on && ab && a.on) rm = 1;
            else if (a.on && c.on && cr == 0 && (dt >= 0 || ab || bc)) rm = 1;
            if (rm) { memmove(out + i, out + i + 1, sizeof(P) * (o - i - 1)); o--; ch = 1; break; }
        }
    }
    long area = 0; for (int i = 0; i < o; i++) { P a = out[i], b = out[(i + 1) % o]; area += (long)a.x * b.y - (long)b.x * a.y; }
    return o >= 3 && area != 0 ? o : 0;
}

/* whole glyph. ends[] = last point index of each contour, as in 'glyf'. Returns points written; *onc = contours. */
int fontopt_glyph(const double *xy, const unsigned char *on, const int *ends, int nc, double scale, double tol, double implied,
                  int split, double smooth, int *oxy, unsigned char *oon, int *oends, int *onc) {
    int np = nc ? ends[nc - 1] + 1 : 0, s = 0, mc = 0, tot = 0;
    V *v = malloc(sizeof(V) * (np + 1)); for (int i = 0; i < np; i++) { v[i].x = xy[2 * i] * scale; v[i].y = xy[2 * i + 1] * scale; }
    P **c = malloc(sizeof(P *) * (nc + 1)); int *cn = malloc(sizeof(int) * (nc + 1));
    for (int i = 0; i < nc; i++) {
        int n = ends[i] - s + 1; P *b = malloc(sizeof(P) * (12 * n + 12));
        int k = contour(v + s, on + s, n, tol, implied, split, smooth, b); s = ends[i] + 1;
        if (k) { c[mc] = b; cn[mc++] = k; } else free(b);
    }
    free(v);
    /* order: always take the contour/start point that costs least over its own best case */
    int px = 0, py = 0, w = 0; *onc = mc;
    for (int r = 0; r < mc; r++) {
        int bk = 1 << 30, bc = -1, bs = 0;
        for (int i = 0; i < mc; i++) if (c[i]) {
            int n = cn[i], mx = 0; P *q = c[i];
            for (int j = 0; j < n; j++) { P a = q[j], b = q[(j + 1) % n]; int z = nb(b.x - a.x) + nb(b.y - a.y); if (z > mx) mx = z; }
            for (int j = 0; j < n; j++) if (q[j].on) {
                P a = q[(j + n - 1) % n], b = q[j];
                int key = mx - (nb(b.x - a.x) + nb(b.y - a.y)) + nb(b.x - px) + nb(b.y - py);
                if (key < bk) { bk = key; bc = i; bs = j; }
            }
        }
        int n = cn[bc]; for (int j = 0; j < n; j++) { P a = c[bc][(bs + j) % n]; oxy[2 * w] = a.x; oxy[2 * w + 1] = a.y; oon[w++] = a.on; px = a.x; py = a.y; }
        oends[r] = w - 1; free(c[bc]); c[bc] = 0; tot += n;
    }
    free(c); free(cn); return tot;
}

/* filled area with non-zero winding, measured on `lines` scan lines; *sum gets the signed outline area.
 * |sum| == ink only for outlines without overlaps whose holes run the other way round. */
typedef struct { double x; int d; } Cr;
static int crcmp(const void *a, const void *b) { double d = ((const Cr *)a)->x - ((const Cr *)b)->x; return d < 0 ? -1 : d > 0; }
double fontopt_ink(const double *xy, const unsigned char *on, const int *ends, int nc, int lines, double *sum) {
    int np = nc ? ends[nc - 1] + 1 : 0, s = 0, m = 0; V *l = malloc(sizeof(V) * 2 * (np * 2 + 2) * 9); double y0 = 1e30, y1 = -1e30, A = 0;
    for (int c = 0; c < nc; c++) {
        int n = ends[c] - s + 1; const double *q = xy + 2 * s; const unsigned char *o = on + s; s = ends[c] + 1; if (n < 2) continue;
#define PT(i) ((V){q[2 * ((i) % n)], q[2 * ((i) % n) + 1]})
        int k = -1; for (int i = 0; i < n; i++) if (o[i] & 1) { k = i; break; }
        V st, cur; if (k < 0) { st = mid(PT(0), PT(n - 1)); k = n - 1; } else st = PT(k); cur = st;
        for (int i = 1; i <= n; i++) {
            int a = (k + i) % n; V p = PT(a), e;
            if (o[a] & 1) { l[2 * m] = cur; l[2 * m++ + 1] = p; cur = p; continue; }
            int b = (a + 1) % n; e = i == n ? st : (o[b] & 1) ? PT(b) : mid(p, PT(b));
            V prev = cur; for (int t = 1; t <= 8; t++) { V z = qat(cur, p, e, t / 8.0); l[2 * m] = prev; l[2 * m++ + 1] = z; prev = z; } cur = e;
        }
        if (cur.x != st.x || cur.y != st.y) { l[2 * m] = cur; l[2 * m++ + 1] = st; }
    }
    for (int i = 0; i < m; i++) { V a = l[2 * i], b = l[2 * i + 1]; A += a.x * b.y - b.x * a.y; if (a.y < y0) y0 = a.y; if (a.y > y1) y1 = a.y; }
    double ink = 0, dy = (y1 - y0) / lines; Cr *x = malloc(sizeof(Cr) * (m + 1));
    if (m && dy > 0) for (int i = 0; i < lines; i++) {
        double y = y0 + (i + .5) * dy, x0 = 0; int n = 0, w = 0;
        for (int j = 0; j < m; j++) { V a = l[2 * j], b = l[2 * j + 1]; if ((a.y <= y) != (b.y <= y)) { x[n].x = a.x + (y - a.y) * (b.x - a.x) / (b.y - a.y); x[n++].d = b.y > a.y ? 1 : -1; } }
        qsort(x, n, sizeof *x, crcmp);
        for (int j = 0; j < n; j++) { if (!w) x0 = x[j].x; w += x[j].d; if (!w) ink += (x[j].x - x0) * dy; }
    }
    free(l); free(x); *sum = A / 2; return ink;
}
