/* Priority inversion experiment on the course RM scheduler.
 * CPUlator RV32 DE10-Lite, C. Run once with 0, then with 1.
 * The three jobs run once. L owns one mutex, H waits, M is independent.
 * Periods define RM priority. All observations end before the shortest period.
 */
#define ENABLE_PI 0
#define TIMER_BASE      0xFF202000
#define MSWI_BASE       0xFF202110
#define HEX3_0_BASE     0xFF200020
#define JTAG_UART_BASE  0xFF201000
#define PIXEL_BUF_BASE  0x08000000
#define IRQ_TIMER       16
#define IRQ_MSWI        3
#define MCAUSE_INT      0x80000000u

#define TICK_PERIOD     20000000
#define MAX_TASK        4
#define STACK_SIZE      2048
#define FRAME_WORDS     32

#define SCREEN_W        160
#define SCREEN_H        120
#define X_MAX           (SCREEN_W - 1)
#define TASK_PITCH      15
#define RUN_RAISE       10
#define WHITE           0xFFFF

enum { T_NONE = 0, T_READY, T_RUNNING, T_WAITING, T_DELAYED, T_LOCK_WAIT };

typedef struct {
    unsigned int period;
    unsigned int exec;
    unsigned int exec_ticks;
    unsigned int remain;
    int state;
    int pending;
    unsigned int sp;
    unsigned int miss;
} tcb_t;

tcb_t tcb[MAX_TASK + 1];
static unsigned char stacks[MAX_TASK][STACK_SIZE] __attribute__((aligned(16)));

int                   num_task = 0;
volatile int          current_task = 0;
volatile unsigned int tick_count = 0;
int                   scheduler_started = 0;

volatile int *timer_ptr = (int *)TIMER_BASE;
volatile int *mswi_ptr  = (int *)MSWI_BASE;
volatile int *uart_ptr  = (int *)JTAG_UART_BASE;

extern void trap_entry(void);
unsigned int trap_handler(unsigned int sp);
void task_exit(void);

asm(
    ".section .text\n"
    ".align 2\n"
    ".globl trap_entry\n"
    "trap_entry:\n"
    "    addi  sp, sp, -128\n"
    "    sw    ra,    4(sp)\n"
    "    sw    t0,   20(sp)\n"
    "    sw    t1,   24(sp)\n"
    "    sw    t2,   28(sp)\n"
    "    sw    s0,   32(sp)\n"
    "    sw    s1,   36(sp)\n"
    "    sw    a0,   40(sp)\n"
    "    sw    a1,   44(sp)\n"
    "    sw    a2,   48(sp)\n"
    "    sw    a3,   52(sp)\n"
    "    sw    a4,   56(sp)\n"
    "    sw    a5,   60(sp)\n"
    "    sw    a6,   64(sp)\n"
    "    sw    a7,   68(sp)\n"
    "    sw    s2,   72(sp)\n"
    "    sw    s3,   76(sp)\n"
    "    sw    s4,   80(sp)\n"
    "    sw    s5,   84(sp)\n"
    "    sw    s6,   88(sp)\n"
    "    sw    s7,   92(sp)\n"
    "    sw    s8,   96(sp)\n"
    "    sw    s9,  100(sp)\n"
    "    sw    s10, 104(sp)\n"
    "    sw    s11, 108(sp)\n"
    "    sw    t3,  112(sp)\n"
    "    sw    t4,  116(sp)\n"
    "    sw    t5,  120(sp)\n"
    "    sw    t6,  124(sp)\n"
    "    csrr  t0, mepc\n"
    "    sw    t0,    0(sp)\n"
    "    mv    a0, sp\n"
    "    call  trap_handler\n"
    "    mv    sp, a0\n"
    "    lw    t0,    0(sp)\n"
    "    csrw  mepc, t0\n"
    "    lw    ra,    4(sp)\n"
    "    lw    t0,   20(sp)\n"
    "    lw    t1,   24(sp)\n"
    "    lw    t2,   28(sp)\n"
    "    lw    s0,   32(sp)\n"
    "    lw    s1,   36(sp)\n"
    "    lw    a0,   40(sp)\n"
    "    lw    a1,   44(sp)\n"
    "    lw    a2,   48(sp)\n"
    "    lw    a3,   52(sp)\n"
    "    lw    a4,   56(sp)\n"
    "    lw    a5,   60(sp)\n"
    "    lw    a6,   64(sp)\n"
    "    lw    a7,   68(sp)\n"
    "    lw    s2,   72(sp)\n"
    "    lw    s3,   76(sp)\n"
    "    lw    s4,   80(sp)\n"
    "    lw    s5,   84(sp)\n"
    "    lw    s6,   88(sp)\n"
    "    lw    s7,   92(sp)\n"
    "    lw    s8,   96(sp)\n"
    "    lw    s9,  100(sp)\n"
    "    lw    s10, 104(sp)\n"
    "    lw    s11, 108(sp)\n"
    "    lw    t3,  112(sp)\n"
    "    lw    t4,  116(sp)\n"
    "    lw    t5,  120(sp)\n"
    "    lw    t6,  124(sp)\n"
    "    addi  sp, sp, 128\n"
    "    mret\n"
);

/* ===== 화면 출력 (VGA pixel buffer) : 내부를 이해할 필요 없음 ===== */
static inline volatile short *pixel_addr(int x, int y)
{
    return (volatile short *)(PIXEL_BUF_BASE + (y << 9) + (x << 1));
}

void plot_pixel(int x, int y, short color)
{
    *pixel_addr(x, y) = color;
}

void draw_vline(int x, int y1, int y2, short color)
{
    for (int y = y1; y <= y2; y++)
        plot_pixel(x, y, color);
}

void clear_screen(void)
{
    for (int y = 0; y < SCREEN_H; y++) {
        volatile int *p = (volatile int *)pixel_addr(0, y);
        for (int i = 0; i < SCREEN_W / 2; i++)
            p[i] = 0;
    }
}

void scroll_left(int y_top, int y_bottom)
{
    for (int y = y_top; y <= y_bottom; y++) {
        volatile unsigned int *p = (volatile unsigned int *)pixel_addr(0, y);
        unsigned int cur = p[0];
        for (int i = 0; i < SCREEN_W / 2 - 1; i++) {
            unsigned int next = p[i + 1];
            p[i] = (cur >> 16) | (next << 16);
            cur = next;
        }
        p[SCREEN_W / 2 - 1] = cur >> 16;
    }
}

static void draw_column(int col, int prev, int cur)
{
    int x = (col <= X_MAX) ? col : X_MAX;

    for (int id = 1; id <= num_task; id++) {
        int base = id * TASK_PITCH;
        if (id != cur)        plot_pixel(x, base, WHITE);
        else if (prev != cur) draw_vline(x, base - RUN_RAISE, base, WHITE);
        else                  plot_pixel(x, base - RUN_RAISE, WHITE);
    }
    if (prev > 0 && prev != cur && x > 0)
        draw_vline(x - 1, prev * TASK_PITCH - RUN_RAISE, prev * TASK_PITCH, WHITE);
}

/* ===== JTAG UART 출력 : 내부를 이해할 필요 없음 ===== */
void put_jtag(char c)
{
    while ((uart_ptr[1] & 0xFFFF0000) == 0) ;
    uart_ptr[0] = c;
}

void put_str(const char *s) { while (*s) put_jtag(*s++); }

void put_dec(unsigned int v)
{
    char buf[10];
    int n = 0;
    do { buf[n++] = '0' + v % 10; v /= 10; } while (v);
    while (n) put_jtag(buf[--n]);
}

void log_line(const char *pre, int n, const char *post, int m)
{
    unsigned int mie;
    asm volatile("csrrci %0, mstatus, 0x8" : "=r"(mie) : : "memory");
    unsigned int t = tick_count;
    put_jtag('[');
    for (unsigned int d = 1000; d; d /= 10) put_jtag('0' + (t / d) % 10);
    put_str("] ");
    put_str(pre);
    if (n >= 0) put_dec((unsigned int)n);
    put_str(post);
    if (m >= 0) { put_jtag(' '); put_dec((unsigned int)m); }
    put_jtag('\n');
    if (mie & 0x8) asm volatile("csrsi mstatus, 0x8" : : : "memory");
}

/* ===== 여기부터는 모두 이해해야 한다 ===== */
enum { LOW = 1, MEDIUM = 2, HIGH = 3 };
static int lock_owner;

static unsigned int low_acquired_at;
static unsigned int high_blocked_at;

/* The experiment has one mutex. A blocked waiter donates its RM priority. */
static unsigned int effective_period(int id)
{
    unsigned int period = tcb[id].period;
    if (ENABLE_PI && id == lock_owner) {
        for (int w = 1; w <= num_task; w++)
            if (tcb[w].state == T_LOCK_WAIT && tcb[w].period < period)
                period = tcb[w].period;
    }
    return period;
}

static int higher_prio(int a, int b)
{
    unsigned int pa = effective_period(a), pb = effective_period(b);
    if (pa != pb) return pa < pb;
    if (tcb[a].exec   != tcb[b].exec)   return tcb[a].exec   < tcb[b].exec;
    return a < b;
}

static void release_tasks(void)
{
    for (int id = 1; id <= num_task; id++) {
        tcb_t *t = &tcb[id];
        if (t->state == T_NONE || tick_count % t->period != 0) continue;
        if (t->state == T_WAITING) {
            t->state  = T_READY;
            t->remain = t->exec_ticks;
        } else if (t->remain == 0) {
            t->pending = 1;
        } else {
            t->miss++;
            log_line("TASK ", id, " DEADLINE MISS-MISS-MISS-MISS-MISS-MISS-MISS", (int)t->miss);
        }
    }
}

static int pick_task(void)
{
    int best = 0;
    for (int id = 1; id <= num_task; id++) {
        if (tcb[id].state != T_READY && tcb[id].state != T_RUNNING) continue;
        if (best == 0 || higher_prio(id, best)) best = id;
    }
    return best;
}

/* Measure offsets from observed mutex events. An early timer interrupt can
 * dispatch L, but cannot admit H before L actually owns the resource. */
static void release_demo_jobs(void)
{
    if (tcb[HIGH].state == T_DELAYED && lock_owner == LOW &&
        tick_count - low_acquired_at >= 1)
        tcb[HIGH].state = T_READY;

    if (tcb[MEDIUM].state == T_DELAYED && tcb[HIGH].state == T_LOCK_WAIT &&
        tick_count - high_blocked_at >= 1)
        tcb[MEDIUM].state = T_READY;
}

static int tick(void)
{
    static int prev_owner = -1;
    int cur = current_task;
    int finishing = 0;

    *timer_ptr = 0;
    tick_count++;
    release_demo_jobs();

    if (cur != 0 && tcb[cur].remain > 0 && --tcb[cur].remain == 0)
        finishing = 1;
    release_tasks();

    int col = (int)tick_count - 1;
    if (col > X_MAX)
        scroll_left(0, num_task * TASK_PITCH);
    draw_column(col, prev_owner, cur);
    prev_owner = cur;

    return finishing;
}

unsigned int trap_handler(unsigned int sp)
{
    unsigned int mcause;
    asm volatile("csrr %0, mcause" : "=r"(mcause));

    if (mcause == (MCAUSE_INT | IRQ_TIMER)) {
        if (tick()) return sp;
    } else if (mcause == (MCAUSE_INT | IRQ_MSWI)) {
        *mswi_ptr = 0;
    } else {
        put_str("TRAP !!!");
        for (;;) ;
    }

    int prev = current_task;
    int next = pick_task();
    tcb[prev].sp = sp;
    if (next != prev) {
        log_line("CONTEXT SWITCH TO ", next, "", -1);
        if (tcb[prev].state == T_RUNNING) tcb[prev].state = T_READY;
        tcb[next].state = T_RUNNING;
        current_task = next;
    }
    return tcb[next].sp;
}

static void yield(void)
{
    *mswi_ptr = 1;
    while (*mswi_ptr & 1) ;
}

void wait_next_period(void)
{
    asm volatile("csrci mstatus, 0x8" ::: "memory");
    tcb_t *t = &tcb[current_task];
    if (t->pending) {
        t->pending = 0;
        t->remain  = t->exec_ticks;
    } else {
        t->state = T_WAITING;
    }
    asm volatile("csrsi mstatus, 0x8" ::: "memory");
    yield();
}

void task_exit(void)
{
    asm volatile("csrci mstatus, 0x8" ::: "memory");
    tcb[current_task].state = T_NONE;
    asm volatile("csrsi mstatus, 0x8" ::: "memory");
    yield();
    for (;;) ;
}

void hex_step(int id)
{
    static unsigned int  hex_shadow;
    static unsigned char pos[MAX_TASK + 1];
    if (id < 1 || id > 4) return;

    int shift = (id - 1) * 8;
    unsigned int mie;
    asm volatile("csrrci %0, mstatus, 0x8" : "=r"(mie) : : "memory");
    hex_shadow = (hex_shadow & ~(0xFFu << shift)) | ((1u << pos[id]) << shift);
    *(volatile unsigned int *)HEX3_0_BASE = hex_shadow;
    if (mie & 0x8) asm volatile("csrsi mstatus, 0x8" : : : "memory");
    pos[id] = (pos[id] + 1) % 6;
}

/* Only the scheduler changes remain, charging the actual CPU owner once per tick. */
static void use_budget(int id)
{
    volatile tcb_t *self = &tcb[id];
    while (self->remain != 0) { }
}

static void lock_mutex(int id)
{
    asm volatile("csrci mstatus, 0x8" ::: "memory");
    if (lock_owner == 0) {
        lock_owner = id;
        if (id == LOW) {
            low_acquired_at = tick_count;
            tcb[id].remain = tcb[id].exec_ticks;
            log_line("LOW ACQUIRED", -1, "", -1);
        }
        asm volatile("csrsi mstatus, 0x8" ::: "memory");
        return;
    }
    tcb[id].state = T_LOCK_WAIT;
    if (id == HIGH) high_blocked_at = tick_count;
    log_line("BLOCK TASK ", id, " OWNER EFFECTIVE PERIOD ", (int)effective_period(lock_owner));
    asm volatile("csrsi mstatus, 0x8" ::: "memory");
    yield(); /* unlock_mutex transfers ownership before this task resumes */
}

static void unlock_mutex(int id)
{
    asm volatile("csrci mstatus, 0x8" ::: "memory");
    int next = 0;
    for (int w = 1; w <= num_task; w++) {
        if (tcb[w].state == T_LOCK_WAIT && (next == 0 || higher_prio(w, next)))
            next = w;
    }
    lock_owner = next;
    if (next != 0) tcb[next].state = T_READY;
    log_line("UNLOCK TASK ", id, " BASE PERIOD ", (int)effective_period(id));
    asm volatile("csrsi mstatus, 0x8" ::: "memory");
    if (next != 0) yield();
}

void task_body(int id, unsigned int exec_ticks)
{
    (void)exec_ticks;
    if (id == MEDIUM) {
        log_line("MEDIUM START", -1, "", -1);
        use_budget(id);
        log_line("MEDIUM END", -1, "", -1);
        return;
    }
    unsigned int requested_at = tick_count;
    if (id == HIGH) log_line("HIGH REQUEST", -1, "", -1);
    lock_mutex(id);
    if (id == HIGH)
        log_line("HIGH ACQUIRED", -1, " WAIT TICKS ", (int)(tick_count - requested_at));
    use_budget(id);
    unlock_mutex(id);
}

int create_task(void (*func)(int, unsigned int), unsigned int period_ticks, unsigned int exec_cycles)
{
    if (func == 0 || period_ticks == 0 || exec_cycles == 0) return 0;
    if (num_task >= MAX_TASK || scheduler_started) return 0;

    int id = ++num_task;
    tcb_t *t = &tcb[id];
    t->period = period_ticks;
    t->exec   = exec_cycles;
    t->exec_ticks = (exec_cycles + TICK_PERIOD - 1) / TICK_PERIOD;
    t->remain = t->exec_ticks;
    t->pending = 0;
    t->state  = T_READY;
    t->miss   = 0;

    unsigned int *frame = (unsigned int *)&stacks[id - 1][STACK_SIZE] - FRAME_WORDS;
    for (int i = 0; i < FRAME_WORDS; i++) frame[i] = 0;
    frame[0]  = (unsigned int)func;
    frame[1]  = (unsigned int)task_exit;
    frame[10] = (unsigned int)id;
    frame[11] = t->exec_ticks;
    t->sp = (unsigned int)frame;

    put_str("TASK ");        put_dec((unsigned int)id);
    put_str(" CREATED period="); put_dec(period_ticks);
    put_str(" ticks, exec=");    put_dec(t->exec_ticks);
    put_str(" ticks\n");
    return id;
}

void start_scheduler(void)
{
    scheduler_started = 1;
    tcb[0].state = T_RUNNING;
    current_task = 0;
    tick_count = 0;

    asm volatile("csrw mtvec, %0" :: "r"(trap_entry));

    *mswi_ptr = 0;
    *(timer_ptr + 1) = 0x8;
    *timer_ptr = 0;
    *(timer_ptr + 2) = (TICK_PERIOD - 1) & 0xFFFF;
    *(timer_ptr + 3) = ((TICK_PERIOD - 1) >> 16) & 0xFFFF;
    *(timer_ptr + 1) = 0x7;

    asm volatile("csrs mie, %0" :: "r"((1 << IRQ_TIMER) | (1 << IRQ_MSWI)));
    asm volatile("csrsi mstatus, 0x8");

    yield();
}

int main(void)
{
    clear_screen();

    put_str(ENABLE_PI ? "PRIORITY INHERITANCE V2 ON\n" : "PRIORITY INHERITANCE V2 OFF\n");
    create_task(task_body, 100, TICK_PERIOD * 4); /* L, ready at 0 */
    create_task(task_body,  70, TICK_PERIOD * 6); /* M, one tick after H blocks */
    create_task(task_body,  30, TICK_PERIOD * 1); /* H, one tick after L takes mutex */
    tcb[MEDIUM].state = T_DELAYED;
    tcb[HIGH].state = T_DELAYED;

    put_str("SCHEDULER START\n");
    start_scheduler();

    for (;;)
        ;
}
