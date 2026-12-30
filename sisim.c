/*
 * sisim.c - time-domain signal-integrity simulator (single C11 file)
 *
 * METHOD
 * A 100 mm coupled differential pair (lines P and N) is modelled as a
 * K-conductor lumped RLGC ladder with NSEG = 200 series segments.
 * Each segment has a KxK inductance matrix (self + mutual). Each node has
 * a KxK capacitance matrix (self-to-ground + line-to-line coupling) and a
 * shunt conductance. The ladder is advanced with a staggered (leapfrog)
 * explicit scheme: branch currents sit at half steps, node voltages at
 * full steps.
 * Driver: Thevenin source per line at node 0 (P: +0.4 V x level, 45 ohm;
 * N: -0.4 V x level, 45 ohm). The level is a PRBS-7 NRZ stream
 * (x^7 + x^6 + 1) at 480 Mb/s with 500 ps raised-cosine edges.
 * Far end: 91 ohm differential resistor between P and N.
 * Eye: the far-end differential voltage is folded modulo the UI on a
 * 10 ps phase grid. Per phase bin, eye = min(ones) - max(zeros). Eye
 * height is the best bin in the central 40-60% window. Eye width is the
 * contiguous open span around that bin.
 * NEXT mode: a third single-ended victim line, coupled to P, is held
 * quiet and terminated with 50 ohm to ground at both ends. NEXT is the
 * peak near-end victim voltage relative to the 0.4 V aggressor amplitude,
 * in dB.
 *
 * SIMPLIFICATIONS
 * - R and G are effective constant values at the band of interest.
 * There is no frequency-dependent skin effect or dielectric dispersion.
 * - The driver is an ideal Thevenin source with fixed series resistance.
 * - Losses come only from the effective R and G values.
 *
 * PER-UNIT-LENGTH PARAMETERS (microstrip pair on FR-4, er_eff ~ 2.6)
 * L_SELF 306.7 nH/m, L_MUT 60.3 nH/m, C_GND 95 pF/m, C_MUT 12 pF/m
 * -> Zodd ~ 45.5 ohm, Zdiff ~ 91 ohm
 * LV_MUT 15 nH/m, CV_MUT 6 pF/m (victim coupling)
 * R_EFF 6.0 ohm/m, G_EFF 0.015 S/m (omega*C*tan(delta), tan(delta) ~ 0.02)
 *
 * NOTE (integration fix, applied when this code was compiled and run):
 * the original draft never accumulated the NEXT peak (it stored 0.0);
 * the three lines marked FIX below wire the running peak through.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#define LEN_M 0.100
#define NSEG 200
#define DZ (LEN_M / NSEG)
#define L_SELF 306.7e-9
#define L_MUT 60.3e-9
#define C_GND 95e-12
#define C_MUT 12e-12
#define LV_MUT 15e-9
#define CV_MUT 6e-12
#define R_EFF 6.0
#define G_EFF 0.015
#define R_SRC 45.0
#define R_VICT 50.0
#define R_DIFF_TERM 91.0
#define V_SIDE 0.4
#define T_EDGE 500e-12
#define BITRATE 480e6
#define UI (1.0 / BITRATE)
#define DT 1e-12
#define NBITS 300
#define SETTLE_BITS 60
#define BIN_W 10e-12
#define NBINS 256
#define PI_D 3.14159265358979323846

typedef struct {
    int K;
    double Linv[3][3];
    double Cmid[3][3];
    double Cend[3][3];
    double Rseg;
    double Gseg;
} Ladder;

typedef struct {
    double eyeH;
    double eyeW;
    double nextPeak;
} Result;

static double g_next_peak; /* FIX: running NEXT peak */

static int inv_n(int n, const double a[3][3], double o[3][3])
{
    double m[3][6];
    int i, j, k, p;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            o[i][j] = 0.0;
    for (i = 0; i < n; i++)
        for (j = 0; j < 2 * n; j++)
            m[i][j] = (j < n) ? a[i][j] : ((j - n == i) ? 1.0 : 0.0);
    for (k = 0; k < n; k++) {
        p = k;
        for (i = k + 1; i < n; i++)
            if (fabs(m[i][k]) > fabs(m[p][k]))
                p = i;
        if (fabs(m[p][k]) < 1e-300)
            return -1;
        if (p != k)
            for (j = 0; j < 2 * n; j++) {
                double t = m[k][j];
                m[k][j] = m[p][j];
                m[p][j] = t;
            }
        {
            double d = m[k][k];
            for (j = 0; j < 2 * n; j++)
                m[k][j] /= d;
        }
        for (i = 0; i < n; i++)
            if (i != k) {
                double f = m[i][k];
                for (j = 0; j < 2 * n; j++)
                    m[i][j] -= f * m[k][j];
            }
    }
    for (i = 0; i < n; i++)
        for (j = 0; j < n; j++)
            o[i][j] = m[i][n + j];
    return 0;
}

static void build(Ladder *ld, int K, double R, double G)
{
    double Lm[3][3] = {{0}};
    double Cm[3][3] = {{0}};
    double Ls[3][3] = {{0}};
    double Cs[3][3] = {{0}};
    double Ch[3][3] = {{0}};
    int i, j;
    ld->K = K;
    Lm[0][0] = L_SELF;
    Lm[1][1] = L_SELF;
    Lm[0][1] = Lm[1][0] = L_MUT;
    Cm[0][0] = C_GND + C_MUT + (K == 3 ? CV_MUT : 0.0);
    Cm[1][1] = C_GND + C_MUT;
    Cm[0][1] = Cm[1][0] = -C_MUT;
    if (K == 3) {
        Lm[2][2] = L_SELF;
        Lm[0][2] = Lm[2][0] = LV_MUT;
        Cm[2][2] = C_GND + CV_MUT;
        Cm[0][2] = Cm[2][0] = -CV_MUT;
    }
    for (i = 0; i < K; i++)
        for (j = 0; j < K; j++) {
            Ls[i][j] = Lm[i][j] * DZ;
            Cs[i][j] = Cm[i][j] * DZ;
            Ch[i][j] = Cm[i][j] * DZ * 0.5;
        }
    inv_n(K, Ls, ld->Linv);
    inv_n(K, Cs, ld->Cmid);
    inv_n(K, Ch, ld->Cend);
    ld->Rseg = R * DZ;
    ld->Gseg = G * DZ;
}

static double level_at(const int *bits, double t)
{
    long k = (long)floor(t / UI);
    int cur, prev;
    double tau, s;
    if (k < 0)
        k = 0;
    if (k > NBITS)
        k = NBITS;
    cur = bits[k];
    prev = (k > 0) ? bits[k - 1] : cur;
    tau = t - (double)k * UI;
    if (tau < T_EDGE) {
        s = 0.5 - 0.5 * cos(PI_D * tau / T_EDGE);
        return prev + (cur - prev) * s;
    }
    return (double)cur;
}

static Result simulate(int K, double R, double G)
{
    static double I[3][NSEG];
    static double V[3][NSEG + 1];
    static double hpos[NBINS], hneg[NBINS], eh[NBINS];
    static int bits[NBITS + 1];
    Ladder ld;
    Result res;
    unsigned s = 0x7Fu;
    long n, nsteps;
    double td;
    int b, i, j, seg, nn;
    memset(I, 0, sizeof I);
    memset(V, 0, sizeof V);
    g_next_peak = 0.0; /* FIX: reset */
    for (b = 0; b < NBINS; b++) {
        hpos[b] = 1e9;
        hneg[b] = -1e9;
    }
    for (b = 0; b <= NBITS; b++) {
        unsigned nb = ((s >> 6) ^ (s >> 5)) & 1u;
        s = ((s << 1) | nb) & 0x7Fu;
        bits[b] = nb ? 1 : -1;
    }
    build(&ld, K, R, G);
    td = LEN_M * sqrt((L_SELF - L_MUT) * (C_GND + 2.0 * C_MUT));
    nsteps = (long)((NBITS * UI + td + 1e-9) / DT);
    for (n = 0; n < nsteps; n++) {
        double t = (double)n * DT;
        double lev = level_at(bits, t);
        double vs[3] = {V_SIDE * lev, -V_SIDE * lev, 0.0};
        double rs[3] = {R_SRC, R_SRC, R_VICT};
        double load[3] = {0.0, 0.0, 0.0};
        double ip;
        for (seg = 0; seg < NSEG; seg++) {
            double rhs[3], dI[3];
            for (i = 0; i < K; i++)
                rhs[i] = (V[i][seg] - V[i][seg + 1]) - ld.Rseg * I[i][seg];
            for (i = 0; i < K; i++) {
                double d = 0.0;
                for (j = 0; j < K; j++)
                    d += ld.Linv[i][j] * rhs[j];
                dI[i] = d;
            }
            for (i = 0; i < K; i++)
                I[i][seg] += DT * dI[i];
        }
        if (K >= 2) {
            ip = (V[0][NSEG] - V[1][NSEG]) / R_DIFF_TERM;
            load[0] = ip;
            load[1] = -ip;
        }
        if (K == 3)
            load[2] = V[2][NSEG] / R_VICT;
        for (nn = 0; nn <= NSEG; nn++) {
            double inj[3], dv[3];
            int end = (nn == 0 || nn == NSEG);
            double g = end ? 0.5 * ld.Gseg : ld.Gseg;
            double (*Ci)[3] = end ? ld.Cend : ld.Cmid;
            for (i = 0; i < K; i++) {
                double Iin = (nn == 0) ? (vs[i] - V[i][0]) / rs[i]
                                       : I[i][nn - 1];
                double Iout = (nn == NSEG) ? load[i] : I[i][nn];
                inj[i] = Iin - Iout - g * V[i][nn];
            }
            for (i = 0; i < K; i++) {
                double sum = 0.0;
                for (j = 0; j < K; j++)
                    sum += Ci[i][j] * inj[j];
                dv[i] = DT * sum;
            }
            for (i = 0; i < K; i++)
                V[i][nn] += dv[i];
        }
        if (K == 3) {
            double a = fabs(V[2][0]);
            if (a > g_next_peak) g_next_peak = a; /* FIX: accumulate peak */
        }
        {
            double u = t - td;
            if (u >= 0.0) {
                long kk = (long)floor(u / UI);
                if (kk >= SETTLE_BITS && kk < NBITS - 1) {
                    double ph = u - (double)kk * UI;
                    int bin = (int)(ph / BIN_W);
                    double vd = V[0][NSEG] - V[1][NSEG];
                    if (bin >= NBINS)
                        bin = NBINS - 1;
                    if (bits[kk] > 0) {
                        if (vd < hpos[bin])
                            hpos[bin] = vd;
                    } else {
                        if (vd > hneg[bin])
                            hneg[bin] = vd;
                    }
                }
            }
        }
    }
    res.nextPeak = g_next_peak; /* FIX: report the accumulated peak */
    for (b = 0; b < NBINS; b++)
        eh[b] = (hpos[b] < 1e8 && hneg[b] > -1e8) ? hpos[b] - hneg[b] : 0.0;
    {
        int lo = (int)(0.4 * UI / BIN_W);
        int hi = (int)(0.6 * UI / BIN_W);
        int best, left, right;
        if (hi >= NBINS)
            hi = NBINS - 1;
        best = lo;
        for (b = lo; b <= hi; b++)
            if (eh[b] > eh[best])
                best = b;
        res.eyeH = eh[best];
        if (eh[best] > 0.0) {
            left = best;
            while (left > 0 && eh[left - 1] > 0.0)
                left--;
            right = best;
            while (right < NBINS - 1 && eh[right + 1] > 0.0)
                right++;
            res.eyeW = (double)(right - left + 1) * BIN_W;
        } else {
            res.eyeW = 0.0;
        }
    }
    return res;
}

int main(int argc, char **argv)
{
    int next = 0, lossless = 0, a;
    double R, G;
    Result r;
    for (a = 1; a < argc; a++) {
        if (strcmp(argv[a], "next") == 0)
            next = 1;
        else if (strcmp(argv[a], "lossless") == 0)
            lossless = 1;
        else {
            fprintf(stderr, "usage: %s [next] [lossless]\n", argv[0]);
            return 1;
        }
    }
    R = lossless ? 0.0 : R_EFF;
    G = lossless ? 0.0 : G_EFF;
    if (next) {
        r = simulate(3, R, G);
        printf("NEXT_DB=%.2f\n",
               20.0 * log10((r.nextPeak > 1e-15 ? r.nextPeak : 1e-15) / V_SIDE));
    } else {
        r = simulate(2, R, G);
        printf("EYE_HEIGHT_MV=%.1f\n", r.eyeH * 1000.0);
        printf("EYE_WIDTH_NS=%.3f\n", r.eyeW * 1e9);
    }
    return 0;
}
