/* pi5uart.h -- the UART of the Bluetooth radio on a Pi 5 and 500. Included by bluetooth.c
 * there, in place of the PL011: a 16550 with one register every 4 bytes. ur() and uw()
 * show it as the PL011 that file knows. From Pi4000, by hrwath; the interrupt is ours.
 */
#define N_DATA  0x00                  /* with LCR bit 7: divisor, low */
#define N_IER   0x04                  /* ... high */
#define N_FCR   0x08                  /* read: which interrupt */
#define N_LCR   0x0c
#define N_MCR   0x10
#define N_LSR   0x14
#define N_MSR   0x18                  /* bit 4: CTS, the radio is ready to receive */
#define UART_CLOCK 96000000u          /* fixed */

static int irq_on = 1;                /* 0: it came for nothing too often, bt_service() asks instead */

static inline uint32_t nr(uint32_t off) { return *(volatile uint32_t *)(PI5_BT_UART + off); }
static inline void nw(uint32_t off, uint32_t v) { *(volatile uint32_t *)(PI5_BT_UART + off) = v; __asm__ volatile("dsb sy" ::: "memory"); }

/* line status; reading it clears the overrun bit, so count it here */
static uint32_t line(void)
{
    uint32_t s = nr(N_LSR);
    if (s & 0x02u) rx_overrun++;
    return s;
}

static uint32_t ur(uint32_t off)
{
    if (off == U_DR) return nr(N_DATA) & 0xffu;
    uint32_t s = line();                              /* U_FR */
    return (s & 0x01u ? 0 : FR_RXFE) | (s & 0x20u ? 0 : FR_TXFF) | (s & 0x40u ? 0 : FR_BUSY);
}
static void uw(uint32_t off, uint32_t v) { if (off == U_DR) nw(N_DATA, v); }

static void uart_baud(uint32_t baud)
{
    uint32_t div = (UART_CLOCK / 16u + baud / 2u) / baud;
    for (int k = 0; k < 20000 && (ur(U_FR) & FR_BUSY); k++) spin_us(1);   /* until all is sent */
    bt_critical(1);                                   /* the interrupt must not read the divisor as data */
    nw(N_IER, 0);
    nw(N_LCR, 0x83);
    nw(N_DATA, div & 0xffu);
    nw(N_IER, div >> 8);
    nw(N_LCR, 0x03);                                  /* 8N1 */
    nw(N_FCR, 0x07);                                  /* FIFOs on and empty, interrupt from the first byte on */
    nw(N_MCR, 0x03u | (use_flow ? 0x20u : 0u));       /* DTR, RTS; RTS/CTS flow control */
    nw(N_IER, irq_on ? 0x01u : 0u);
    bt_critical(0);
}

/* This UART can say again and again that something waits while nothing does (Linux works
   around it, brcmuart_handle_irq): then clear its receive side, and if that does not help
   either, do without the interrupt. The radio waits meanwhile, RTS/CTS stop it. */
static void uart_after_interrupt(int got)
{
    static uint32_t nothing;
    if (got) { nothing = 0; return; }
    (void)nr(N_FCR);
    if (++nothing == 20) {
        uint32_t mcr = nr(N_MCR);
        nw(N_MCR, mcr & ~0x02u);
        (void)nr(N_DATA);
        nw(N_FCR, 0x03);
        nw(N_MCR, mcr);
    }
    if (nothing > 200) { nw(N_IER, 0); irq_on = 0; nothing = 0; }
}
