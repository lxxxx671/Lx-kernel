
// ============================================================================
// Lx-kernel v3.0 - Monolithic x86 Operating System Kernel (IDT + PIT + PMM + Tasks)
// ============================================================================

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

extern "C" void switch_task(uint32_t** old_esp, uint32_t* new_esp);

// ============================================================================
// 1. АППАРАТНЫЙ ВВОД-ВЫВОД (ПОРТЫ ПРОЦЕССОРА x86)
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
// 2. СТАНДАРТНАЯ БИБЛИОТЕКА ЯДРА (LIBK)
// ============================================================================

void* memset(void* ptr, int value, size_t num) {
    unsigned char* p = (unsigned char*)ptr;
    for (size_t i = 0; i < num; i++) p[i] = (unsigned char)value;
    return ptr;
}

void* memcpy(void* dest, const void* src, size_t num) {
    unsigned char* d = (unsigned char*)dest;
    const unsigned char* s = (const unsigned char*)src;
    for (size_t i = 0; i < num; i++) d[i] = s[i];
    return dest;
}

size_t strlen(const char* str) {
    size_t len = 0;
    while (str[len] != '\0') len++;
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

char* strncpy(char* dest, const char* src, size_t n) {
    size_t i;
    for (i = 0; i < n && src[i] != '\0'; i++) dest[i] = src[i];
    for (; i < n; i++) dest[i] = '\0';
    return dest;
}

int atoi(const char* str) {
    int res = 0, sign = 1, i = 0;
    while (str[i] == ' ') i++;
    if (str[i] == '-') { sign = -1; i++; }
    else if (str[i] == '+') i++;
    while (str[i] >= '0' && str[i] <= '9') {
        res = res * 10 + (str[i] - '0');
        i++;
    }
    return sign * res;
}

void itoa(int value, char* str, int base) {
    if (base < 2 || base > 36) { *str = '\0'; return; }
    char* ptr = str;
    if (value < 0 && base == 10) *ptr++ = '-';
    char* low = ptr;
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
    str[0] = '0'; str[1] = 'x';
    for (int i = 0; i < 8; i++) {
        str[2 + i] = digits[(value >> ((7 - i) * 4)) & 0xF];
    }
    str[10] = '\0';
}

// ============================================================================
// 3. ДРАЙВЕР ВИДЕОПАМЯТИ VGA (80x25)
// ============================================================================

enum VgaColor {
    COLOR_BLACK = 0, COLOR_BLUE = 1, COLOR_GREEN = 2, COLOR_CYAN = 3,
    COLOR_RED = 4, COLOR_MAGENTA = 5, COLOR_BROWN = 6, COLOR_LIGHT_GREY = 7,
    COLOR_DARK_GREY = 8, COLOR_LIGHT_BLUE = 9, COLOR_LIGHT_GREEN = 10,
    COLOR_LIGHT_CYAN = 11, COLOR_LIGHT_RED = 12, COLOR_LIGHT_MAGENTA = 13,
    COLOR_YELLOW = 14, COLOR_WHITE = 15,
};

class VgaDriver {
private:
    static const size_t WIDTH = 80;
    static const size_t HEIGHT = 25;
    uint16_t* const VIDEO_MEM = (uint16_t*)0xB8000;
    size_t row, col;
    uint8_t current_color;

    uint8_t make_color(VgaColor fg, VgaColor bg) { return fg | (bg << 4); }
    uint16_t make_entry(char c, uint8_t color) { return (uint16_t)c | ((uint16_t)color << 8); }

    void update_cursor() {
        uint16_t pos = row * WIDTH + col;
        outb(0x3D4, 0x0F); outb(0x3D5, (uint8_t)(pos & 0xFF));
        outb(0x3D4, 0x0E); outb(0x3D5, (uint8_t)((pos >> 8) & 0xFF));
    }

    void scroll_up() {
        for (size_t y = 1; y < HEIGHT - 1; y++)
            for (size_t x = 0; x < WIDTH; x++)
                VIDEO_MEM[y * WIDTH + x] = VIDEO_MEM[(y + 1) * WIDTH + x];
        for (size_t x = 0; x < WIDTH; x++)
            VIDEO_MEM[(HEIGHT - 1) * WIDTH + x] = make_entry(' ', current_color);
        row = HEIGHT - 1;
    }

public:
    void init() { current_color = make_color(COLOR_LIGHT_GREY, COLOR_BLACK); clear(); }

    void clear() {
        for (size_t y = 1; y < HEIGHT; y++)
            for (size_t x = 0; x < WIDTH; x++)
                VIDEO_MEM[y * WIDTH + x] = make_entry(' ', current_color);
        row = 1; col = 0;
        update_cursor();
    }

    void set_color(VgaColor fg, VgaColor bg = COLOR_BLACK) { current_color = make_color(fg, bg); }

    void draw_top_bar(const char* left, const char* right) {
        uint8_t bar = make_color(COLOR_WHITE, COLOR_BLUE);
        for (size_t x = 0; x < WIDTH; x++) VIDEO_MEM[x] = make_entry(' ', bar);
        for (size_t i = 0; left[i] && i < WIDTH; i++) VIDEO_MEM[i + 1] = make_entry(left[i], bar);
        size_t rlen = strlen(right);
        if (rlen < WIDTH - 2) {
            size_t sx = WIDTH - rlen - 1;
            for (size_t i = 0; i < rlen; i++) VIDEO_MEM[sx + i] = make_entry(right[i], bar);
        }
    }

    void putchar(char c) {
        if (c == '\n') { col = 0; if (++row >= HEIGHT) scroll_up(); update_cursor(); return; }
        if (c == '\b') { if (col > 0) { col--; VIDEO_MEM[row * WIDTH + col] = make_entry(' ', current_color); update_cursor(); } return; }
        VIDEO_MEM[row * WIDTH + col] = make_entry(c, current_color);
        if (++col >= WIDTH) { col = 0; if (++row >= HEIGHT) scroll_up(); }
        update_cursor();
    }

    void print(const char* str) { for (size_t i = 0; str[i]; i++) putchar(str[i]); }
    void println(const char* str) { print(str); putchar('\n'); }
    void print_int(int num) { char b[32]; itoa(num, b, 10); print(b); }
    void print_hex(uint32_t num) { char b[16]; utoa_hex(num, b); print(b); }
};

VgaDriver console;

// ============================================================================
// 4. ФИЗИЧЕСКИЙ МЕНЕДЖЕР ПАМЯТИ (PMM - БИТОВАЯ КАРТА СТРАНИЦ ПО 4 КБ + E820)
// ============================================================================

#define PAGE_SIZE 4096
#define MAX_PAGES 32768 // 128 MB физической памяти (32768 * 4 KB)

struct E820Entry {
    uint64_t base;
    uint64_t length;
    uint32_t type;
    uint32_t acpi;
} __attribute__((packed));

class PhysicalMemoryManager {
private:
    uint32_t bitmap[MAX_PAGES / 32];
    uint32_t total_pages;
    uint32_t used_pages;

    void set_bit(uint32_t bit) { bitmap[bit / 32] |= (1 << (bit % 32)); }
    void clear_bit(uint32_t bit) { bitmap[bit / 32] &= ~(1 << (bit % 32)); }
    bool test_bit(uint32_t bit) { return bitmap[bit / 32] & (1 << (bit % 32)); }

public:
    void init(uint32_t mem_kb) {
        total_pages = (mem_kb * 1024) / PAGE_SIZE;
        if (total_pages > MAX_PAGES) total_pages = MAX_PAGES;
        used_pages = total_pages;
        memset(bitmap, 0xFF, sizeof(bitmap));

        // Открываем свободную память начиная с 2 МБ (первые 2 МБ заняты BIOS, ядром и стеками)
        uint32_t free_start_page = (0x200000) / PAGE_SIZE;
        for (uint32_t p = free_start_page; p < total_pages; p++) {
            clear_bit(p);
            used_pages--;
        }
    }

    void* alloc_page() {
        for (uint32_t i = 0; i < total_pages / 32; i++) {
            if (bitmap[i] != 0xFFFFFFFF) {
                for (int j = 0; j < 32; j++) {
                    uint32_t bit = 1 << j;
                    if (!(bitmap[i] & bit)) {
                        uint32_t page_idx = i * 32 + j;
                        if (page_idx >= total_pages) return nullptr;
                        set_bit(page_idx);
                        used_pages++;
                        return (void*)(page_idx * PAGE_SIZE);
                    }
                }
            }
        }
        return nullptr;
    }

    void free_page(void* addr) {
        uint32_t page_idx = (uint32_t)addr / PAGE_SIZE;
        if (page_idx < total_pages && test_bit(page_idx)) {
            clear_bit(page_idx);
            used_pages--;
        }
    }

    uint32_t get_free_kb() const { return (total_pages - used_pages) * 4; }
    uint32_t get_used_kb() const { return used_pages * 4; }
    uint32_t get_total_kb() const { return total_pages * 4; }
};

PhysicalMemoryManager pmm;

// ============================================================================
// 5. КУЧА ЯДРА (KERNEL HEAP - KMALLOC / KFREE)
// ============================================================================

#define HEAP_START 0x100000
#define HEAP_SIZE  0x100000

struct MemoryBlock {
    size_t size;
    bool is_free;
    MemoryBlock* next;
};

class HeapManager {
private:
    MemoryBlock* head;
    size_t allocated;

public:
    void init() {
        head = (MemoryBlock*)HEAP_START;
        head->size = HEAP_SIZE - sizeof(MemoryBlock);
        head->is_free = true;
        head->next = nullptr;
        allocated = 0;
    }

    void* allocate(size_t size) {
        if (!size) return nullptr;
        size = (size + 3) & ~3;
        MemoryBlock* curr = head;
        while (curr) {
            if (curr->is_free && curr->size >= size) {
                if (curr->size > size + sizeof(MemoryBlock) + 16) {
Используйте код с осторожностью.
MemoryBlock* nb = (MemoryBlock*)((uint8_t*)curr + sizeof(MemoryBlock) + size);
nb->size = curr->size - size - sizeof(MemoryBlock);
nb->is_free = true;
nb->next = curr->next;
curr->size = size;
curr->next = nb;
}
curr->is_free = false;
allocated += curr->size;
return (void*)((uint8_t*)curr + sizeof(MemoryBlock));
}
curr = curr->next;
}
return nullptr;
}
void free(void* ptr) {
if (!ptr) return;
MemoryBlock* b = (MemoryBlock*)((uint8_t*)ptr - sizeof(MemoryBlock));
if (!b->is_free) {
b->is_free = true;
allocated -= b->size;
MemoryBlock* c = head;
while (c && c->next) {
if (c->is_free && c->next->is_free) {
c->size += sizeof(MemoryBlock) + c->next->size;
c->next = c->next->next;
} else c = c->next;
}
}
}
size_t used() const { return allocated; }
};
HeapManager kheap;
// ============================================================================
// 6. ТАБЛИЦА ПРЕРЫВАНИЙ (IDT) И АППАРАТНЫЙ ТАЙМЕР (PIT 100 Гц)
// ============================================================================
struct IdtEntry {
uint16_t base_low;
uint16_t sel;
uint8_t always0;
uint8_t flags;
uint16_t base_high;
} attribute((packed));
struct IdtPtr {
uint16_t limit;
uint32_t base;
} attribute((packed));
IdtEntry idt[256];
IdtPtr idtp;
volatile uint32_t system_ticks = 0;
void idt_set_gate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags) {
idt[num].base_low = (base & 0xFFFF);
idt[num].base_high = (base >> 16) & 0xFFFF;
idt[num].sel = sel;
idt[num].always0 = 0;
idt[num].flags = flags;
}
extern "C" void timer_irq_handler_c() {
system_ticks++;
outb(0x20, 0x20); // EOI контроллеру прерываний PIC
}
extern "C" void default_isr_c() {
outb(0x20, 0x20);
}
attribute((naked)) void isr_timer_stub() {
asm volatile (
"pusha\n\t"
"call timer_irq_handler_c\n\t"
"popa\n\t"
"iret\n\t"
);
}
attribute((naked)) void isr_default_stub() {
asm volatile (
"pusha\n\t"
"call default_isr_c\n\t"
"popa\n\t"
"iret\n\t"
);
}
void init_idt_and_timer(uint32_t freq) {
idtp.limit = (sizeof(IdtEntry) * 256) - 1;
idtp.base = (uint32_t)&idt;
memset(&idt, 0, sizeof(IdtEntry) * 256);
// Ремаппинг PIC (8259A) на векторы 32..47
outb(0x20, 0x11); outb(0xA0, 0x11);
outb(0x21, 0x20); outb(0xA1, 0x28);
outb(0x21, 0x04); outb(0xA1, 0x02);
outb(0x21, 0x01); outb(0xA1, 0x01);
outb(0x21, 0xFE); outb(0xA1, 0xFF); // Разрешаем только IRQ0 (таймер)
for (int i = 0; i < 256; i++) {
idt_set_gate(i, (uint32_t)isr_default_stub, 0x08, 0x8E);
}
idt_set_gate(32, (uint32_t)isr_timer_stub, 0x08, 0x8E);
// Настройка PIT на частоту freq Гц
uint32_t divisor = 1193180 / freq;
outb(0x43, 0x36);
outb(0x40, (uint8_t)(divisor & 0xFF));
outb(0x40, (uint8_t)((divisor >> 8) & 0xFF));
asm volatile ("lidt %0" : : "m"(idtp));
asm volatile ("sti");
}
// ============================================================================
// 7. ДРАЙВЕР КЛАВИАТУРЫ PS/2
// ============================================================================
class KeyboardDriver {
private:
bool shift, caps;
char to_ascii(uint8_t sc) {
static const char low[128] = {
0, 27, '1','2','3','4','5','6','7','8','9','0','-','=','\b',
'\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
0,'a','s','d','f','g','h','j','k','l',';',''','`',
0,'\','z','x','c','v','b','n','m',',','.','/',0,'',0,' ',0
};
static const char high[128] = {
0, 27, '!','@','#','$','%','^','&','','(',')','_','+','\b',
'\t','Q','W','E','R','T','Y','U','I','O','P','{','}','\n',
0,'A','S','D','F','G','H','J','K','L',':','"','~',
0,'|','Z','X','C','V','B','N','M','<','>','?',0,'*',0,' ',0
};
if (sc >= 128) return 0;
char c = shift ? high[sc] : low[sc];
if (caps && c >= 'a' && c <= 'z') c -= 32;
else if (caps && c >= 'A' && c <= 'Z') c += 32;
return c;
}
public:
void init() { shift = false; caps = false; while (inb(0x64) & 1) inb(0x60); }
char getchar() {
while (true) {
if (inb(0x64) & 1) {
uint8_t sc = inb(0x60);
if (sc == 0x2A || sc == 0x36) { shift = true; continue; }
if (sc == 0xAA || sc == 0xB6) { shift = false; continue; }
if (sc == 0x3A) { caps = !caps; continue; }
if (sc & 0x80) continue;
char a = to_ascii(sc);
if (a) return a;
}
}
}
void readline(char* buf, size_t max) {
size_t idx = 0;
while (true) {
char c = getchar();
if (c == '\n') { console.putchar('\n'); buf[idx] = '\0'; return; }
if (c == '\b') { if (idx > 0) { idx--; console.putchar('\b'); } }
else if (idx < max - 1) { buf[idx++] = c; console.putchar(c); }
}
}
};
KeyboardDriver keyboard;
// ============================================================================
// 8. ВИРТУАЛЬНАЯ ФАЙЛОВАЯ СИСТЕМА (RAMFS)
// ============================================================================
struct RamFile {
char name[32];
char content[512];
size_t size;
bool used;
};
class RamFileSystem {
private:
RamFile files[32];
public:
void init() {
for (int i = 0; i < 32; i++) files[i].used = false;
create("readme.txt", "Lx-kernel v3.0: IDT, PIT Timer, PMM (4KB Pages) & Multitasking.");
create("kernel.cfg", "ARCH=x86_32\nTIMER_HZ=100\nPAGE_SIZE=4096");
}
bool create(const char* name, const char* content) {
if (!strlen(name) || strlen(name) >= 32) return false;
for (int i = 0; i < 32; i++) {
if (files[i].used && strcmp(files[i].name, name) == 0) {
size_t l = strlen(content); if (l >= 512) l = 511;
memcpy(files[i].content, content, l); files[i].content[l] = 0; files[i].size = l;
return true;
}
}
for (int i = 0; i < 32; i++) {
if (!files[i].used) {
files[i].used = true; strcpy(files[i].name, name);
size_t l = strlen(content); if (l >= 512) l = 511;
memcpy(files[i].content, content, l); files[i].content[l] = 0; files[i].size = l;
return true;
}
}
return false;
}
const char* read(const char* name) {
for (int i = 0; i < 32; i++)
if (files[i].used && strcmp(files[i].name, name) == 0) return files[i].content;
return nullptr;
}
bool remove(const char* name) {
for (int i = 0; i < 32; i++)
if (files[i].used && strcmp(files[i].name, name) == 0) { files[i].used = false; return true; }
return false;
}
void list() {
console.set_color(COLOR_LIGHT_CYAN);
console.println("FILE                            SIZE");
console.set_color(COLOR_WHITE);
for (int i = 0; i < 32; i++) {
if (files[i].used) {
console.print(files[i].name);
for (size_t p = strlen(files[i].name); p < 32; p++) console.putchar(' ');
console.print_int((int)files[i].size); console.println(" B");
}
}
}
};
RamFileSystem fs;
// ============================================================================
// 9. ДИСПЕТЧЕР ЗАДАЧ (TASK MANAGER)
// ============================================================================
struct Task {
uint32_t pid;
char name[24];
uint8_t state; // 0=unused, 1=ready, 2=running, 3=dead
uint32_t* esp;
uint32_t* stack;
uint32_t switches;
bool sys;
};
class TaskManager {
private:
Task tasks[16];
int curr;
uint32_t next_pid;
public:
void init() {
for (int i = 0; i < 16; i++) tasks[i].state = 0;
curr = 0; next_pid = 1;
tasks[0].pid = next_pid++;
strcpy(tasks[0].name, "kernel_idle");
tasks[0].state = 2; tasks[0].switches = 1; tasks[0].sys = true;
}
int spawn(const char* name, void (fn)(), bool sys = false) {
int s = -1;
for (int i = 0; i < 16; i++) if (tasks[i].state == 0 || tasks[i].state == 3) { s = i; break; }
if (s == -1) return -1;
uint32_t st = (uint32_t*)kheap.allocate(4096);
if (!st) return -1;
uint32_t* sp = (uint32_t*)((uint8_t*)st + 4096);
*(--sp) = (uint32_t)fn;
for (int r = 0; r < 7; r++) *(--sp) = 0;
tasks[s].pid = next_pid++;
strncpy(tasks[s].name, name, 23); tasks[s].name[23] = 0;
tasks[s].state = 1; tasks[s].esp = sp; tasks[s].stack = st;
tasks[s].switches = 0; tasks[s].sys = sys;
return (int)tasks[s].pid;
}
void schedule() {
int prev = curr, next = prev;
for (int i = 1; i <= 16; i++) {
int c = (prev + i) % 16;
if (tasks[c].state == 1 || tasks[c].state == 2) { next = c; break; }
}
if (next == prev) return;
if (tasks[prev].state == 2) tasks[prev].state = 1;
tasks[next].state = 2; tasks[next].switches++;
curr = next;
switch_task(&tasks[prev].esp, tasks[next].esp);
}
bool kill(uint32_t pid) {
for (int i = 0; i < 16; i++) {
if ((tasks[i].state == 1 || tasks[i].state == 2) && tasks[i].pid == pid) {
if (tasks[i].sys) return false;
kheap.free(tasks[i].stack);
tasks[i].state = 3;
return true;
}
}
return false;
}
void ps() {
console.set_color(COLOR_LIGHT_CYAN);
console.println("PID | NAME                 | STATE   | ESP        | SWITCHES");
console.set_color(COLOR_WHITE);
for (int i = 0; i < 16; i++) {
if (tasks[i].state == 1 || tasks[i].state == 2) {
console.print_int((int)tasks[i].pid);
console.print(tasks[i].pid < 10 ? "   | " : "  | ");
console.print(tasks[i].name);
for (size_t p = strlen(tasks[i].name); p < 20; p++) console.putchar(' ');
console.print(tasks[i].state == 2 ? " | RUNNING | " : " | READY   | ");
console.print_hex((uint32_t)tasks[i].esp);
console.print(" | "); console.print_int((int)tasks[i].switches); console.println("");
}
}
}
};
TaskManager tm;
void worker_loop() { while (true) tm.schedule(); }
// ============================================================================
// 10. ОБОЛОЧКА LX-SHELL И ТОЧКА ВХОДА KERNEL_MAIN
// ============================================================================
class LxShell {
private:
char buf[256];
void exec(const char* in) {
if (!strlen(in)) return;
if (!strcmp(in, "help")) {
console.set_color(COLOR_LIGHT_GREEN);
console.println("Commands: help, clear, uptime, mem, pagealloc, ps, spawn , yield, kill , ls, cat , write  , rm , reboot");
} else if (!strcmp(in, "clear")) {
console.clear();
} else if (!strcmp(in, "uptime")) {
console.print("System ticks (100Hz): "); console.print_int((int)system_ticks);
console.print(" ("); console.print_int((int)(system_ticks / 100)); console.println(" sec)");
} else if (!strcmp(in, "mem")) {
console.print("Physical RAM: "); console.print_int((int)pmm.get_used_kb());
console.print(" KB used / "); console.print_int((int)pmm.get_free_kb());
console.print(" KB free (Total: "); console.print_int((int)pmm.get_total_kb()); console.println(" KB)");
console.print("Kernel Heap:  "); console.print_int((int)kheap.used()); console.println(" bytes used");
} else if (!strcmp(in, "pagealloc")) {
void* p = pmm.alloc_page();
console.print("Allocated 4KB physical page at: "); console.print_hex((uint32_t)p); console.println("");
} else if (!strcmp(in, "ps")) {
tm.ps();
} else if (!strncmp(in, "spawn ", 6)) {
int pid = tm.spawn(in + 6, worker_loop, false);
console.print("Spawned PID: "); console.print_int(pid); console.println("");
} else if (!strcmp(in, "yield")) {
tm.schedule();
console.println("Context switched.");
} else if (!strncmp(in, "kill ", 5)) {
console.println(tm.kill((uint32_t)atoi(in + 5)) ? "Killed." : "Denied/Not found.");
} else if (!strcmp(in, "ls")) {
fs.list();
} else if (!strncmp(in, "cat ", 4)) {
const char* d = fs.read(in + 4);
console.println(d ? d : "Not found.");
} else if (!strncmp(in, "write ", 6)) {
char fn[32] = {0}; int i = 6, j = 0;
while (in[i] && in[i] != ' ' && j < 31) fn[j++] = in[i++];
while (in[i] == ' ') i++;
console.println(fs.create(fn, in + i) ? "Saved." : "Error.");
} else if (!strncmp(in, "rm ", 3)) {
console.println(fs.remove(in + 3) ? "Deleted." : "Not found.");
} else if (!strcmp(in, "reboot")) {
while (inb(0x64) & 2);
outb(0x64, 0xFE);
} else {
console.set_color(COLOR_LIGHT_RED);
console.println("Unknown command. Type 'help'.");
}
}
public:
void run() {
console.set_color(COLOR_YELLOW);
console.println("Lx-kernel v3.0 ready. Type 'help' for commands.\n");
while (true) {
console.set_color(COLOR_LIGHT_GREEN); console.print("root@lx");
console.set_color(COLOR_WHITE); console.print(":/# ");
keyboard.readline(buf, sizeof(buf));
exec(buf);
}
}
};
extern "C" void kernel_main(void) {
console.init();
console.draw_top_bar("Lx-kernel v3.0 [IDT + PIT + PMM]", "x86 Ring 0");
pmm.init(65536); // Инициализируем 64 МБ физической памяти (страницы по 4 КБ)
kheap.init();
init_idt_and_timer(100); // Запускаем IDT и аппаратный таймер на 100 Гц
keyboard.init();
fs.init();
tm.init();
tm.spawn("kworker_0", worker_loop, true);
console.set_color(COLOR_LIGHT_GREEN);
console.println("[ OK ] Physical Memory Manager (4KB Pages) active.");
console.println("[ OK ] IDT & PIT Hardware Timer (100 Hz) active.");
console.println("[ OK ] RamFS & Multitasking Scheduler ready.\n");
LxShell shell;
shell.run();
}
