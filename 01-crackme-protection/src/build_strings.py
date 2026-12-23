#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
build_strings.py — генератор таблицы зашифрованных строк для crackme.

Реализует требование методички (п.14): "Хранение в зашифрованном виде
всех строк, в т.ч. выводимых на экран."

Каждая строка шифруется байт-ориентированным алгоритмом:
    c[i] = rotl8(p[i] XOR key[i % len(key)], i % 8)
где rotl8 — циклический сдвиг байта влево. Такая схема — не криптографически
стойкая (это оговорено в отчёте как ограничение), но уже не вскрывается
командой `strings` и требует понять алгоритм для восстановления текста
статическим анализом, что и есть цель учебной защиты.

Скрипт генерирует strings_enc.h с массивами байт и макросом STR(id) для
получения расшифрованной строки во временный стековый буфер.
"""
import sys

KEY = bytes([0x4B, 0x19, 0xC7, 0x82, 0x5E, 0x03, 0xA1, 0xF6])  # ключ шифрования строк


def rotl8(b, n):
    n &= 7
    return ((b << n) | (b >> (8 - n))) & 0xFF


def encrypt(s: bytes) -> bytes:
    out = bytearray(len(s))
    for i, b in enumerate(s):
        out[i] = rotl8(b ^ KEY[i % len(KEY)], i % 8)
    return bytes(out)


# Все строковые константы программы, включая имена файлов и служебные сообщения.
STRINGS = {
    "MSG_NO_PASSWORD_FILE":  "Cannot read %s\n",
    "MSG_NO_SERIAL":         "Cannot generate serial number\n",
    "MSG_ENC_PREFIX":        "Encrypted message: ",
    "MSG_SUCCESS":           "Success!\n",
    "MSG_FAIL":              "Wrong password\n",
    "FILE_PASSWORD":         "password.txt",
    "FILE_SERIAL":           "serial.txt",
    "FILE_MESSAGE":          "message_enc.txt",
    "SECRET_MESSAGE":        "top secret message",
    "XOR_KEY":               "key123",
    "PW_SALT":               "s@lt-9F2",     # соль для хэша пароля
    "DECOY_TARGET":          "P@ssw0rd!",    # значение для ложной проверки
}


def main():
    out_path = "strings_enc.h"
    with open(out_path, "w", encoding="utf-8") as f:
        f.write("/* Автогенерируемый файл — см. build_strings.py. Не редактировать вручную. */\n")
        f.write("#ifndef STRINGS_ENC_H\n#define STRINGS_ENC_H\n\n")
        f.write("#include <stddef.h>\n\n")
        f.write("static const unsigned char g_str_key[8] = {" +
                 ",".join(f"0x{b:02X}" for b in KEY) + "};\n\n")

        ids = list(STRINGS.keys())
        for idx, name in enumerate(ids):
            raw = STRINGS[name].encode("utf-8")
            enc = encrypt(raw)
            f.write(f"static const unsigned char g_enc_{name}[] = {{" +
                     ",".join(f"0x{b:02X}" for b in enc) + "};\n")
        f.write("\n")

        f.write("typedef struct { const unsigned char *data; size_t len; } enc_str_t;\n\n")
        f.write("static const enc_str_t g_enc_table[] = {\n")
        for name in ids:
            ln = len(STRINGS[name].encode("utf-8"))
            f.write(f"    {{ g_enc_{name}, {ln} }}, /* {name} */\n")
        f.write("};\n\n")

        f.write("enum {\n")
        for idx, name in enumerate(ids):
            f.write(f"    {name} = {idx},\n")
        f.write("};\n\n")

        f.write("#endif /* STRINGS_ENC_H */\n")

    print(f"[build_strings] wrote {out_path} with {len(ids)} strings, key rotation applied.")


if __name__ == "__main__":
    sys.exit(main())