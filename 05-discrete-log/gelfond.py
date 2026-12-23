
from math import isqrt
from time import perf_counter

a = 3
b = 43
p = 700000821887612608823
q = 350000410943806304411

LIMIT = 1_000_000


def gelfond(a, b, p, q):
    s = isqrt(q - 1) + 1
    m = pow(a, -s, p)
    size = min(s, LIMIT)

    print("s =", s)

    start = perf_counter()
    table = {}
    y = b

    print("\nЭлементы базы (k, y):")

    for k in range(size):
        table[y] = k

        if k < 5 or k >= size - 5:
            print(k, y)

        y = y * m % p

    build_time = perf_counter() - start

    print("\nРазмер построенной базы:", len(table))
    print("Время построения:", build_time)

    start = perf_counter()
    value = 1

    for t in range(size):
        if value in table:
            k = table[value]
            x = (k * s + t) % q

            print("k =", k)
            print("t =", t)
            print("x =", x)
            print("Проверка:", pow(a, x, p) == b)
            return x

        value = value * a % p

    search_time = perf_counter() - start

    print("\nСовпадение не найдено")
    print("Последнее t:", size - 1)
    print("Время поиска:", search_time)
    print("Оценка полного построения, сек:",
          build_time * s / size)
    print("Оценка полного поиска, сек:",
          search_time * s / size)
    print("Оценка оставшихся шагов поиска:",
          search_time * (s - size) / size)

    return None


gelfond(a, b, p, q)
