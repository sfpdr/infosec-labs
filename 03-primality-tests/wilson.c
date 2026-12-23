/*
 * Сборка:  gcc -O2 -Wall -o wilson wilson.c
 * Запуск:  ./wilson > wilson_result.txt
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <time.h>

#define W	6	/* 64-битных слов в числе: 384 бита, хватает для 100 цифр (333 бита) */
#define NMAX	20000	/* часть 1: проверяем все n от 2 до NMAX */
#define TMAX	2.0	/* части 3-4: сколько секунд даём тесту на одно большое число */
#define YEAR	31557600.0	/* секунд в году */

/* часть 2: числа, для которых тест успевает завершиться (все < 2^32) */
static const uint64_t small[] = {
	1009, 10001, 10007, 100003, 1000001, 1000003, 10000019,
	99460729, 100000007, 200000014, 1000000007, 4294049777ULL
};

/* часть 3: числа варианта 53 (из раздела "Задание №2") */
static const char *nums[] = {
	"41768687569853678743",
	"7996367553616403494325352984739727518849",
	"924567210102540283764074009023451197663",
	"23611001937078725570175507673529518631850812033780532115380782881881480660700889",
};

/* часть 4: 100-значное простое число 10^99 + 289 */
static const char *p100 =
	"1000000000000000000000000000000000000000000000000"
	"000000000000000000000000000000000000000000000000289";

/* ---------- тест Вильсона для n < 2^32 (обычная 64-битная арифметика) ---------- */

/* 1 - простое, 0 - составное; *k - сколько умножений сделано */
static int wilson64(uint64_t n, uint64_t *k)
{
	uint64_t f = 1, i;

	if (n < 2)
		return 0;
	for (i = 2; i < n && f != 0; i++)	/* f = (n-1)! mod n */
		f = f * i % n;			/* f, i < 2^32 -> произведение < 2^64 */
	*k = i - 2;
	return f == n - 1;			/* f = 0 -> составное, дальше 0 не изменится */
}

static int isprime_td(uint64_t n)		/* контроль: перебор делителей */
{
	uint64_t d;

	if (n < 2)
		return 0;
	for (d = 2; d * d <= n; d++)
		if (n % d == 0)
			return 0;
	return 1;
}

static uint64_t fact_mod(uint64_t n)		/* (n-1)! mod n, n < 2^32 */
{
	uint64_t f = 1, i;

	for (i = 2; i < n; i++)
		f = f * i % n;
	return f;
}

static int ndig(uint64_t n)			/* число десятичных цифр */
{
	int d = 0;

	for (; n; n /= 10)
		d++;
	return d;
}

/* ---------- длинная арифметика (как в lab2.c) ---------- */

typedef uint64_t big[W];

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

static int eq(const big a, uint64_t v)
{
	int i;

	for (i = 1; i < W; i++)
		if (a[i])
			return 0;
	return a[0] == v;
}

static void add(big r, const big a, const big b)
{
	uint64_t c = 0, s;
	int i;

	for (i = 0; i < W; i++) {
		s = a[i] + c;
		c = s < c;
		r[i] = s + b[i];
		c += r[i] < s;
	}
}

static void sub(big r, const big a, const big b)
{
	uint64_t x, y, br = 0;
	int i;

	for (i = 0; i < W; i++) {
		x = a[i];
		y = b[i];
		r[i] = x - y - br;
		br = br ? x <= y : x < y;
	}
}

static void shl1(big a)
{
	int i;

	for (i = W - 1; i > 0; i--)
		a[i] = a[i] << 1 | a[i - 1] >> 63;
	a[0] <<= 1;
}

static int bit(const big a, int i)
{
	return a[i / 64] >> (i % 64) & 1;
}

static int nbits(const big a)
{
	uint64_t x;
	int i = W - 1, n = 0;

	while (i > 0 && a[i] == 0)
		i--;
	for (x = a[i]; x; x >>= 1)
		n++;
	return i * 64 + n;
}

static void addmod(big r, const big a, const big b, const big n)
{
	add(r, a, b);
	if (cmp(r, n) >= 0)
		sub(r, r, n);
}

/* r = a * b mod n: удвоение и сложение по битам b */
static void mulmod(big r, const big a, const big b, const big n)
{
	big t;
	int i;

	set(t, 0);
	for (i = nbits(b) - 1; i >= 0; i--) {
		addmod(t, t, t, n);
		if (bit(b, i))
			addmod(t, t, a, n);
	}
	copy(r, t);
}

static void from_str(big x, const char *s)
{
	big t, d;

	set(x, 0);
	for (; *s; s++) {
		copy(t, x);
		shl1(x);
		shl1(x);
		add(x, x, t);
		shl1(x);
		set(d, *s - '0');
		add(x, x, d);
	}
}

static double todouble(const big x)		/* приближённо, для оценок времени */
{
	double d = 0;
	int i;

	for (i = W - 1; i >= 0; i--)
		d = d * 18446744073709551616.0 + (double)x[i];
	return d;
}

/*
 * Тест Вильсона для длинного n с ограничением по времени tmax секунд.
 * 1 - простое, 0 - составное, -1 - не успели.
 * *k - сколько умножений сделано, *sec - сколько секунд заняло.
 */
static int wilson_big(const big n, double tmax, uint64_t *k, double *sec)
{
	big f, i, one, n1;
	clock_t t0 = clock();
	int res = -1;

	set(f, 1);
	set(i, 2);
	set(one, 1);
	sub(n1, n, one);
	*k = 0;
	for (;;) {
		if (cmp(i, n) >= 0) {			/* досчитали (n-1)! */
			res = cmp(f, n1) == 0;
			break;
		}
		mulmod(f, i, f, n);			/* f = f * i mod n */
		add(i, i, one);
		++*k;
		if (eq(f, 0)) {
			res = 0;
			break;
		}
		if ((*k & 255) == 0 && (double)(clock() - t0) / CLOCKS_PER_SEC >= tmax)
			break;
	}
	*sec = (double)(clock() - t0) / CLOCKS_PER_SEC;
	return res;
}

/* прогон длинного числа и оценка полного времени */
static void estimate(const char *s)
{
	big n;
	uint64_t k;
	double sec, t1, total;
	int res;

	from_str(n, s);
	printf("n = %s  (%d цифр)\n", s, (int)strlen(s));
	res = wilson_big(n, TMAX, &k, &sec);
	if (res >= 0) {
		printf("  тест завершился: %s, время %.3f с\n", res ? "простое" : "составное", sec);
		return;
	}
	t1 = sec / (double)k;			/* время одного умножения */
	total = t1 * (todouble(n) - 2);		/* нужно n-2 умножений */
	printf("  за %.2f с выполнено %lu умножений из %.3e нужных\n",
	       sec, (unsigned long)k, todouble(n) - 2);
	printf("  среднее время одного умножения: %.3e с\n", t1);
	printf("  оценка полного времени: %.3e с = %.3e лет\n", total, total / YEAR);
	printf("  результат: не получен (тест не успевает завершиться)\n");
}

int main(void)
{
	uint64_t n, k, cnt_c = 0, pass_c = 0, bad = 0;
	int w, shown = 0;
	size_t i;
	clock_t t0;

	/* 1. корректность: сравнение с перебором делителей */
	printf(" 1. Проверка теста на всех числах от 2 до %d\n", NMAX);
	for (n = 2; n <= NMAX; n++) {
		w = wilson64(n, &k);
		if (w != isprime_td(n))
			bad++;
		if (!isprime_td(n)) {
			cnt_c++;
			pass_c += w;
		}
	}
	printf("Расхождений с перебором делителей: %lu\n", (unsigned long)bad);
	printf("Составных чисел: %lu, из них прошли тест как простые: %lu\n",
	       (unsigned long)cnt_c, (unsigned long)pass_c);
	printf("(n-1)! mod n для первых составных n:\n ");
	for (n = 4; shown < 12; n++)
		if (!isprime_td(n)) {
			printf(" n=%lu: %lu;", (unsigned long)n, (unsigned long)fact_mod(n));
			shown++;
		}
	printf("\n");

	/* 2. время на числах, для которых тест завершается */
	printf("\n2. Время работы теста\n");
	printf("n            цифр    умножений   время, с  результат\n");
	for (i = 0; i < sizeof small / sizeof small[0]; i++) {
		n = small[i];
		t0 = clock();
		w = wilson64(n, &k);
		printf("%-12lu %4d %12lu %10.3f  %s\n", (unsigned long)n, ndig(n),
		       (unsigned long)k, (double)(clock() - t0) / CLOCKS_PER_SEC,
		       w ? "простое" : "составное");
	}

	/* 3. числа варианта */
	printf("\n3. Числа варианта (на каждое даём %.0f с)\n", TMAX);
	for (i = 0; i < sizeof nums / sizeof nums[0]; i++) {
		printf("\nЧисло %d: ", (int)i + 1);
		estimate(nums[i]);
	}

	/* 4. 100-значное число */
	printf("\n4. Оценка для 100-значного числа (10^99 + 289, простое)\n");
	estimate(p100);
	printf("Для сравнения: возраст Вселенной ~ 1.38e10 лет\n");
	return 0;
}
