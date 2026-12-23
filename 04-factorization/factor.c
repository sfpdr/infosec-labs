/*
 * factor.c -- лабораторная работа №3, факторизация целых чисел
 *
 *   rho  -- ро-метод Полларда (Флойд), f(x) = x^2 + 1 mod n
 *   pm1  -- (p-1)-метод Полларда
 *   qs   -- метод квадратичного решета, f(x) = (x + m)^2 - n
 *   cf   -- метод непрерывных дробей (Моррисон-Бриллхарт)
 *
 * сборка:  gcc -O2 factor.c -o factor -lgmp -lm
 * запуск:  ./factor rho n [x0]  [limit]
 *          ./factor pm1 n [B0]  [limit]
 *          ./factor qs  n [B]   [limit]
 *          ./factor cf  n [B]   [limit]
 *   limit -- ограничение времени работы, с (0 -- без ограничения).
 *   Ctrl+C останавливает метод: печатаются данные на момент остановки
 *   и расчётное время до завершения.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <signal.h>
#include <time.h>
#include <gmp.h>

typedef unsigned long long u64;

/* ---------------- общее ---------------- */

static volatile sig_atomic_t stop;
static double lim;
static clock_t t0;

static void onint(int s)
{
	(void)s;
	stop = 1;
}

static double elapsed(void)
{
	return (double)(clock() - t0) / CLOCKS_PER_SEC;
}

static int timeout(void)
{
	return stop || (lim > 0 && elapsed() > lim);
}

static double lnz(const mpz_t n)		/* ln n для больших n */
{
	long e;
	double d = mpz_get_d_2exp(&e, n);

	return log(d) + e * log(2.0);
}

static void remain(double done, double need, double sec)
{
	double rate = done / sec, r;

	if (sec <= 0 || done <= 0 || need <= done)
		return;
	r = (need - done) / rate;
	printf("remaining ~ %.3e s = %.3e h = %.3e years\n",
	       r, r / 3600, r / 3600 / 24 / 365);
}

/* простые до B (решето Эратосфена) */
static unsigned long *primes(unsigned long B, unsigned long *cnt)
{
	char *c = calloc(B + 1, 1);
	unsigned long *p = malloc(sizeof *p * (B / 2 + 2));
	unsigned long i, j, k = 0;

	for (i = 2; i * i <= B; i++)
		if (!c[i])
			for (j = i * i; j <= B; j += i)
				c[j] = 1;
	for (i = 2; i <= B; i++)
		if (!c[i])
			p[k++] = i;
	free(c);
	*cnt = k;
	return p;
}

static u64 powm(u64 b, u64 e, u64 m)		/* m < 2^32 */
{
	u64 r = 1;

	for (b %= m; e; e >>= 1, b = b * b % m)
		if (e & 1)
			r = r * b % m;
	return r;
}

static u64 sqrtm(u64 a, u64 p)			/* Тонелли-Шенкс */
{
	u64 q = p - 1, s = 0, z = 2, c, r, t, m, i, b, j;

	if (p == 2)
		return a & 1;
	if (p % 4 == 3)
		return powm(a, (p + 1) / 4, p);
	while (q % 2 == 0) {
		q /= 2;
		s++;
	}
	while (powm(z, (p - 1) / 2, p) != p - 1)
		z++;
	c = powm(z, q, p);
	r = powm(a, (q + 1) / 2, p);
	t = powm(a, q, p);
	m = s;
	while (t != 1) {
		for (i = 0, b = t; b != 1; i++)
			b = b * b % p;
		b = c;
		for (j = 0; j + i + 1 < m; j++)
			b = b * b % p;
		r = r * b % p;
		c = b * b % p;
		t = t * c % p;
		m = i;
	}
	return r;
}

/* ---------------- 1. ро-метод Полларда ---------------- */

#define K 5

struct row {
	unsigned long i;
	mpz_t a, b, d;
};

static void rsave(struct row *r, unsigned long i,
		  const mpz_t a, const mpz_t b, const mpz_t d)
{
	r->i = i;
	mpz_set(r->a, a);
	mpz_set(r->b, b);
	mpz_set(r->d, d);
}

static void f(mpz_t x, const mpz_t n)
{
	mpz_mul(x, x, x);
	mpz_add_ui(x, x, 1);
	mpz_mod(x, x, n);
}

/* 1 -- делитель, 0 -- НОД = n, -1 -- остановлено */
static int rho1(mpz_t d, const mpz_t n, unsigned long x0,
		struct row *fst, struct row *lst, unsigned long *it)
{
	mpz_t a, b, t;
	unsigned long i = 0;
	int res = -1;

	mpz_inits(a, b, t, NULL);
	mpz_set_ui(a, x0);
	mpz_set_ui(b, x0);
	for (;;) {
		i++;
		f(a, n);			/* a = f(a)    */
		f(b, n);
		f(b, n);			/* b = f(f(b)) */
		mpz_sub(t, a, b);
		mpz_gcd(d, t, n);
		if (i <= K)
			rsave(&fst[i - 1], i, a, b, d);
		rsave(&lst[i % K], i, a, b, d);
		if (mpz_cmp_ui(d, 1) != 0) {
			res = mpz_cmp(d, n) != 0;
			break;
		}
		if ((i & 0xffff) == 0 && timeout())
			break;
	}
	*it = i;
	mpz_clears(a, b, t, NULL);
	return res;
}

static int rho(mpz_t d, const mpz_t n, unsigned long x0)
{
	struct row fst[K], lst[K];
	unsigned long it, k, from, total = 0;
	double sec;
	int r;
	mpz_t q;

	for (k = 0; k < K; k++) {
		mpz_inits(fst[k].a, fst[k].b, fst[k].d, NULL);
		mpz_inits(lst[k].a, lst[k].b, lst[k].d, NULL);
	}
	printf("map f(x) = x^2 + 1 mod n\n");
	for (;;) {
		printf("\nx0 = %lu\n", x0);
		r = rho1(d, n, x0, fst, lst, &it);
		total += it;
		printf("         i | a | b | gcd(a-b, n)\n");
		for (k = 0; k < K && k < it; k++)
			gmp_printf("%10lu | %Zd | %Zd | %Zd\n", fst[k].i,
				   fst[k].a, fst[k].b, fst[k].d);
		printf("       ...\n");
		for (from = it > K ? it - K + 1 : 1; from <= it; from++)
			gmp_printf("%10lu | %Zd | %Zd | %Zd\n", lst[from % K].i,
				   lst[from % K].a, lst[from % K].b,
				   lst[from % K].d);
		printf("iterations: %lu\n", it);
		if (r != 0)
			break;
		printf("gcd = n -> change x0\n");
		x0++;
	}
	sec = elapsed();
	printf("total iterations: %lu, time: %.3f s (%.0f it/s)\n",
	       total, sec, total / sec);
	if (r < 0) {
		/* ~sqrt(p) итераций, p <= sqrt(n) => не более n^(1/4) */
		mpz_init(q);
		mpz_root(q, n, 4);
		printf("expected iterations <= n^(1/4) = %.3e\n", mpz_get_d(q));
		remain(total, mpz_get_d(q), sec);
		mpz_clear(q);
	}
	return r > 0;
}

/* ---------------- 2. (p-1)-метод Полларда ---------------- */

#define SEG 1000000UL

/* простые из (lo, hi], hi - lo <= SEG; bp -- простые до sqrt(hi) */
static unsigned long segment(unsigned long lo, unsigned long hi,
			     const unsigned long *bp, unsigned long nbp,
			     unsigned long *out)
{
	static char c[SEG];
	unsigned long i, j, p, k = 0, len = hi - lo;

	memset(c, 0, len);
	for (i = 0; i < nbp && bp[i] * bp[i] <= hi; i++) {
		p = bp[i];
		j = (lo / p + 1) * p;
		if (j < p * p)
			j = p * p;
		for (; j <= hi; j += p)
			c[j - lo - 1] = 1;
	}
	for (i = 0; i < len; i++)
		if (!c[i] && lo + 1 + i >= 2)
			out[k++] = lo + 1 + i;
	return k;
}

struct grp {				/* группа простых с одним l */
	unsigned long q1, q2, cnt;
	int l;
};

static struct grp G[1024];
static int ng;

/*
 * возводит a в степени q^l для простых q из (lo, hi];
 * fine != 0 -- НОД после каждого простого (поиск минимальной базы)
 * возвращает 0, если остановлено; *qlast -- последнее простое
 */
static int powstep(mpz_t a, mpz_t d, const mpz_t n, double ln,
		 unsigned long lo, unsigned long hi, int fine,
		 unsigned long *np, unsigned long *qlast)
{
	static unsigned long buf[SEG];
	unsigned long *bp, nbp, s, m, i, q;
	mpz_t e, t;
	int l;

	bp = primes((unsigned long)sqrt((double)hi) + 2, &nbp);
	mpz_inits(e, t, NULL);
	for (s = lo; s < hi; s += SEG) {
		m = segment(s, s + SEG < hi ? s + SEG : hi, bp, nbp, buf);
		for (i = 0; i < m; i++) {
			q = buf[i];
			l = (int)floor(ln / log((double)q));
			if (l < 1)
				l = 1;
			if (!fine) {
				if (ng > 0 && G[ng - 1].l == l) {
					G[ng - 1].q2 = q;
					G[ng - 1].cnt++;
				} else if (ng < 1024) {
					G[ng].q1 = G[ng].q2 = q;
					G[ng].cnt = 1;
					G[ng++].l = l;
				}
			}
			mpz_ui_pow_ui(e, q, l);
			mpz_powm(a, a, e, n);
			(*np)++;
			*qlast = q;
			if (fine) {
				mpz_sub_ui(t, a, 1);
				mpz_gcd(d, t, n);
				if (mpz_cmp_ui(d, 1) != 0)
					goto out;
			}
			if ((*np & 1023) == 0 && timeout()) {
				free(bp);
				mpz_clears(e, t, NULL);
				return 0;
			}
		}
	}
out:
	free(bp);
	mpz_clears(e, t, NULL);
	return 1;
}

static int pm1(mpz_t d, const mpz_t n, unsigned long B0)
{
	static const unsigned long base[] = { 2, 3, 5, 7, 11, 13 };
	unsigned long B = B0, prev = 1, np = 0, qlast = 0, run = 0;
	double ln = lnz(n), sec;
	int ai = 0, i, ok = 0;
	mpz_t a, t;

	mpz_inits(a, t, NULL);
	printf("exponents: l_i = floor(ln n / ln q_i), ln n = %.4f\n", ln);
	printf("initial base: primes q <= B0 = %lu; B grows x10 while gcd = 1\n",
	       B0);
	mpz_set_ui(a, base[ai]);
	for (;;) {
		if (!powstep(a, d, n, ln, prev, B, 0, &np, &qlast)) {
			printf("STOPPED at q = %lu (B = %lu)\n", qlast, B);
			break;
		}
		run++;
		mpz_sub_ui(t, a, 1);
		mpz_gcd(d, t, n);
		gmp_printf("run %lu: B = %lu (%lu primes), a = %lu, "
			   "gcd(a^M - 1, n) = %Zd, t = %.2f s\n", run, B, np,
			   base[ai], d, elapsed());
		if (mpz_cmp_ui(d, 1) == 0) {	/* p-1 не B-гладкое */
			prev = B;
			B *= 10;
			continue;
		}
		if (mpz_cmp(d, n) != 0) {
			ok = 1;
			break;
		}
		/* d = n: меняем основание a */
		if (++ai < 3) {
			printf("gcd = n -> change a\n");
			mpz_set_ui(a, base[ai]);
			prev = 1;
			np = 0;
			ng = 0;
			continue;
		}
		/* d = n при разных a: уменьшаем базу -- ищем первое q,
		 * при котором НОД > 1 */
		printf("gcd = n for several a -> shrink base: gcd after "
		       "each q > %lu\n", B / 10);
		ai = 0;
		mpz_set_ui(a, base[0]);
		np = 0;
		ng = 0;
		powstep(a, d, n, ln, 1, B / 10, 0, &np, &qlast);
		powstep(a, d, n, ln, B / 10, B, 1, &np, &qlast);
		run++;
		gmp_printf("run %lu: base q <= %lu (%lu primes), a = 2, "
			   "gcd = %Zd\n", run, qlast, np, d);
		ok = mpz_cmp_ui(d, 1) != 0 && mpz_cmp(d, n) != 0;
		break;
	}
	printf("\nl_i by groups of primes:\n");
	for (i = 0; i < ng; i++)
		printf("  q in [%lu, %lu] (%lu primes): l = %d\n",
		       G[i].q1, G[i].q2, G[i].cnt, G[i].l);
	sec = elapsed();
	printf("runs: %lu, primes processed: %lu, time: %.3f s "
	       "(%.1f us per prime)\n", run, np, sec, 1e6 * sec / np);
	mpz_clears(a, t, NULL);
	return ok;
}

/* ---------------- линейная алгебра над GF(2) ---------------- */

struct rel {
	mpz_t s;		/* QS: x + m;  CF: P_i              */
	mpz_t q;		/* QS: f(x);   CF: P_i^2 mod n (+-) */
	long x;			/* QS: x;      CF: i                */
	int k;			/* число ненулевых показателей      */
	int *idx, *e;
};

static long fb[2000000];	/* fb[0] = -1, далее простые */
static int nfb;

static int addrel(struct rel *r, const mpz_t s, const mpz_t q, long x,
		  const int *e)
{
	int i, k = 0;

	for (i = 0; i < nfb; i++)
		k += e[i] != 0;
	mpz_init_set(r->s, s);
	mpz_init_set(r->q, q);
	r->x = x;
	r->k = k;
	r->idx = malloc(sizeof(int) * (k + 1));
	r->e = malloc(sizeof(int) * (k + 1));
	for (i = 0, k = 0; i < nfb; i++)
		if (e[i]) {
			r->idx[k] = i;
			r->e[k++] = e[i];
		}
	return 1;
}

/* разложение по базе: e[] -- показатели; 1, если q гладкое */
static int smooth(const mpz_t q, int *e, mpz_t t)
{
	int i;

	memset(e, 0, sizeof(int) * nfb);
	mpz_abs(t, q);
	if (mpz_sgn(q) < 0)
		e[0] = 1;
	for (i = 1; i < nfb && mpz_cmp_ui(t, 1) > 0; i++)
		while (mpz_divisible_ui_p(t, fb[i])) {
			mpz_divexact_ui(t, t, fb[i]);
			e[i]++;
		}
	return mpz_cmp_ui(t, 1) == 0;
}

static void showrel(const struct rel *r, const char *xs, const char *qs)
{
	int j;

	gmp_printf("  %s = %ld, s = %Zd, %s = %Zd\n", xs, r->x, r->s,
		   qs, r->q);
	printf("    v = (");
	if (nfb <= 50) {
		int i, p = 0;

		for (i = 0; i < nfb; i++) {
			int v = 0;

			if (p < r->k && r->idx[p] == i)
				v = r->e[p++];
			printf("%s%d", i ? "," : "", v);
		}
	} else
		for (j = 0; j < r->k; j++)
			printf("%se[%d]=%d", j ? ", " : "", r->idx[j], r->e[j]);
	printf(")\n");
}

static void showfact(const struct rel *r)
{
	int j;

	printf("    = ");
	for (j = 0; j < r->k; j++) {
		printf("%s%ld", j ? " * " : "", fb[r->idx[j]]);
		if (r->e[j] > 1)
			printf("^%d", r->e[j]);
	}
	printf("\n");
}

/* гауссово исключение над GF(2); s^2 = t^2 (mod n) -> d = НОД(s - t, n) */
static int combine(mpz_t d, const mpz_t n, struct rel *R, int nr)
{
	int w1 = (nfb + 63) / 64, w2 = (nr + 63) / 64, w = w1 + w2;
	u64 *M = calloc((size_t)nr * w, sizeof(u64));
	char *used = calloc(nr, 1);
	long *E = malloc(sizeof(long) * nfb);
	int i, j, c, piv, rank = 0, dep = 0, res = 0;
	mpz_t s, t, pw;

	for (i = 0; i < nr; i++) {
		u64 *row = M + (size_t)i * w;

		for (j = 0; j < R[i].k; j++)
			if (R[i].e[j] & 1)
				row[R[i].idx[j] / 64] ^= 1ULL << (R[i].idx[j] % 64);
		row[w1 + i / 64] |= 1ULL << (i % 64);
	}
	for (c = 0; c < nfb; c++) {
		for (piv = 0; piv < nr; piv++)
			if (!used[piv] && (M[(size_t)piv * w + c / 64] >> (c % 64) & 1))
				break;
		if (piv == nr)
			continue;
		used[piv] = 1;
		rank++;
		for (i = 0; i < nr; i++)
			if (i != piv && (M[(size_t)i * w + c / 64] >> (c % 64) & 1))
				for (j = 0; j < w; j++)
					M[(size_t)i * w + j] ^= M[(size_t)piv * w + j];
	}
	printf("\nGauss elimination over GF(2): matrix %d x %d, rank %d, "
	       "dependencies %d\n", nr, nfb, rank, nr - rank);
	mpz_inits(s, t, pw, NULL);
	for (i = 0; i < nr && !res; i++) {
		u64 *row = M + (size_t)i * w;
		int cnt = 0;

		if (used[i])
			continue;
		dep++;
		mpz_set_ui(s, 1);
		memset(E, 0, sizeof(long) * nfb);
		for (j = 0; j < nr; j++)
			if (row[w1 + j / 64] >> (j % 64) & 1) {
				int k;

				cnt++;
				mpz_mul(s, s, R[j].s);
				mpz_mod(s, s, n);
				for (k = 0; k < R[j].k; k++)
					E[R[j].idx[k]] += R[j].e[k];
			}
		mpz_set_ui(t, 1);
		for (j = 1; j < nfb; j++)
			if (E[j]) {
				mpz_set_ui(pw, fb[j]);
				mpz_powm_ui(pw, pw, E[j] / 2, n);
				mpz_mul(t, t, pw);
				mpz_mod(t, t, n);
			}
		mpz_sub(pw, s, t);
		mpz_gcd(d, pw, n);
		gmp_printf("dependency %d (%d relations):\n  s = %Zd\n  t = %Zd\n"
			   "  gcd(s - t, n) = %Zd\n", dep, cnt, s, t, d);
		res = mpz_cmp_ui(d, 1) != 0 && mpz_cmp(d, n) != 0;
	}
	mpz_clears(s, t, pw, NULL);
	free(M);
	free(used);
	free(E);
	return res;
}

/* база разложения: -1, 2 и нечётные p <= B с (n/p) = 1 */
static int mkfb(mpz_t d, const mpz_t n, unsigned long B)
{
	unsigned long *p, np, i, out = 0;

	p = primes(B, &np);
	fb[0] = -1;
	nfb = 1;
	for (i = 0; i < np; i++) {
		if (mpz_divisible_ui_p(n, p[i])) {
			mpz_set_ui(d, p[i]);
			free(p);
			return 1;
		}
		if (p[i] == 2 || mpz_kronecker_ui(n, p[i]) == 1)
			fb[nfb++] = p[i];
		else
			out++;
	}
	printf("factor base: B = %lu, |FB| = %d (with -1), last = %ld\n"
	       "criterion: p = 2 or (n/p) = 1; excluded %lu primes with "
	       "(n/p) = -1\n", B, nfb, fb[nfb - 1], out);
	free(p);
	return 0;
}

/* ---------------- 3. квадратичное решето ---------------- */

#define BLK 65536

/* пробное деление f(x): p | f(x) <=> x = r1 или r2 (mod p) */
static int qsmooth(long x, const mpz_t q, int *e, mpz_t t,
		   const unsigned long *r1, const unsigned long *r2)
{
	long p, xm;
	int i;

	memset(e, 0, sizeof(int) * nfb);
	mpz_abs(t, q);
	if (mpz_sgn(q) < 0)
		e[0] = 1;
	for (i = 1; i < nfb; i++) {
		p = fb[i];
		xm = x % p;
		if (xm < 0)
			xm += p;
		if ((unsigned long)xm != r1[i] && (unsigned long)xm != r2[i])
			continue;
		while (mpz_divisible_ui_p(t, p)) {
			mpz_divexact_ui(t, t, p);
			e[i]++;
		}
	}
	return mpz_cmp_ui(t, 1) == 0;
}

static int qs(mpz_t d, const mpz_t n, unsigned long B)
{
	unsigned char *S = malloc(BLK), *lg;
	unsigned long *r1, *r2, cand = 0, sieved = 0;
	long xlo, x, i, j, p, need;
	int nr = 0, side, res = 0, *e;
	struct rel *R;
	mpz_t m, t, q, rem;
	double l2m, sec;
	long blk[2] = { 0, 0 };

	mpz_inits(m, t, q, rem, NULL);
	mpz_sqrt(m, n);
	gmp_printf("m = floor(sqrt(n)) = %Zd\nf(x) = (x + m)^2 - n\n", m);
	if (mkfb(d, n, B))
		return 1;
	need = nfb + 10;
	R = malloc(sizeof *R * need);
	e = malloc(sizeof(int) * nfb);
	r1 = malloc(sizeof *r1 * nfb);
	r2 = malloc(sizeof *r2 * nfb);
	lg = malloc(nfb);
	for (i = 1; i < nfb; i++) {	/* корни f(x) = 0 mod p */
		u64 s;

		p = fb[i];
		s = sqrtm(mpz_fdiv_ui(n, p), p);
		r1[i] = (s + p - mpz_fdiv_ui(m, p)) % p;
		r2[i] = (2 * p - s - mpz_fdiv_ui(m, p)) % p;
		lg[i] = (unsigned char)(log2((double)p) + 0.5);
	}
	l2m = log2(mpz_get_d(m)) + 1;	/* log2(2m) */
	printf("need %ld relations\n", need);

	for (side = 0; nr < need && !timeout(); side ^= 1) {
		/* блоки по очереди справа и слева от 0 */
		xlo = side ? -(blk[1] + 1) * BLK : blk[0] * BLK;
		blk[side]++;
		memset(S, 0, BLK);
		for (i = 1; i < nfb; i++) {
			p = fb[i];
			j = ((long)r1[i] - xlo % p + 2 * p) % p;
			for (; j < BLK; j += p)
				S[j] += lg[i];
			if (r2[i] == r1[i])
				continue;
			j = ((long)r2[i] - xlo % p + 2 * p) % p;
			for (; j < BLK; j += p)
				S[j] += lg[i];
		}
		sieved += BLK;
		for (j = 0; j < BLK && nr < need; j++) {
			long ax;
			double thr;

			x = xlo + j;
			ax = labs(x) + 1;
			/* |f(x)| ~ 2m|x|; допуск ~ 2 log2(B) на степени и округление */
			thr = l2m + log2((double)ax) - 2 * log2((double)B);
			if (S[j] < thr)
				continue;
			cand++;
			mpz_set_si(t, x);
			mpz_add(t, t, m);
			mpz_mul(q, t, t);
			mpz_sub(q, q, n);
			if (mpz_sgn(q) == 0)
				continue;
			if (!qsmooth(x, q, e, rem, r1, r2))
				continue;
			addrel(&R[nr++], t, q, x, e);
		}
	}
	sec = elapsed();
	printf("\nsieving: x in [%ld, %ld], %lu values sieved, "
	       "%lu candidates after sieve, %d smooth\n",
	       -blk[1] * BLK, blk[0] * BLK - 1, sieved, cand, nr);
	printf("relations: %d of %ld, time %.3f s\n", nr, need, sec);
	printf("first 5 smooth f(x):\n");
	for (i = 0; i < 5 && i < nr; i++) {
		showrel(&R[i], "x", "f(x)");
		showfact(&R[i]);
	}
	if (nr < need) {
		printf("STOPPED: %d relations of %ld in %.1f s\n", nr, need, sec);
		remain(nr, need, sec);
		return 0;
	}
	res = combine(d, n, R, nr);
	printf("total time: %.3f s\n", elapsed());
	return res;
}

/* ---------------- 4. метод непрерывных дробей ---------------- */

static int cf(mpz_t d, const mpz_t n, unsigned long B)
{
	mpz_t a0, a, m, dd, P, Pm, t, q, rem;
	long i, need;
	int nr = 0, *e, res;
	struct rel *R;
	double sec;

	mpz_inits(a0, a, m, dd, P, Pm, t, q, rem, NULL);
	if (mkfb(d, n, B))
		return 1;
	need = nfb + 10;
	R = malloc(sizeof *R * need);
	e = malloc(sizeof(int) * nfb);
	printf("need %ld relations\n", need);

	/* sqrt(n) = [a0; a1, a2, ...];  P_i = a_i P_{i-1} + P_{i-2}
	 * P_i^2 - n Q_i^2 = (-1)^(i+1) d_{i+1} */
	mpz_sqrt(a0, n);
	mpz_set(a, a0);
	mpz_set_ui(m, 0);
	mpz_set_ui(dd, 1);
	mpz_set_ui(Pm, 1);
	mpz_mod(P, a0, n);
	for (i = 0; nr < need; i++) {
		mpz_mul(t, dd, a);		/* m = d a - m       */
		mpz_sub(m, t, m);
		mpz_mul(t, m, m);		/* d = (n - m^2) / d */
		mpz_sub(t, n, t);
		mpz_divexact(dd, t, dd);
		if (mpz_sgn(dd) == 0)		/* n -- квадрат */
			break;
		/* P_i^2 mod n = (-1)^(i+1) d_{i+1} */
		if (i % 2 == 0)
			mpz_neg(q, dd);
		else
			mpz_set(q, dd);
		if (smooth(q, e, rem))
			addrel(&R[nr++], P, q, i, e);
		mpz_add(t, a0, m);		/* a = (a0 + m) / d  */
		mpz_fdiv_q(a, t, dd);
		mpz_mul(t, a, P);		/* P_{i+1}           */
		mpz_add(t, t, Pm);
		mpz_mod(t, t, n);
		mpz_set(Pm, P);
		mpz_set(P, t);
		if ((i & 0xfff) == 0 && timeout())
			break;
	}
	sec = elapsed();
	printf("\nconvergents examined: %ld, smooth: %d of %ld, time %.3f s\n",
	       i, nr, need, sec);
	printf("first 5 P_i with smooth P_i^2 mod n:\n");
	for (i = 0; i < 5 && i < nr; i++) {
		showrel(&R[i], "i", "P_i^2 mod n");
		showfact(&R[i]);
	}
	if (nr < need) {
		printf("STOPPED: %d relations of %ld after %.1f s\n", nr, need, sec);
		remain(nr, need, sec);
		return 0;
	}
	res = combine(d, n, R, nr);
	printf("total time: %.3f s\n", elapsed());
	return res;
}

/* ---------------- main ---------------- */

int main(int argc, char **argv)
{
	mpz_t n, d, q;
	unsigned long par = 0;
	double ln, L;
	int ok = 0;

	if (argc < 3) {
		fprintf(stderr, "usage: %s rho|pm1|qs|cf n [param] [limit_sec]\n",
			argv[0]);
		return 1;
	}
	mpz_inits(n, d, q, NULL);
	if (mpz_set_str(n, argv[2], 10) != 0 || mpz_cmp_ui(n, 3) < 0) {
		fprintf(stderr, "bad n\n");
		return 1;
	}
	if (argc > 3)
		par = strtoul(argv[3], NULL, 10);
	lim = argc > 4 ? atof(argv[4]) : 0;
	ln = lnz(n);
	L = exp(sqrt(ln * log(ln)));	/* L_n[1/2, 1] */
	signal(SIGINT, onint);
	t0 = clock();
	gmp_printf("n = %Zd (%lu digits)\nmethod: %s\n", n,
		   (unsigned long)strlen(argv[2]), argv[1]);

	if (!strcmp(argv[1], "rho"))
		ok = rho(d, n, par ? par : 2);
	else if (!strcmp(argv[1], "pm1"))
		ok = pm1(d, n, par ? par : 100);
	else if (!strcmp(argv[1], "qs"))
		ok = qs(d, n, par ? par : (unsigned long)(0.5 * sqrt(L)) + 100);
	else if (!strcmp(argv[1], "cf"))
		ok = cf(d, n, par ? par : (unsigned long)(0.5 * sqrt(L)) + 100);
	else {
		fprintf(stderr, "unknown method %s\n", argv[1]);
		return 1;
	}

	if (ok) {
		mpz_divexact(q, n, d);
		if (mpz_cmp(d, q) > 0)
			mpz_swap(d, q);
		gmp_printf("\nRESULT: n = %Zd * %Zd\n", d, q);
	} else
		printf("\nno factor found\n");
	mpz_clears(n, d, q, NULL);
	return !ok;
}