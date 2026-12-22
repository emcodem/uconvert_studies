# Anti-ringing clamps for the downscale study.
# ARClamp(src, rs, W, H, ...) runs the resize call rs on src, then limits every output pixel
# to the range [min, max] of a window:
#   mode "src":   the source pixels the output pixel covers, widened by ex / ey source pixels
#   mode "gauss": a 3x3 window of a Gauss p=100 resize (the classic non-ringing resize trick
#                 from the Dither package / ResizeX: main.Repair(gauss resize, 1))
# Only whole scale factors 1 and 2 per axis are handled; otherwise rs is returned unclamped.

function _ARwin(string op, int x0, int x1, int y0, int y1)
{
    s = ""
    n = 0
    for (dy = y0, y1) {
        for (dx = x0, x1) {
            s = s + " x[" + String(dx) + "," + String(dy) + "]" + (n > 0 ? " " + op : "")
            n = n + 1
        }
    }
    return s
}

function _ARspan(int f, bool tl, int e)
{
    # first / last source offset relative to the source pixel picked for an output pixel
    # (column 0 of each pair when f == 2)
    a = (f == 2) ? (tl ? -1 - e : -e) : -1 - e
    b = (f == 2) ? 1 + e : 1 + e
    return String(a) + " " + String(b)
}

function _ARpick(clip c, int fx, int fy)
{
    c = (fx == 2) ? c.SeparateColumns(2).SelectEvery(2, 0) : c
    c = (fy == 2) ? c.SeparateRows(2).SelectEvery(2, 0) : c
    return c
}

function _ARsplit(clip c, bool split)
{
    return split ? c.AssumeTFF().SeparateFields().SelectEvery(4, 0, 3).Weave() : c
}

function ARClamp(clip src, string rs, int W, int H, bool "tl", int "ex", int "ey", bool "split", string "mode")
{
    tl = Default(tl, false)
    ex = Default(ex, 0)
    ey = Default(ey, 0)
    split = Default(split, false)
    mode = Default(mode, "src")
    main = Eval("src." + rs)
    fx = (W * 2 == src.Width()) ? 2 : (W == src.Width()) ? 1 : 0
    fy = (H * 2 == src.Height()) ? 2 : (H == src.Height()) ? 1 : 0
    if (fx == 0 || fy == 0) { return main }
    if (mode == "gauss") {
        soft = src.fmtc_resample(w=W, h=H, kernel="gauss", a1=100).ConvertBits(src.BitsPerComponent())
        soft = _ARsplit(soft, split)
        hiE = _ARwin("max", -1, 1, -1, 1)
        loE = _ARwin("min", -1, 1, -1, 1)
        return Expr(main, soft, "x" + ReplaceStr(hiE, "x[", "y[") + " min" + ReplaceStr(loE, "x[", "y[") + " max")
    }
    sx = _ARspan(fx, tl, ex)
    sy = _ARspan(fy, tl, ey)
    x0 = Value(LeftStr(sx, FindStr(sx, " ") - 1))
    x1 = Value(MidStr(sx, FindStr(sx, " ") + 1))
    y0 = Value(LeftStr(sy, FindStr(sy, " ") - 1))
    y1 = Value(MidStr(sy, FindStr(sy, " ") + 1))
    hi = _ARsplit(_ARpick(Expr(src, _ARwin("max", Int(x0), Int(x1), Int(y0), Int(y1))), fx, fy), split)
    lo = _ARsplit(_ARpick(Expr(src, _ARwin("min", Int(x0), Int(x1), Int(y0), Int(y1))), fx, fy), split)
    return Expr(main, hi, lo, "x y min z max")
}
