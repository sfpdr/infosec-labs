
from math import gcd
from random import Random
from time import perf_counter

a = 3
b = 43
p = 700000821887612608823
q = 350000410943806304411

BOUND = 5000
LIMIT = 1_000_000
rng = Random(53)


def primes(bound):
    result = []

    for n in range(2, bound + 1):
        if all(n % r != 0 for r in result if r * r <= n):
            result.append(n)

    return result


def factor_vector(n, base):
    vector = []

    for r in base:
        count = 0

        while n % r == 0:
            n //= r
            count += 1

        vector.append(count)

    return vector if n == 1 else None


def add_relation(vector, rhs, pivots, mod):
    row = [v % mod for v in vector] + [rhs % mod]

    for j in range(len(vector)):
        if row[j] == 0:
            continue

        if j in pivots:
            coefficient = row[j]
            pivot = pivots[j]

            row = [(x - coefficient * y) % mod
                   for x, y in zip(row, pivot)]
        else:
            if gcd(row[j], mod) != 1:
                raise ValueError("Необратимый коэффициент")

            inverse = pow(row[j], -1, mod)
            row = [x * inverse % mod for x in row]
            pivots[j] = row
            return True

    return False


def solve(pivots, n, mod):
    if len(pivots) != n:
        return None

    result = [0] * n

    for j in range(n - 1, -1, -1):
        row = pivots[j]

        result[j] = (
            row[-1] -
            sum(row[k] * result[k]
                for k in range(j + 1, n))
        ) % mod

    return result


def index_calculus(a, b, p, q):
    start = perf_counter()

    base = [r for r in primes(BOUND)
            if pow(r, q, p) == 1]

    print("База B:", base)
    print("Размер базы:", len(base))
    print("Последний элемент:", base[-1])

    relations = []
    pivots = {}

    for i in range(1, LIMIT + 1):
        u = rng.randrange(1, q)
        value = pow(a, u, p)
        vector = factor_vector(value, base)

        if vector is None:
            continue

        relations.append((u, value, vector))
        add_relation(vector, u, pivots, q)

        if len(pivots) == len(base):
            break

    elapsed = perf_counter() - start

    print("\nПримеры гладких чисел (u, a^u, вектор):")

    for row in relations[:5]:
        print(row)

    print("\nПроверено чисел:", i)
    print("Найдено гладких:", len(relations))
    print("Независимых сравнений:", len(pivots))
    print("Необходимо независимых сравнений:", len(base))
    print("Время сбора, сек:", elapsed)

    logs = solve(pivots, len(base), q)

    if logs is not None:
        print("\nЛогарифмы элементов базы:")
        for r, logarithm in zip(base, logs):
            print(r, logarithm)
    else:
        print("\nНедостаточно независимых сравнений")

        if len(pivots) > 0:
            remaining = len(base) - len(pivots)
            print("Оценка оставшегося времени, сек:",
                  elapsed * remaining / len(pivots))

    print("\nПоиск гладкого значения b^v")

    target_start = perf_counter()

    for j in range(1, LIMIT + 1):
        v = j
        value = pow(b, v, p)
        vector = factor_vector(value, base)

        if vector is None:
            continue

        if gcd(v, q) != 1:
            continue

        print("v =", v)
        print("b^v mod p =", value)
        print("Вектор:", vector)

        if logs is None:
            print("Логарифмы базы ещё неизвестны")
            return None

        rhs = sum(e * l for e, l in zip(vector, logs)) % q

        print("Линейное сравнение:", v, "* x =", rhs,
              "(mod", q, ")")

        x = rhs * pow(v, -1, q) % q

        print("x =", x)
        print("Проверка:", pow(a, x, p) == b)
        print("Общее время, сек:", perf_counter() - start)

        return x

    print("Гладкое значение b^v не найдено")
    print("Проверено значений:", LIMIT)
    print("Время поиска, сек:", perf_counter() - target_start)
    print("Общее время, сек:", perf_counter() - start)

    return None


index_calculus(a, b, p, q)
