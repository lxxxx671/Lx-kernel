// ============================================================================
// Lx-kernel v1.0 - Monolithic x86 Operating System Kernel (Part 1 of 2)
// ============================================================================

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

// ============================================================================
// РАЗДЕЛ 1: АППАРАТНЫЙ ВВОД-ВЫВОД (ПОРТЫ ПРОЦЕССОРА x86)
// ============================================================================

static inline void outb(uint16_t port, uint8_t val) {
    asm volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    asm volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void io_wait(void) {
    outb(0x80, 0);
}

// ============================================================================
// РАЗДЕЛ 2: ВСТРОЕННАЯ БИБЛИОТЕКА ПАМЯТИ И СТРОК (LIBK)
// ============================================================================

void* memset(void* ptr, int value, size_t num) {
    unsigned char* p = (unsigned char*)ptr;
    for (size_t i = 0; i < num; i++) {
        p[i] = (unsigned char)value;
    }
    return ptr;
}

void* memcpy(void* dest, const void* src, size_t num) {
    unsigned char* d = (unsigned char*)dest;
    const unsigned char* s = (const unsigned char*)src;
    for (size_t i = 0; i < num; i++) {
        d[i] = s[i];
    }
    return dest;
}

size_t strlen(const char* str) {
    size_t len = 0;
    while (str[len] != '\0') {
        len++;
    }
    return len;
}

int strcmp(const char* s1, const char* s2) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return *(const unsigned char*)s1 - *(const unsigned char*)s2;
}

int strncmp(const char* s1, const char* s2, size_t n) {
    while (n && *s1 && (*s1 == *s2)) {
        ++s1;
        ++s2;
        --n;
    }
    if (n == 0) return 0;
    return (*(unsigned char*)s1 - *(unsigned char*)s2);
}

char* strcpy(char* dest, const char* src) {
    char* save = dest;
    while ((*dest++ = *src++));
    return save;
}

int atoi(const char* str) {
    int res = 0;
    int sign = 1;
    int i = 0;
    while (str[i] == ' ') i++;
    if (str[i] == '-') {
        sign = -1;
        i++;
    } else if (str[i] == '+') {
        i++;
    }
    while (str[i] >= '0' && str[i] <= '9') {
        res = res * 10 + (str[i] - '0');
        i++;
    }
    return sign * res;
}

void itoa(int value, char* str, int base) {
    char* ptr;
    char* low;
    if (base < 2 || base > 36) {
        *str = '\0';
        return;
    }
    ptr = str;
    if (value < 0 && base == 10) {
        *ptr++ = '-';
    }
    low = ptr;
    do {
        int mod = value % base;
        if (mod < 0) mod = -mod;
        *ptr++ = "0123456789abcdefghijklmnopqrstuvwxyz"[mod];
        value /= base;
    } while (value);
    *ptr-- = '\0';
    while (low < ptr) {
        char tmp = *low;
        *low++ = *ptr;
        *ptr-- = tmp;
    }
}

void utoa_hex(uint32_t value, char* str) {
    const char* digits = "0123456789ABCDEF";
    str[0] = '0';
    str[1] = 'x';
    for (int i = 0; i < 8; i++) {
        uint8_t nibble = (value >> ((7 - i) * 4)) & 0xF;
        str[2 + i] = digits[nibble];
    }
    str[10] = '\0';
}

// ============================================================================
// РАЗДЕЛ 3: МЕНЕДЖЕР ПАМЯТИ КУЧИ (HEAP ALLOCATOR - KMALLOC / KFREE)
// ============================================================================

#define HEAP_START 0x100000   // Куча начинается с 1 МБ
#define HEAP_SIZE  0x400000   // Размер кучи: 4 МБ

struct MemoryBlock {
    size_t size;
    bool is_free;
    MemoryBlock* next;
};

class HeapManager {
private:
    MemoryBlock* head;
    size_t total_allocated;

public:
    void init() {
        head = (MemoryBlock*)HEAP_START;
        head->size = HEAP_SIZE - sizeof(MemoryBlock);
        head->is_free = true;
        head->next = nullptr;
        total_allocated = 0;
    }

    void* allocate(size_t size) {
        if (size == 0) return nullptr;
        size = (size + 3) & ~3;

        MemoryBlock* current = head;
        while (current != nullptr) {
            if (current->is_free && current->size >= size) {
                if (current->size > size + sizeof(MemoryBlock) + 16) {
                    MemoryBlock* new_block = (MemoryBlock*)((uint8_t*)current + sizeof(MemoryBlock) + size);
                    new_block->size = current->size - size - sizeof(MemoryBlock);
                    new_block->is_free = true;
                    new_block->next = current->next;

                    current->size = size;
                    current->next = new_block;
                }
                current->is_free = false;
                total_allocated += current->size;
                return (void*)((uint8_t*)current + sizeof(MemoryBlock));
            }
            current = current->next;
        }
        return nullptr;
    }

    void free(void* ptr) {
        if (ptr == nullptr) return;
        MemoryBlock* block = (MemoryBlock*)((uint8_t*)ptr - sizeof(MemoryBlock));
        if (!block->is_free) {
            block->is_free = true;
            total_allocated -= block->size;
            coalesce();
        }
    }

    void coalesce() {
        MemoryBlock* current = head;
        while (current != nullptr && current->next != nullptr) {
            if (current->is_free && current->next->is_free) {
                current->size += sizeof(MemoryBlock) + current->next->size;
                current->next = current->next->next;
            } else {
                current = current->next;
            }
        }
    }

    size_t get_used_memory() const { return total_allocated; }
    size_t get_total_memory() const { return HEAP_SIZE; }
};

HeapManager kheap;

// ============================================================================
// РАЗДЕЛ 4: ДРАЙВЕР ВИДЕОПАМЯТИ VGA (ТЕКСТОВЫЙ РЕЖИМ 80x25)
// ============================================================================

enum VgaColor {
    COLOR_BLACK = 0,
    COLOR_BLUE = 1,
    COLOR_GREEN = 2,
    COLOR_CYAN = 3,
    COLOR_RED = 4,
    COLOR_MAGENTA = 5,
    COLOR_BROWN = 6,
    COLOR_LIGHT_GREY = 7,
    COLOR_DARK_GREY = 8,
    COLOR_LIGHT_BLUE = 9,
    COLOR_LIGHT_GREEN = 10,
    COLOR_LIGHT_CYAN = 11,
    COLOR_LIGHT_RED = 12,
    COLOR_LIGHT_MAGENTA = 13,
    COLOR_YELLOW = 14,
    COLOR_WHITE = 15,
};

class VgaDriver {
private:
    static const size_t WIDTH = 80;
    static const size_t HEIGHT = 25;
    uint16_t* const VIDEO_MEM = (uint16_t*)0xB8000;

    size_t row;
    size_t col;
    uint8_t current_color;

    uint8_t make_color(VgaColor fg, VgaColor bg) {
        return fg | (bg << 4);
    }

    uint16_t make_entry(char c, uint8_t color) {
        return (uint16_t)c | ((uint16_t)color << 8);
    }

    void update_hardware_cursor() {
        uint16_t pos = row * WIDTH + col;
        outb(0x3D4, 0x0F);
        outb(0x3D5, (uint8_t)(pos & 0xFF));
        outb(0x3D4, 0x0E);
        outb(0x3D5, (uint8_t)((pos >> 8) & 0xFF));
    }

    void scroll_up() {
        for (size_t y = 1; y < HEIGHT - 1; y++) {
            for (size_t x = 0; x < WIDTH; x++) {
                VIDEO_MEM[y * WIDTH + x] = VIDEO_MEM[(y + 1) * WIDTH + x];
            }
        }
        for (size_t x = 0; x < WIDTH; x++) {
            VIDEO_MEM[(HEIGHT - 1) * WIDTH + x] = make_entry(' ', current_color);
        }
        row = HEIGHT - 1;
    }

public:
    void init() {
        current_color = make_color(COLOR_LIGHT_GREY, COLOR_BLACK);
        clear();
    }

    void clear() {
        for (size_t y = 1; y < HEIGHT; y++) {
            for (size_t x = 0; x < WIDTH; x++) {
                VIDEO_MEM[y * WIDTH + x] = make_entry(' ', current_color);
            }
        }
        row = 1;
        col = 0;
        update_hardware_cursor();
    }

    void set_color(VgaColor fg, VgaColor bg = COLOR_BLACK) {
        current_color = make_color(fg, bg);
    }

    void draw_top_bar(const char* left_text, const char* right_text) {
        uint8_t bar_color = make_color(COLOR_WHITE, COLOR_BLUE);
        for (size_t x = 0; x < WIDTH; x++) {
            VIDEO_MEM[x] = make_entry(' ', bar_color);
        }
        for (size_t i = 0; left_text[i] != '\0' && i < WIDTH; i++) {
            VIDEO_MEM[i + 1] = make_entry(left_text[i], bar_color);
        }
        size_t rlen = strlen(right_text);
        if (rlen < WIDTH - 2) {
            size_t start_x = WIDTH - rlen - 1;
            for (size_t i = 0; i < rlen; i++) {
                VIDEO_MEM[start_x + i] = make_entry(right_text[i], bar_color);
            }
        }
    }

    void putchar(char c) {
        if (c == '\n') {
            col = 0;
            row++;
            if (row >= HEIGHT) scroll_up();
            update_hardware_cursor();
            return;
        }
        if (c == '\b') {
            if (col > 0) {
                col--;
                VIDEO_MEM[row * WIDTH + col] = make_entry(' ', current_color);
                update_hardware_cursor();
            }
            return;
        }
        if (c == '\t') {
            for (int i = 0; i < 4; i++) putchar(' ');
            return;
        }

        VIDEO_MEM[row * WIDTH + col] = make_entry(c, current_color);
        col++;
        if (col >= WIDTH) {
            col = 0;
            row++;
            if (row >= HEIGHT) scroll_up();
        }
        update_hardware_cursor();
    }

    void print(const char* str) {
        for (size_t i = 0; str[i] != '\0'; i++) {
            putchar(str[i]);
        }
    }

    void println(const char* str) {
        print(str);
        putchar('\n');
    }

    void print_int(int num) {
        char buf[32];
        itoa(num, buf, 10);
        print(buf);
    }

    void print_hex(uint32_t num) {
        char buf[16];
        utoa_hex(num, buf);
        print(buf);
    }
};
VgaDriver console;
    void cmd_calc(const char* args) {
        char num1_str[32];
        char num2_str[32];
        memset(num1_str, 0, 32);
        memset(num2_str, 0, 32);
        char op = 0;

        int i = 0, j = 0;
        while (args[i] == ' ') i++;
        while (args[i] != ' ' && args[i] != '\0' && j < 31) {
            num1_str[j++] = args[i++];
        }
        while (args[i] == ' ') i++;
        op = args[i++];
        while (args[i] == ' ') i++;
        j = 0;
        while (args[i] != ' ' && args[i] != '\0' && j < 31) {
            num2_str[j++] = args[i++];
        }

        if (op == 0 || strlen(num1_str) == 0 || strlen(num2_str) == 0) {
            console.set_color(COLOR_LIGHT_RED);
            console.println("Usage: calc a op b (example: calc 12 * 8)");
            return;
        }

        int a = atoi(num1_str);
        int b = atoi(num2_str);
        int res = 0;

        if (op == '+') res = a + b;
        else if (op == '-') res = a - b;
        else if (op == '*') res = a * b;
        else if (op == '/') {
            if (b == 0) {
                console.set_color(COLOR_LIGHT_RED);
                console.println("Error: Division by zero!");
                return;
            }
            res = a / b;
        } else {
            console.set_color(COLOR_LIGHT_RED);
            console.println("Unknown operator. Use +, -, * or /");
            return;
        }

        console.set_color(COLOR_LIGHT_GREEN);
        console.print("Result: ");
        console.print_int(res);
        console.println("");
    }

    void cmd_write(const char* args) {
        char filename[MAX_FILENAME];
        memset(filename, 0, MAX_FILENAME);
        int i = 0, j = 0;
        while (args[i] == ' ') i++;
        while (args[i] != ' ' && args[i] != '\0' && j < MAX_FILENAME - 1) {
            filename[j++] = args[i++];
        }
        while (args[i] == ' ') i++;

        if (strlen(filename) == 0) {
            console.set_color(COLOR_LIGHT_RED);
            console.println("Usage: write filename text");
            return;
        }

        if (fs.create_file(filename, &args[i])) {
            console.set_color(COLOR_LIGHT_GREEN);
            console.print("File saved: ");
            console.println(filename);
        } else {
            console.set_color(COLOR_LIGHT_RED);
            console.println("Error: Could not create file.");
        }
    }

    void cmd_game() {
        int secret = (next_random() % 50) + 1;
        int attempts = 0;
        char guess_buf[32];

        console.set_color(COLOR_LIGHT_MAGENTA);
        console.println("\n=== KERNEL MINI-GAME: GUESS THE NUMBER (1..50) ===");
        console.set_color(COLOR_WHITE);
        console.println("Type a number and press Enter (or 'exit' to quit):");

        while (true) {
            console.set_color(COLOR_YELLOW);
            console.print("Your guess> ");
            console.set_color(COLOR_WHITE);
            keyboard.readline(guess_buf, sizeof(guess_buf));

            if (strcmp(guess_buf, "exit") == 0) {
                console.println("Game aborted.");
                return;
            }

            int guess = atoi(guess_buf);
            attempts++;

            if (guess < secret) {
                console.set_color(COLOR_LIGHT_CYAN);
                console.println("Too low! Try higher.");
            } else if (guess > secret) {
                console.set_color(COLOR_LIGHT_CYAN);
                console.println("Too high! Try lower.");
            } else {
                console.set_color(COLOR_LIGHT_GREEN);
                console.print("VICTORY! You guessed ");
                console.print_int(secret);
                console.print(" in ");
                console.print_int(attempts);
                console.println(" attempts!\n");
                return;
            }
        }
    }
