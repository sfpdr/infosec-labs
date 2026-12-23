/*
 * Лабораторная 2. Тесты простоты: Ферма, Соловэя-Штрассена, Рабина-Миллера.
 * Вариант 53. Без сторонних библиотек: своя длинная арифметика.
 *
 * Сборка:  gcc -O2 -Wall -o lab2 lab2.c
 * Запуск:  ./lab2 > result.txt
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define W	5	/* 64-битных слов в числе: 320 бит, хватает для 80 цифр (266 бит) */
#define NNUM	4	/* чисел в варианте */
#define ROUNDS	20	/* сколько оснований проверяет каждый тест */
#define SHOW	5	/* сколько оснований печатать для простого числа */
#define LIMIT	1000	/* основания 2..LIMIT для статистики по числам Кармайкла */
#define K0	1000000000ULL	/* с какого k искать числа Кармайкла (n ~ 10^30) */

typedef uint64_t big[W];	/* длинное число: массив слов, младшее - первое */

static const char *nums[NNUM] = {
	"41768687569853678743",
	"7996367553616403494325352984739727518849",
	"924567210102540283764074009023451197663",
	"23611001937078725570175507673529518631850812033780532115380782881881480660700889",
};

static const int bases[ROUNDS] = {
	2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59, 61, 67, 71
};

/* ---------- длинная арифметика ---------- */

static void set(big x, uint64_t v)
{
	memset(x, 0, sizeof(big));
	x[0] = v;
}

static void copy(big d, const big s)
{
	memcpy(d, s, sizeof(big));
}

static int cmp(const big a, const big b)
{
	int i;

	for (i = W - 1; i >= 0; i--)
		if (a[i] != b[i])
			return a[i] < b[i] ? -1 : 1;
	return 0;
}

static int eq(const big a, uint64_t v)		/* a == v ? */
{
	int i;

	for (i = 1; i < W; i++)
		if (a[i])
			return 0;
	return a[0] == v;
}

static void add(big r, const big a, const big b)	/* r = a + b */
{
	uint64_t c = 0, s;
	int i;

	for (i = 0; i < W; i++) {
		s = a[i] + c;
		c = s < c;			/* перенос */
		r[i] = s + b[i];
		c += r[i] < s;
	}
}

static void sub(big r, const big a, const big b)	/* r = a - b, a >= b */
{
	uint64_t x, y, br = 0;
	int i;

	for (i = 0; i < W; i++) {
		x = a[i];
		y = b[i];
		r[i] = x - y - br;
		br = br ? x <= y : x < y;	/* заём */
	}
}

static void sub1(big r, const big a)		/* r = a - 1 */
{
	big one;

	set(one, 1);
	sub(r, a, one);
}

static void shl1(big a)				/* a = a * 2 */
{
	int i;

	for (i = W - 1; i > 0; i--)
		a[i] = a[i] << 1 | a[i - 1] >> 63;
	a[0] <<= 1;
}

static void shr1(big a)				/* a = a / 2 */
{
	int i;

	for (i = 0; i < W - 1; i++)
		a[i] = a[i] >> 1 | a[i + 1] << 63;
	a[W - 1] >>= 1;
}

static int bit(const big a, int i)		/* i-й бит */
{
	return a[i / 64] >> (i % 64) & 1;
}

static int nbits(const big a)			/* длина в битах */
{
	uint64_t x;
	int i = W - 1, n = 0;

	while (i > 0 && a[i] == 0)
		i--;
	for (x = a[i]; x; x >>= 1)
		n++;
	return i * 64 + n;
}

/* q = a / n, r = a % n: деление столбиком в двоичной системе */
static void divmod(big q, big r, const big a, const big n)
{
	big qq, rr;
	int i;

	set(qq, 0);
	set(rr, 0);
	for (i = nbits(a) - 1; i >= 0; i--) {
		shl1(rr);			/* сносим следующий бит */
		rr[0] |= bit(a, i);
		if (cmp(rr, n) >= 0) {
			sub(rr, rr, n);
			qq[i / 64] |= (uint64_t)1 << (i % 64);
		}
	}
	if (q)
		copy(q, qq);
	if (r)
		copy(r, rr);
}

static void mod(big r, const big a, const big n)
{
	divmod(NULL, r, a, n);
}

static void mul(big r, const big a, const big b)	/* r = a * b */
{
	big t;
	int i;

	set(t, 0);
	for (i = nbits(b) - 1; i >= 0; i--) {
		shl1(t);
		if (bit(b, i))
			add(t, t, a);
	}
	copy(r, t);
}

static void addmod(big r, const big a, const big b, const big n)	/* a, b < n */
{
	add(r, a, b);
	if (cmp(r, n) >= 0)
		sub(r, r, n);
}

/* r = a * b mod n: удвоение и сложение по битам b (a, b < n) */
static void mulmod(big r, const big a, const big b, const big n)
{
	big t;
	int i;

	set(t, 0);
	for (i = nbits(b) - 1; i >= 0; i--) {
		addmod(t, t, t, n);		/* t = 2t */
		if (bit(b, i))
			addmod(t, t, a, n);	/* t = t + a */
	}
	copy(r, t);
}

/* r = a^e mod n: возведение в квадрат и умножение по битам e */
static void powm(big r, const big a, const big e, const big n)
{
	big b, t;
	int i;

	mod(b, a, n);
	set(t, 1);
	for (i = nbits(e) - 1; i >= 0; i--) {
		mulmod(t, t, t, n);		/* t = t^2 */
		if (bit(e, i))
			mulmod(t, t, b, n);	/* t = t * a */
	}
	copy(r, t);
}

static void from_str(big x, const char *s)
{
	big t, d;

	set(x, 0);
	for (; *s; s++) {
		copy(t, x);			/* x = x*10 = (4x + x)*2 */
		shl1(x);
		shl1(x);
		add(x, x, t);
		shl1(x);
		set(d, *s - '0');
		add(x, x, d);
	}
}

static void to_str(char *s, const big x)
{
	big q, r, ten;
	char tmp[100];
	int n = 0;

	set(ten, 10);
	copy(q, x);
	do {
		divmod(q, r, q, ten);
		tmp[n++] = '0' + (int)r[0];
	} while (!eq(q, 0));
	while (n)
		*s++ = tmp[--n];
	*s = '\0';
}

static int digits(const big x)
{
	char s[100];

	to_str(s, x);
	return (int)strlen(s);
}

static void pb(const big x)			/* печать числа */
{
	char s[100];

	to_str(s, x);
	fputs(s, stdout);
}

static void prx(const big x, const big n)	/* печать, для n-1 пометка "= -1" */
{
	big n1;

	sub1(n1, n);
	pb(x);
	if (cmp(x, n1) == 0)
		fputs(" (= -1)", stdout);
}

/* символ Якоби (a/n), n нечётное > 0 */
static int jacobi(const big a0, const big n0)
{
	big a, n, t;
	int s = 1, m;

	mod(a, a0, n0);
	copy(n, n0);
	while (!eq(a, 0)) {
		while (!(a[0] & 1)) {		/* выносим двойки: (2/n) */
			shr1(a);
			m = n[0] & 7;		/* n mod 8 */
			if (m == 3 || m == 5)
				s = -s;
		}
		copy(t, a);			/* квадратичный закон взаимности */
		copy(a, n);
		copy(n, t);
		if ((a[0] & 3) == 3 && (n[0] & 3) == 3)
			s = -s;
		mod(a, a, n);
	}
	return eq(n, 1) ? s : 0;		/* n != 1 -> НОД(a, n) > 1 */
}

/* ---------- тесты: 1 - "вероятно простое" для основания a, 0 - "составное" ---------- */

/* Ферма: a^(n-1) = 1 (mod n) */
static int fermat(const big n, const big a, int pr)
{
	big e, r;
	int ok;

	sub1(e, n);
	powm(r, a, e, n);
	ok = eq(r, 1);
	if (pr) {
		fputs("  a = ", stdout);
		pb(a);
		fputs(": a^(n-1) mod n = ", stdout);
		prx(r, n);
		puts(ok ? "  => = 1, условие выполнено" : "  => != 1, условие НАРУШЕНО");
	}
	return ok;
}

/* Соловэй-Штрассен: a^((n-1)/2) = (a/n) (mod n), (a/n) != 0 */
static int solovay(const big n, const big a, int pr)
{
	big e, r, j;
	int s, ok;

	sub1(e, n);
	shr1(e);				/* e = (n-1)/2 */
	powm(r, a, e, n);
	s = jacobi(a, n);
	if (s == -1)
		sub1(j, n);			/* -1 = n-1 (mod n) */
	else
		set(j, s);
	ok = s != 0 && cmp(r, j) == 0;
	if (pr) {
		fputs("  a = ", stdout);
		pb(a);
		fputs(": a^((n-1)/2) mod n = ", stdout);
		prx(r, n);
		printf(", (a/n) = %d", s);
		if (ok)
			puts("  => совпадают, условие выполнено");
		else if (s == 0)
			puts("  => (a/n) = 0, НОД(a,n) > 1, условие НАРУШЕНО");
		else
			puts("  => не совпадают, условие НАРУШЕНО");
	}
	return ok;
}

/*
 * Рабин-Миллер: n-1 = 2^s * d, d нечётное.
 * Простое, если a^d = 1 или a^(2^i*d) = -1 для какого-то 0 <= i < s.
 */
static int miller(const big n, const big a, int pr)
{
	big n1, d, x;
	int s, i, ok = 0;

	sub1(n1, n);
	copy(d, n1);
	for (s = 0; !(d[0] & 1); s++)		/* выделяем степень двойки */
		shr1(d);
	powm(x, a, d, n);			/* x = a^d */
	if (pr) {
		fputs("  a = ", stdout);
		pb(a);
		puts(":");
	}
	for (i = 0; i < s; i++) {
		if (pr) {
			printf("    a^(2^%d*d) mod n = ", i);
			prx(x, n);
			putchar('\n');
		}
		if (cmp(x, n1) == 0 || (i == 0 && eq(x, 1))) {
			ok = 1;
			break;
		}
		if (eq(x, 1))			/* предыдущий x - нетривиальный корень из 1 */
			break;
		mulmod(x, x, x, n);
	}
	if (pr) {
		if (ok)
			puts("    => условие выполнено");
		else if (i < s)
			puts("    => НАРУШЕНО: x^2 = 1, но x != +-1 (нетривиальный корень из 1)");
		else
			puts("    => НАРУШЕНО: a^d != 1 и среди a^(2^i*d) нет -1");
	}
	return ok;
}

typedef int (*test_f)(const big, const big, int);

static const struct {
	const char *name;
	test_f f;
} tests[3] = {
	{ "Ферма", fermat },
	{ "Соловэя-Штрассена", solovay },
	{ "Рабина-Миллера", miller },
};

/* прогон теста t по ROUNDS основаниям; 1 - вероятно простое */
static int check(const big n, int t)
{
	big a;
	int i, ok = 1;

	printf("\n--- Тест %s\n", tests[t].name);
	for (i = 0; i < ROUNDS; i++) {
		set(a, bases[i]);
		ok = tests[t].f(n, a, 0);
		if (!ok || i < SHOW)
			tests[t].f(n, a, 1);
		if (!ok)
			break;
	}
	if (ok)
		printf("  Итог: ВЕРОЯТНО ПРОСТОЕ (пройдено %d оснований)\n", ROUNDS);
	else
		printf("  Итог: СОСТАВНОЕ (свидетель a = %d)\n", bases[i]);
	return ok;
}

/* печать n-1 = 2^s * d */
static void prdec(const big n)
{
	big d;
	int s;

	sub1(d, n);
	for (s = 0; !(d[0] & 1); s++)
		shr1(d);
	printf("n-1 = 2^%d * d,  d = ", s);
	pb(d);
	putchar('\n');
}

/* проверка простоты множителей при поиске (Рабин-Миллер по всем основаниям) */
static int isprime(const big n)
{
	big a;
	int i;

	for (i = 0; i < ROUNDS; i++) {
		set(a, bases[i]);
		if (cmp(a, n) >= 0)
			break;
		if (!miller(n, a, 0))
			return 0;
	}
	return 1;
}

/* число Кармайкла n с наименьшим множителем p: поведение теста t */
static void carm_test(const big n, const big p, int t)
{
	big a;
	int liar[3], nl = 0, wit = 0, cnt = 0, i, ok;

	printf("\n--- Тест %s\n", tests[t].name);
	for (i = 2; i <= LIMIT; i++) {
		set(a, i);
		ok = tests[t].f(n, a, 0);
		cnt += ok;
		if (ok && nl < 3)
			liar[nl++] = i;
		if (!ok && !wit)
			wit = i;
	}
	puts("  Признак 'простоты' (основания, для которых условие выполнено):");
	for (i = 0; i < nl; i++) {
		set(a, liar[i]);
		tests[t].f(n, a, 1);
	}
	printf("  Из оснований 2..%d тест сказал 'вероятно простое' для %d из %d\n",
	       LIMIT, cnt, LIMIT - 1);

	puts("  Признак составности (основание, для которого условие нарушено):");
	if (wit) {
		set(a, wit);
	} else {				/* так будет у Ферма */
		printf("  среди 2..%d свидетелей нет; берём a = p = ", LIMIT);
		pb(p);
		puts(", НОД(a, n) = p > 1");
		copy(a, p);
	}
	tests[t].f(n, a, 1);
}

/*
 * Числа Кармайкла по теореме Черника (J. Chernick, 1939):
 * если 6k+1, 12k+1, 18k+1 - простые, то n = (6k+1)(12k+1)(18k+1) - число Кармайкла.
 */
static void carmichael(void)
{
	static const uint64_t mul_k[3] = { 6, 12, 18 };
	big f[3], n, n1, f1, r;
	uint64_t k;
	int found = 0, i, t;

	puts("\n\n########## Числа Кармайкла: n = (6k+1)(12k+1)(18k+1) ##########");
	for (k = K0; found < 3; k++) {
		for (i = 0; i < 3; i++)
			set(f[i], mul_k[i] * k + 1);
		if (!isprime(f[0]) || !isprime(f[1]) || !isprime(f[2]))
			continue;
		found++;
		mul(n, f[0], f[1]);
		mul(n, n, f[2]);
		sub1(n1, n);
		printf("\n========== Число Кармайкла %d (k = %lu%09lu)\n", found,
		       (unsigned long)(k / 1000000000), (unsigned long)(k % 1000000000));
		fputs("n = ", stdout);
		pb(n);
		printf("  (%d цифр)\nРазложение: n = ", digits(n));
		pb(f[0]);
		fputs(" * ", stdout);
		pb(f[1]);
		fputs(" * ", stdout);
		pb(f[2]);
		puts("\nКритерий Корсельта (n свободно от квадратов, (p-1) | (n-1)):");
		for (i = 0; i < 3; i++) {
			sub1(f1, f[i]);
			mod(r, n1, f1);
			fputs("  (n-1) mod (", stdout);
			pb(f[i]);
			fputs(" - 1) = ", stdout);
			pb(r);
			putchar('\n');
		}
		for (t = 0; t < 3; t++)
			carm_test(n, f[0], t);
	}
}

int main(void)
{
	big n;
	int res[NNUM][3];
	int i, t;

	for (i = 0; i < NNUM; i++) {
		from_str(n, nums[i]);
		printf("\n\n========== Число %d: n = ", i + 1);
		pb(n);
		printf("  (%d цифр)\n", digits(n));
		prdec(n);
		for (t = 0; t < 3; t++)
			res[i][t] = check(n, t);
	}

	puts("\n\n########## Сводка ##########");
	for (i = 0; i < NNUM; i++) {
		printf("Число %d:", i + 1);
		for (t = 0; t < 3; t++)
			printf("  %s - %s;", tests[t].name,
			       res[i][t] ? "вероятно простое" : "составное");
		putchar('\n');
	}

	carmichael();
	return 0;
}