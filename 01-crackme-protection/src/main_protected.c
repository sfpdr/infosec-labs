/* =====================================================================
 * main_protected.c — защищённая версия crackme (Лр1, Windows/PE, MinGW x64)
 *
 * Карта требований методички -> код:
 *   1. Шифрование строк                -> strings_enc.h + decrypt_str()
 *   2. Несколько реальных/ложных       -> decoy_check() (ложная) +
 *      проверок пароля в разных местах    run_self_modifying_stub()+verify_fingerprint() (реальная)
 *   3. CRC-проверка кода в памяти      -> crc32_simple() + crc_check()
 *   4. 4+ метода анти-отладки          -> check_anti_debug()
 *   5. 3+ метода анти-дизассемблирования -> anti_disasm_probe()
 *   6. 3+ метода анти-VM               -> check_anti_vm()
 *   7. Самомодифицирующийся код        -> run_self_modifying_stub()
 *   8. Обфускация потока управления    -> verdict_gate() (переход через
 *      аппаратное исключение деления на 0, а не через обычный if/else)
 *
 * СБОРКА (два шага, калибровка CRC):
 *   1) gcc main_protected.c -O0 -o main_calibrate.exe -DCALIBRATE_CRC -liphlpapi -ladvapi32
 *      ./main_calibrate.exe        (выведет "CRC verify_fingerprint = 0x........")
 *   2) Подставить это значение в EXPECTED_FP_CRC ниже и собрать уже боевую версию:
 *      gcc main_protected.c -O0 -o main.exe -liphlpapi -ladvapi32
 *
 *   -O0 обязателен: при более агрессивной оптимизации компилятор может
 *   перестроить байты verify_fingerprint() между калибровкой и финальной
 *   сборкой, и CRC разъедется. Меняется между сборками только макрос
 *   CALIBRATE_CRC — остального кода это не касается, так что байты
 *   verify_fingerprint() в обеих сборках идентичны.
 * ===================================================================== */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <ctype.h>
#include <intrin.h>
#include <iphlpapi.h>

#include "strings_enc.h"

#define SERIAL_LEN 16

/* Подставить сюда значение, выведенное калибровочной сборкой (см. шапку файла) */
#define EXPECTED_FP_CRC 0xDC54593Cu

/* =====================================================================
 * 1. Расшифровка строк (см. build_strings.py — алгоритм симметричный:
 *    rotl8(p[i]^key[i%8], i%8) при шифровании -> rotr8(c,i%8)^key[i%8] при расшифровке)
 * ===================================================================== */
static void decrypt_str(int id, char *out, size_t out_cap) {
    const enc_str_t *e = &g_enc_table[id];
    size_t n = e->len;
    if (n >= out_cap) n = out_cap - 1;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = e->data[i];
        int r = (int)(i % 8);
        unsigned char derot = (unsigned char)(((c >> r) | (c << (8 - r))) & 0xFF);
        out[i] = (char)(derot ^ g_str_key[i % 8]);
    }
    out[n] = '\0';
}



/* =====================================================================
 * 5. Анти-дизассемблирование: прыжок в середину инструкции, опаковая
 *    предикация (всегда чётное число, но ветка-приманка физически
 *    присутствует в коде и сбивает линейный дизассемблер), мусорные
 *    байты сразу после безусловного jmp. Три приёма в одной функции.
 * ===================================================================== */
__attribute__((noinline)) static int anti_disasm_probe(void) {
    int result = 0;
    __asm__ volatile (
        "movl $1, %%eax\n\t"
        "jmp 1f\n\t"
        ".byte 0xE8, 0x90, 0x90, 0x90, 0x90\n\t"   /* мусор под видом CALL */
        "1:\n\t"
        "movl %%eax, %%ecx\n\t"
        "movl $7, %%edx\n\t"
        "imull %%edx, %%edx\n\t"
        "subl $7, %%edx\n\t"
        "testl $1, %%edx\n\t"
        "jnz 3f\n\t"
        "jmp 2f\n\t"
        "3:\n\t"
        ".byte 0x0F, 0x0B\n\t"   /* ud2 — недостижимо, только путает статический анализ */
        "2:\n\t"
        "jmp 5f\n\t"
        "4:\n\t"
        ".byte 0xB8\n\t"          /* "откушенный" опкод mov eax,imm32 */
        "5:\n\t"
        "movl %%ecx, %%eax\n\t"
        "movl %%eax, %0\n\t"
        : "=r"(result)
        :
        : "eax", "ecx", "edx", "cc"
    );
    return result;
}

/* =====================================================================
 * 7. Самомодифицирующийся код: настоящий алгоритм проверки хранится
 *    захороненным XOR-ом, на лету пишется в свежевыделенную RWX-страницу
 *    (программа сама пишет себе исполняемый код) и исполняется оттуда.
 *    ABI Windows x64: первый int-параметр приходит в ECX (а не EDI, как
 *    было в спайке под Linux/SysV) — поэтому байты стаба другие.
 *      mov eax, ecx   -> 89 C8
 *      xor eax, imm32 -> 35 5A 5A 5A 5A
 *      ret            -> C3
 * ===================================================================== */
static const unsigned char g_stub_enc[] = {
    0x89^0xFF, 0xC8^0xFF, 0x35^0xFF, 0x5A^0xFF,
    0x5A^0xFF, 0x5A^0xFF, 0x5A^0xFF, 0xC3^0xFF
};

static uint32_t run_self_modifying_stub(uint32_t x) {
    size_t len = sizeof(g_stub_enc);
    void *page = VirtualAlloc(NULL, len, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!page) return 0xFFFFFFFFu;

    unsigned char *p = (unsigned char *)page;
    for (size_t i = 0; i < len; i++) p[i] = g_stub_enc[i] ^ 0xFF;   /* расшифровка = запись кода */

    uint32_t (*fn)(uint32_t) = (uint32_t (*)(uint32_t))page;
    uint32_t r = fn(x);                                            /* исполнение свежесозданного кода */

    for (size_t i = 0; i < len; i++) p[i] = g_stub_enc[i];          /* затираем расшифрованный код обратно */
    VirtualFree(page, 0, MEM_RELEASE);
    return r;
}

/* "Отпечаток" пароля — намеренно простая (не криптостойкая) контрольная
 * сумма, ограничение оговорено в отчёте, как и для шифрования строк. */
static uint32_t password_fingerprint(const char *input) {
    uint32_t s = 0;
    for (const unsigned char *p = (const unsigned char *)input; *p; p++) s += *p;
    return s;
}

/* =====================================================================
 * 2 (ложная проверка) — "приманка": выглядит как основная проверка
 *    пароля (banальный strcmp), но реально ни на что не влияет напрямую.
 *    Если отладчик наивно патчит её условный переход на "всегда равно" —
 *    это намеренно СЛОМАЕТ успешный сценарий (см. ниже verdict), а не
 *    включит его — классическая ловушка на наивный патчинг.
 * ===================================================================== */
static int decoy_check(const char *input) {
    char decoy[32];
    decrypt_str(DECOY_TARGET, decoy, sizeof decoy);
    return strcmp(input, decoy) == 0;
}

/* =====================================================================
 * 3. CRC32 целостности кода: проверяем, что байты verify_fingerprint()
 *    в памяти не пропатчены (классический патч — замена je/jne на
 *    "всегда успех" — сломает CRC).
 * ===================================================================== */
static uint32_t crc32_simple(const unsigned char *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
    }
    return ~crc;
}

#define CRC_CHECK_LEN 24

__attribute__((noinline)) static int verify_fingerprint(uint32_t a, uint32_t b) {
    volatile uint32_t x = a, y = b;
    return x == y;
}

static int crc_check(void) {
    uint32_t c = crc32_simple((const unsigned char *)(void *)verify_fingerprint, CRC_CHECK_LEN);
    return c == EXPECTED_FP_CRC;
}

/* =====================================================================
 * 4. Анти-отладка: 4 независимых метода.
 * ===================================================================== */
static int anti_debug_peb(void) {
#if defined(_WIN64)
    unsigned char being_debugged = *(unsigned char *)(__readgsqword(0x60) + 2);
    return being_debugged != 0;
#else
    return 0;
#endif
}

static int anti_debug_timing(void) {
    LARGE_INTEGER freq, t1, t2;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t1);
    volatile long sum = 0;
    for (long i = 0; i < 2000000; i++) sum += i;
    QueryPerformanceCounter(&t2);
    double ms = (double)(t2.QuadPart - t1.QuadPart) * 1000.0 / (double)freq.QuadPart;
    return ms > 50.0;   /* на обычной машине цикл почти мгновенный; под пошаговой трассировкой — на порядки дольше */
}

static int check_anti_debug(void) {
    int a = IsDebuggerPresent();
    BOOL remote = FALSE;
    CheckRemoteDebuggerPresent(GetCurrentProcess(), &remote);
    int b = remote;
    int c = anti_debug_peb();
    int d = anti_debug_timing();
    return a || b || c || d;
}

/* =====================================================================
 * 6. Анти-VM: 3 независимых метода.
 * ===================================================================== */
static int anti_vm_cpuid(void) {
    int regs[4];
    __cpuid(regs, 1);
    if (((regs[2] >> 31) & 1) == 0) return 0;   /* бит гипервизора не установлен — точно не VM */

    __cpuid(regs, 0x40000000);                   /* лист с именем гипервизора */
    char vendor[13];
    memcpy(vendor,     &regs[1], 4);
    memcpy(vendor + 4, &regs[2], 4);
    memcpy(vendor + 8, &regs[3], 4);
    vendor[12] = '\0';

    /* "Microsoft Hv" — это сам хостовый Hyper-V/VBS (WSL2, Core Isolation),
       не считаем это виртуалкой; реагируем только на сторонние гипервизоры */
    if (strncmp(vendor, "VBoxVBoxVBox", 12) == 0) return 1;
    if (strncmp(vendor, "VMwareVMware", 12) == 0) return 1;
    if (strncmp(vendor, "KVMKVMKVM", 9) == 0) return 1;
    if (strncmp(vendor, "XenVMMXenVMM", 12) == 0) return 1;
    return 0;
}

static int anti_vm_registry(void) {
    HKEY hKey;
    char buf[256]; DWORD bufLen; DWORD type;
    int hit = 0;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        bufLen = sizeof(buf);
        if (RegQueryValueExA(hKey, "SystemBiosVersion", NULL, &type, (LPBYTE)buf, &bufLen) == ERROR_SUCCESS) {
            for (DWORD i = 0; i < bufLen && i < sizeof(buf); i++) buf[i] = (char)toupper((unsigned char)buf[i]);
            buf[sizeof(buf) - 1] = '\0';
            if (strstr(buf, "VBOX") || strstr(buf, "VMWARE") || strstr(buf, "QEMU")) hit = 1;
        }
        RegCloseKey(hKey);
    }
    return hit;
}

static int anti_vm_mac(void) {
    IP_ADAPTER_INFO info[16];
    ULONG buflen = sizeof(info);
    if (GetAdaptersInfo(info, &buflen) != NO_ERROR) return 0;
    for (PIP_ADAPTER_INFO p = info; p; p = p->Next) {
        unsigned char *m = p->Address;
        if (p->AddressLength < 3) continue;
        if (m[0]==0x08 && m[1]==0x00 && m[2]==0x27) return 1; /* VirtualBox */
        if (m[0]==0x00 && m[1]==0x05 && m[2]==0x69) return 1; /* VMware */
        if (m[0]==0x00 && m[1]==0x0C && m[2]==0x29) return 1; /* VMware */
        if (m[0]==0x00 && m[1]==0x50 && m[2]==0x56) return 1; /* VMware */
    }
    return 0;
}

static int check_anti_vm(void) {
    int a = anti_vm_cpuid();
    int b = anti_vm_registry();
    int c = anti_vm_mac();

    return a || b || c;
}

/* =====================================================================
 * 8. Обфускация потока управления: итоговое решение (успех/провал)
 *    передаётся не через обычный if/else с видимым условным переходом,
 *    а через намеренно вызванное аппаратное исключение (деление на 0),
 *    обработчик которого переписывает RIP на нужную метку. В дизассемблере
 *    не видно "сравнение + условный прыжок к успеху" — переход происходит
 *    внутри обработчика исключения, в отдельном месте программы.
 * ===================================================================== */
static void *g_landing_pad = NULL;

static LONG WINAPI div0_handler(EXCEPTION_POINTERS *ep) {
    if (ep->ExceptionRecord->ExceptionCode == EXCEPTION_INT_DIVIDE_BY_ZERO) {
        ep->ContextRecord->Rip = (DWORD64)(uintptr_t)g_landing_pad;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

__attribute__((noinline)) static int verdict_gate(int take_success_path) {
    g_landing_pad = take_success_path ? &&success : &&failure;

    volatile int zero = 0;
    volatile int dummy = 1;
    dummy = dummy / zero;   /* бросает EXCEPTION_INT_DIVIDE_BY_ZERO -> обработчик меняет RIP */

    if (dummy != 0) goto *g_landing_pad;   /* формально недостижимо без исключения */
    return -1;

success:
    return 1;
failure:
    return 0;
}

/* =====================================================================
 * Вспомогательные функции из базовой версии (без изменений по смыслу)
 * ===================================================================== */
static int generate_serial(char *out, size_t out_size) {
    if (out_size < SERIAL_LEN) return 0;
    strcpy(out, "KEY$");
    const char charset[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    for (size_t i = 0; i < 10; i++) out[4 + i] = charset[rand() % (sizeof(charset) - 1)];
    out[14] = '$';
    out[15] = '\0';
    return 1;
}

static int xor_crypt(char *data, size_t data_len, char *key, size_t key_len) {
    if (key_len == 0) return 0;
    for (size_t i = 0; i < data_len; i++) data[i] ^= key[i % key_len];
    return 1;
}

/* ===================================================================== */

int main(void) {
    AddVectoredExceptionHandler(1, div0_handler);

#ifdef CALIBRATE_CRC
    printf("CRC verify_fingerprint = 0x%08X\n",
           crc32_simple((const unsigned char *)(void *)verify_fingerprint, CRC_CHECK_LEN));
    return 0;
#endif

    srand((unsigned)time(NULL));

    char fpass[128];
    decrypt_str(FILE_PASSWORD, fpass, sizeof fpass);
    FILE *fp = fopen(fpass, "r");
    if (!fp) {
        char msg[128]; decrypt_str(MSG_NO_PASSWORD_FILE, msg, sizeof msg);
        printf(msg, fpass);
        return 1;
    }
    char input[128];
    if (!fgets(input, sizeof input, fp)) { fclose(fp); return 1; }
    fclose(fp);
    size_t len = strlen(input);
    while (len > 0 && (input[len - 1] == '\n' || input[len - 1] == '\r')) input[--len] = '\0';

    /* --- независимые проверки окружения и целостности --- */
    int tamper    = check_anti_debug() | check_anti_vm();
    int disasm_ok = (anti_disasm_probe() == 1);
    int decoy_hit = decoy_check(input);

    uint32_t fp_val = password_fingerprint(input);
    uint32_t obf     = run_self_modifying_stub(fp_val);
    int obf_ok        = verify_fingerprint(obf, 0x5A5A5892u);

    int crc_ok = crc_check();

    /* --- итоговый вердикт собирается из всех независимых сигналов --- */
    int success = obf_ok && crc_ok && disasm_ok && !tamper && !decoy_hit;

    int verdict = verdict_gate(success);

    if (verdict) {
        char serial[SERIAL_LEN];
        generate_serial(serial, sizeof serial);
        char fserial[128]; decrypt_str(FILE_SERIAL, fserial, sizeof fserial);
        FILE *sfp = fopen(fserial, "w");
        if (!sfp) { char m[128]; decrypt_str(MSG_NO_SERIAL, m, sizeof m); printf("%s", m); return 1; }
        fputs(serial, sfp);
        fclose(sfp);

        char secret[64]; decrypt_str(SECRET_MESSAGE, secret, sizeof secret);
        char key[32];    decrypt_str(XOR_KEY, key, sizeof key);
        size_t mlen = strlen(secret);
        xor_crypt(secret, mlen, key, strlen(key));

        char prefix[64]; decrypt_str(MSG_ENC_PREFIX, prefix, sizeof prefix);
        printf("%s", prefix);
        for (size_t i = 0; i < mlen; i++) printf("%02X ", (unsigned char)secret[i]);
        printf("\n");

        char fmsg[128]; decrypt_str(FILE_MESSAGE, fmsg, sizeof fmsg);
        FILE *mfp = fopen(fmsg, "w");
        if (mfp) {
            for (size_t i = 0; i < mlen; i++) fprintf(mfp, "%02X ", (unsigned char)secret[i]);
            fclose(mfp);
        }

        char ok[32]; decrypt_str(MSG_SUCCESS, ok, sizeof ok);
        printf("%s", ok);
    } else {
        char fail[64]; decrypt_str(MSG_FAIL, fail, sizeof fail);
        printf("%s", fail);
    }
    return 0;
}
