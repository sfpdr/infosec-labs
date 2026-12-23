
from math import gcd
from time import perf_counter
from collections import deque

a = 3
b = 43
p = 700000821887612608823
q = 350000410943806304411

LIMIT = 1_000_000


def step(state, a, b, p, q):
    c, u, v = state

    if c % 3 == 0:
        return c * a % p, (u + 1) % q, v

    if c % 3 == 1:
        return c * c % p, 2 * u % q, 2 * v % q

    return c * b % p, u, (v + 1) % q


def pollard(a, b, p, q):
    start = perf_counter()

    c = (a, 1, 0)
    d = (a, 1, 0)

    first = []
    last = deque(maxlen=5)
    result = None

    print("Начальное состояние:", c)
    print("Формат: i, (c, u, v), (d, U, V)")

    for i in range(1, LIMIT + 1):
        c = step(c, a, b, p, q)
        d = step(step(d, a, b, p, q), a, b, p, q)

        row = (i, c, d)

        if i <= 5:
            first.append(row)

        last.append(row)

        if c[0] == d[0]:
            r = (c[2] - d[2]) % q
            z = (d[1] - c[1]) % q

            print("\nОбнаружена коллизия")
            print("Линейное сравнение:", r, "* x =", z,
                  "(mod", q, ")")

            if gcd(r, q) == 1:
                result = z * pow(r, -1, q) % q
            else:
                print("Коэффициент необратим, нужен перезапуск")

            break

    elapsed = perf_counter() - start

    print("\nПервые 5 итераций:")
    for row in first:
        print(row)

    print("\nПоследние 5 итераций:")
    for row in last:
        print(row)

    print("\nЧисло итераций:", i)
    print("Время, сек:", elapsed)

    if result is not None:
        print("x =", result)
        print("Проверка:", pow(a, result, p) == b)
    else:
        expected = (3.141592653589793 * q / 2) ** 0.5
        print("Логарифм не найден")
        print("Ожидаемое число шагов порядка:", expected)
        print("Оценка оставшегося времени, сек:",
            elapsed * max(0, expected - i) / i)

    return result


pollard(a, b, p, q)
