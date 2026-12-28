/* A9: validation exemption for a name the statement's own declaration
 * touches, plus the overflow-driven conservative answers. */
void f(void)
{
    {
        int zz;
        zz = 5;
        zz = zz + 1;
    }
    {
        int a, b, c, d, e, g, h, i2, j, k, l, m, n2, o, p2, q, r, s, t2;
        int u, v, w, y2, z2, aa, bb, cc, dd, ee, ff, gg, hh, ii, jj, kk;
        int ll, mm, nn, oo, pp, qq, rr, ss, tt, uu, vv, ww, xx2, yy2, zz2;
        int a3, b3, c3, d3, e3, f3, g3, h3, i3, j3, k3, l3, m3, n3, o3, p3;
        a = b = 0;
        zz2 = 1;
    }
}