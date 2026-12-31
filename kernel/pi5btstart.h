/* pi5btstart.h -- how the Bluetooth radio of a Pi 5 and 500 is started, and a watch over its
 * UART. Included by bluetooth.c there; from the radio's version on it goes on as on the
 * other models. From Pi4000, by hrwath.
 */
static uint32_t try_from;             /* the ring when this try began */

/* The radio off, and RTS off (high) until it has started: with RTS on at
   power-on it goes into a mode for loading firmware, confirms a reset and
   answers nothing else. Linux does the same (hci_bcm.c, drive_rts_on_open).
   The pins last: their line in the log shows RTS, GPIO bit 24. */
static void radio_off(void)
{
    pi5_bt_power(0);
    uart_baud(115200);
    nw(N_MCR, 0x01u);
    pi5_bt_pins();
    go(ST_PWR_OFF);
}

/* a try failed: what came in, then once more from power-on - with a longer
   start, then without RTS/CTS, then without the reset */
static void again(const char *what)
{
    uint32_t w = ring_w, n = w - try_from;
    char t[24 * 3 + 1];
    int k = 0;
    for (uint32_t i = 0; i < n && i < 24; i++) {
        uint8_t c = ring[(try_from + i) & (RING - 1)];
        t[k++] = "0123456789abcdef"[c >> 4]; t[k++] = "0123456789abcdef"[c & 15]; t[k++] = ' ';
    }
    t[k] = 0;
    kprintf("[BT] %s: %u bytes came in: %s\n", what, n, t);
    kprintf("[BT] sends blocked %u, overruns %u, line %02x, modem %02x, flow control %s\n",
            tx_fail, rx_overrun, line(), nr(N_MSR), use_flow ? "on" : "off");
    if (++retries >= 4) { fail(what); return; }
    kprintf("[BT] again (%d)\n", retries);
    use_flow = retries != 2;
    radio_off();
}

/* The radio needs 100 ms after it has confirmed a reset (Linux: btbcm_reset).
   Asked every round from then on; 1 when they are over. */
static int rested(uint64_t t)
{
    static uint64_t since;
    if (!since) since = t;
    if (t - since < 100) return 0;
    since = 0;
    return 1;
}

/* from ST_IDLE to the question for the version */
static void pi5_bt_start(uint64_t t)
{
    switch (st) {
    case ST_IDLE:
        if (t - boot_t < 5000) return;                /* USB and the PC start first */
        keys_load();
        bt_take_uart();
        /* off and on: after a restart the radio may still run at the fast rate */
        kprintf("[BT] starting: UART clock %u Hz\n", UART_CLOCK);
        use_flow = 1;                              /* without it the radio missed the first command */
        radio_off();
        break;
    case ST_PWR_OFF:
        if (t - st_t < 500) return;                /* really off */
        pi5_bt_power(1);
        kprintf("[BT] radio on\n");
        go(ST_PWR_ON);
        break;
    case ST_PWR_ON:
        if (t - st_t < (retries == 1 ? 1000u : 250u)) return;
        pi5_bt_pins();
        uart_baud(115200);
        kprintf("[BT] UART on GPIO 24-27, 115200 baud, line status %02x\n", line());
        rx_flush();
        try_from = ring_r;
        if (retries == 3) { cmd_send_now(0x1001, NULL, 0); go(ST_VERSION); break; }
        cmd_send_now(0x0c03, NULL, 0);             /* reset */
        go(ST_RESET);
        break;
    case ST_RESET:
        if (cmd_done) { if (rested(t)) { cmd_done = 0; cmd_send_now(0x1001, NULL, 0); go(ST_VERSION); } }
        else if (t - st_t > 1500) again("no answer from the radio");
        break;
    }
}

/* A controller that was sending and has stopped: is it the controller or the
   UART? This UART can hang in a false receive state (Linux works around it,
   brcmuart_handle_irq). After 1 s ask the radio for its address; if that
   brings nothing either, clear the receive side. */
static void rx_watch(uint64_t t)
{
    static uint32_t seen, said;
    static uint64_t at;
    static int step;
    int pads = 0;
    for (int i = 0; i < MAXCONN; i++) if (conns[i].used && conns[i].reports) pads++;
    if (!pads || rx_total != seen) {
        if (pads && step && said <= 10)
            kprintf("[BT] data again after %u ms, %s\n", (unsigned)(t - at),
                    step == 1 ? "the radio answers: the controller was silent" : "the receive side was cleared");
        seen = rx_total; at = t; step = 0;
        return;
    }
    if (step == 0 && t - at > 1000) {
        step = 1;
        if (++said <= 10)
            kprintf("[BT] nothing received for 1 s: line %02x, interrupt state %02x, modem control %02x, modem %02x, overruns %u, credits %d\n",
                    line(), nr(N_FCR), nr(N_MCR), nr(N_MSR), rx_overrun, acl_credits);
        cmd0(0x1009);
    } else if (step == 1 && t - at > 2000) {
        step = 2;
        if (said <= 10) kprintf("[BT] the radio does not answer either - clearing the receive side\n");
        bt_critical(1);
        uint32_t mcr = nr(N_MCR);
        nw(N_MCR, mcr & ~0x02u);                      /* RTS off: the radio waits */
        spin_us(200);
        (void)nr(N_DATA);
        nw(N_FCR, 0x03);                              /* receive FIFO empty */
        nw(N_MCR, mcr);
        bt_critical(0);
        if (!irq_on) { irq_on = 1; nw(N_IER, 0x01u); }
    } else if (step == 2 && t - at > 5000) { step = 0; at = t; }
}
