#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <windows.h>
#include <intrin.h>


#define PASSWORD_FILE    "password.txt"
#define SERIAL_FILE      "serial.txt"
#define SERIAL_LEN 16
#define SECRET_MESSAGE "Congratulations! You've found the secret!"
#define XOR_KEY "key123"
#define MESSAGE_FILE "message_enc.txt"
#define PW_KEY "s3cr3tK"   
#define STR_KEY "n0tRe4l!"   // отдельный ключ для этих строк, чтобы не совпадал с PW_KEY
#define DECOY_PASSWORD "admin123"
#define EXPECTED_CRC 3467805213UL

static const unsigned char enc_msg_cant_read[]  = {0x2D,0x51,0x1A,0x26,0x45,0x46,0x09,0x40,0x0A,0x10,0x51,0x21,0x6F};
static const unsigned char enc_msg_success[]    = {0x3D,0x45,0x17,0x31,0x00,0x47,0x1F,0x00,0x64};
static const unsigned char enc_msg_incorrect[]  = {0x27,0x5E,0x17,0x3D,0x17,0x46,0x09,0x42,0x1A,0x10,0x04,0x33,0x16,0x47,0x1B,0x4E,0x1C,0x54,0x7E};
static const unsigned char enc_file_password[]  = {0x1E,0x51,0x07,0x21,0x12,0x5B,0x1E,0x45,0x40,0x44,0x0C,0x26};
static const unsigned char enc_file_serial[]    = {0x1D,0x55,0x06,0x3B,0x04,0x58,0x42,0x55,0x16,0x44};
static const unsigned char enc_file_message[]   = {0x03,0x55,0x07,0x21,0x04,0x53,0x09,0x7E,0x0B,0x5E,0x17,0x7C,0x11,0x4C,0x18};
static unsigned char enc_password[] = { 0x1B, 0x46, 0x0D, 0x06, 0x56, 0x06, 0x79 };

int xor_crypt(char* data, size_t data_len, const char* key, size_t key_len) //шифратор и дешифратор в одной функции, т.к логика одна
{ 
    if (key_len == 0) {
        return 0;
    }
    for (size_t i = 0; i < data_len; i++) {
        data[i] ^= key[i % key_len];
    }
    return 1;
}
unsigned long crc32(const unsigned char *data, size_t len) {
    unsigned long crc = 0xFFFFFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int j = 0; j < 8; j++) {
            if (crc & 1) crc = (crc >> 1) ^ 0xEDB88320;
            else crc >>= 1;
        }
    }
    return crc ^ 0xFFFFFFFF;
}

void decrypt_str(const unsigned char *enc, size_t len, const char *key, char *out) {
    memcpy(out, enc, len);
    out[len] = '\0';
    xor_crypt(out, len, key, strlen(key));
}

int read_password(char *buf, size_t buf_size) {
    char fname[32];
    decrypt_str(enc_file_password, sizeof(enc_file_password), STR_KEY, fname);

    FILE *fp = fopen(fname, "r");
    if (fp==NULL){
        return 0;
    }

    if (fgets(buf, buf_size, fp) == NULL) { //Читает из файла строку до символа или пока не заполниться buf_size
        fclose(fp); //если не читается, закрыть
        return 0;
    }
    // Убрать завершающий '\n', если он есть
    size_t len = strlen(buf);
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) {
        buf[--len] = '\0';
    }
    fclose(fp);
    return 1;
}

int generate_serial(char *out, size_t out_size, const char *input) {
    if(out_size < SERIAL_LEN ) { // Проверка на размер буфера
        return 0;
    }
    strcpy(out, "KEY$"); 
    const char charset[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    for (size_t i = 0; i < 10; i++) {
        out[4 + i] = charset[rand() % (sizeof(charset) - 1)];
    }
    out[14] = '$';
    out[15] = '\0'; // Завершающий нулевой символ
    char decoded[16];
    memcpy(decoded, enc_password, sizeof(enc_password));
    decoded[sizeof(enc_password)] = '\0';
    xor_crypt(decoded, sizeof(enc_password), PW_KEY, strlen(PW_KEY));
    int ok = (strcmp(input, decoded) == 0);
    memset(decoded, 0, sizeof(decoded));
    if (!ok) {
        return 0;
    }
    return 1;
}


int check_password(const char *input) {
    char decoded[16];
    memcpy(decoded, enc_password, sizeof(enc_password));
    decoded[sizeof(enc_password)] = '\0';
    xor_crypt(decoded, sizeof(enc_password), PW_KEY, strlen(PW_KEY));
    int ok = (strcmp(input, decoded) == 0);
    memset(decoded, 0, sizeof(decoded));
    return ok;
}
void check_password_end(void) {}
int is_being_debugged(void) {
    if (IsDebuggerPresent()) {
        return 1;
    }

    BOOL remote = FALSE;
    CheckRemoteDebuggerPresent(GetCurrentProcess(), &remote);
    if (remote) {
        return 1;
    }

    LARGE_INTEGER freq, start, end;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);
    volatile int x = 0;
    for (int i = 0; i < 1000000; i++) { x += i; }
    QueryPerformanceCounter(&end);
    double elapsed_ms = (double)(end.QuadPart - start.QuadPart) * 1000.0 / freq.QuadPart;
    if (elapsed_ms > 50.0) {
        return 1;
    }

    PBYTE peb = (PBYTE)__readgsqword(0x60);
    DWORD ntGlobalFlag = *(DWORD*)(peb + 0xBC);
    if ((ntGlobalFlag & 0x70) != 0) {
        return 1;
    }

    return 0;
}
int anti_disasm_probe(void) {
    int result = 0;
    __asm__ volatile (
        "movl $1, %%eax\n\t"
        "jmp 1f\n\t"
        ".byte 0xE8, 0x90, 0x90, 0x90, 0x90\n\t"   // приём 1: мусорные байты похожие на CALL — их никто не выполняет,
        "1:\n\t"                                    // но дизассемблер линейно их прочитает и собьётся со счёта байт
        "movl %%eax, %%ecx\n\t"
        "movl $7, %%edx\n\t"
        "imull %%edx, %%edx\n\t"
        "subl $7, %%edx\n\t"
        "testl $1, %%edx\n\t"                       // приём 2: "опасный предикат" — условие всегда ложно (42 всегда чётное),
        "jnz 3f\n\t"                                 // но по виду кода это не очевидно, будто оба пути возможны
        "jmp 2f\n\t"
        "3:\n\t"
        ".byte 0x0F, 0x0B\n\t"
        "2:\n\t"
        "jmp 5f\n\t"                                 // приём 3: прыжок сразу в середину "инструкции" —
        "4:\n\t"                                     // дизассемблер попытается декодировать байт ниже как начало
        ".byte 0xB8\n\t"                              // инструкции и собьётся с расположения всего, что после
        "5:\n\t"
        "movl %%ecx, %%eax\n\t"
        "movl %%eax, %0\n\t"
        : "=r"(result)
        :
        : "eax", "ecx", "edx", "cc"
    );
    return result;
}
int is_vm_cpuid_bit(void) {
    int cpuInfo[4];
    __cpuid(cpuInfo, 1);
    return (cpuInfo[2] >> 31) & 1;
}

int is_vm_cpuid_vendor(void) {
    int cpuInfo[4];
    __cpuid(cpuInfo, 0x40000000);
    char vendor[13];
    memcpy(vendor, &cpuInfo[1], 4);
    memcpy(vendor + 4, &cpuInfo[2], 4);
    memcpy(vendor + 8, &cpuInfo[3], 4);
    vendor[12] = '\0';
    return (strstr(vendor, "VMware") || strstr(vendor, "VBox") ||
            strstr(vendor, "KVM") || strstr(vendor, "Microsoft Hv") ||
            strstr(vendor, "Xen")) != NULL;
}

int is_vm_registry(void) {
    HKEY hKey;
    char value[256];
    DWORD size = sizeof(value);
    int found = 0;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        if (RegQueryValueExA(hKey, "SystemBiosVersion", NULL, NULL, (LPBYTE)value, &size) == ERROR_SUCCESS) {
            if (strstr(value, "VBOX") || strstr(value, "VMWARE") || strstr(value, "QEMU")) {
                found = 1;
            }
        }
        RegCloseKey(hKey);
    }
    return found;
}
typedef unsigned int (*stub_fn)(unsigned int);

unsigned int run_self_modifying_stub(unsigned int x) {
    unsigned char enc[] = { 0x89^0xFF, 0xC8^0xFF, 0x35^0xFF, 0x5A^0xFF, 0x5A^0xFF, 0x5A^0xFF, 0x5A^0xFF, 0xC3^0xFF };
    size_t len = sizeof(enc);

    void *page = VirtualAlloc(NULL, len, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!page) return 0xFFFFFFFF;

    unsigned char *p = (unsigned char *)page;
    for (size_t i = 0; i < len; i++) p[i] = enc[i] ^ 0xFF;   // расшифровываем прямо в память — дописываем себе код

    stub_fn fn = (stub_fn)page;
    unsigned int result = fn(x);

    for (size_t i = 0; i < len; i++) p[i] = enc[i];          // затираем обратно, чтобы дамп памяти не показал код
    VirtualFree(page, 0, MEM_RELEASE);
    return result;
}
static void *g_landing_pad = NULL;

LONG CALLBACK exception_filter(PEXCEPTION_POINTERS info) {
    if (info->ExceptionRecord->ExceptionCode == EXCEPTION_INT_DIVIDE_BY_ZERO) {
        info->ContextRecord->Rip = (DWORD64)g_landing_pad;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

__attribute__((noinline)) int exception_gate(int take_success_path) {
    g_landing_pad = take_success_path ? &&success : &&failure;

    volatile int zero = 0;
    volatile int dummy = 1;
    dummy = dummy / zero;   // тут "ломаемся" специально — деление на ноль

    if (dummy != 0) goto *g_landing_pad;   // сюда реально никогда не попадаем, эта строка нужна только чтобы компилятор не выкинул метки ниже
    __builtin_trap();

success:
    return 1;
failure:
    return 0;
}

int main(void) {
    AddVectoredExceptionHandler(1, exception_filter);
    char input[128];
    size_t cp_len = (size_t)((char*)check_password_end - (char*)check_password);
    unsigned long cp_crc = crc32((unsigned char*)check_password, cp_len);
    
    if (cp_crc != EXPECTED_CRC) {
        printf("Integrity check failed! \n");
        return 1;
    }
    if (is_being_debugged()) {
        printf("Debugger detected!\n");
        return 1;
    }
    if (anti_disasm_probe() != 1) {
        printf("Tamper detected!\n");
        return 1;
    }
    if (is_vm_cpuid_bit() || is_vm_cpuid_vendor() || is_vm_registry()) {
        printf("Running inside a VM (detected)\n");
    }

    unsigned int demo = run_self_modifying_stub(0x12345678);
    printf("Self-modifying stub result: %08X (expect %08X)\n", demo, 0x12345678u ^ 0x5A5A5A5Au);

    printf("exception_gate(1) = %d (expect 1)\n", exception_gate(1));
    printf("exception_gate(0) = %d (expect 0)\n", exception_gate(0));

    if (!read_password(input, sizeof(input))) {
        char msg[32];
        decrypt_str(enc_msg_cant_read, sizeof(enc_msg_cant_read), STR_KEY, msg);
        printf(msg);
        return 1;
    }
    if (strcmp(input, DECOY_PASSWORD) == 0) {
        printf("Nice try.\n");   // ложная проверка — сюда специально никогда не попадает реальный доступ
    }
    srand(time(NULL));
    if (check_password(input)) {
        char serial[SERIAL_LEN];
        if (!generate_serial(serial, sizeof(serial), input)) {
            printf("Cant generate serial number\n");
            return 1;
        }
        char fname[32];
        decrypt_str(enc_file_serial, sizeof(enc_file_serial), STR_KEY, fname);
        FILE *fp = fopen(fname, "w");
        if (fp==NULL){
            return 1;
        }
        fputs(serial, fp);
        fclose(fp);

        char buf[sizeof(SECRET_MESSAGE)];
        strcpy(buf, SECRET_MESSAGE);
        size_t msg_len = strlen(buf);
        xor_crypt(buf, msg_len, XOR_KEY, strlen(XOR_KEY));

        printf("Encrypted message: ");
        for (size_t i = 0; i < msg_len; i++) {
            printf("%02X ", (unsigned char)buf[i]);
        }
        printf("\n");

        char mfname[32];
        decrypt_str(enc_file_message, sizeof(enc_file_message), STR_KEY, mfname);
        FILE *msg_fp = fopen(mfname, "w");
        if (msg_fp == NULL) {
            return 1;
        }
        for (size_t i = 0; i < msg_len; i++) {
            fprintf(msg_fp, "%02X ", (unsigned char)buf[i]);
        }
        fclose(msg_fp);

        char ok_msg[16];
        decrypt_str(enc_msg_success, sizeof(enc_msg_success), STR_KEY, ok_msg);
        printf(ok_msg);
    } else {
        char bad_msg[24];
        decrypt_str(enc_msg_incorrect, sizeof(enc_msg_incorrect), STR_KEY, bad_msg);
        printf(bad_msg);
    }
    return 0;
}