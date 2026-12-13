#include "can.h"
#include "rcc.h"
#include "gpio.h"

volatile uint8_t g_can_rx_flag;
volatile uint8_t g_can_data[8];
volatile uint8_t g_can_dlc;
volatile uint8_t g_can_lec;
volatile uint8_t g_can_boff;

static void can_filter_std(uint16_t std_id)
{
    
    CAN1->FMR |= (1U << 0);    /* FINIT: Filter Initialization */
    CAN1->FA1R &= ~(1U << 0);  /* FA1R: Filter Activation Register for filter 0 */

    CAN1->FS1R |= (1U << 0);   /* 32-bit scale*/
    CAN1->FM1R &= ~(1U << 0);  /* mask mode: FR1 is ID, FR2 is mask */
    CAN1->FFA1R &= ~(1U << 0); /* Compare success put into FIFO0 */

    /* STID is bits 31:21. IDE is bit 2. A 1 in the mask means that bit must match. */
    CAN1->Filter[0].FR1 = ((uint32_t)std_id << 21); /* ID */
    CAN1->Filter[0].FR2 = (0x7FFU << 21) | (1U << 2); /* Mask: 11-bit ID and IDE */

    CAN1->FA1R |= (1U << 0);  /* FA1R: Filter Activation Register for filter 0 */
    CAN1->FMR &= ~(1U << 0);  /* FINIT: Active Filters Mode */
}

static void can_write_mailbox0(uint16_t std_id, const uint8_t *data, uint8_t dlc)
{
    if (dlc > 8U) {
        dlc = 8U; /* Classical CAN carries at most 8 data bytes. */
    }

    while ((CAN1->TSR & (1U << 26)) == 0U) {
        /* TME0 = 0: mailbox 0 is still occupied by the previous frame */
    }

    uint32_t low = 0U;
    uint32_t high = 0U;
    if (dlc > 0U) { low  |= (uint32_t)data[0]; }
    if (dlc > 1U) { low  |= (uint32_t)data[1] << 8; }
    if (dlc > 2U) { low  |= (uint32_t)data[2] << 16; }
    if (dlc > 3U) { low  |= (uint32_t)data[3] << 24; }
    if (dlc > 4U) { high |= (uint32_t)data[4]; }
    if (dlc > 5U) { high |= (uint32_t)data[5] << 8; }
    if (dlc > 6U) { high |= (uint32_t)data[6] << 16; }
    if (dlc > 7U) { high |= (uint32_t)data[7] << 24; }

    CAN1->TDL0R = low;
    CAN1->TDH0R = high;
    CAN1->TDT0R = (uint32_t)(dlc & 0x0FU);       /* TGT stays 0 */
    CAN1->TI0R  = ((uint32_t)std_id << 21) | 1U; /* STID (Bits 31:21), IDE (Bit 2) = 0, TXRQ (Bit 0) = 1 */
} 

static void can_read_fifo(uint16_t *std_id, uint8_t *data, uint8_t *dlc)
{
    uint32_t id  = CAN1->RI0R;
    uint32_t dlc_reg = CAN1->RDT0R;
    uint32_t low = CAN1->RDL0R;
    uint32_t high = CAN1->RDH0R;

    *std_id = (uint16_t)((id >> 21) & 0x7FFU);
    *dlc = (uint8_t)(dlc_reg & 0x0FU);

    data[0] = (uint8_t)(low);
    data[1] = (uint8_t)(low >> 8);
    data[2] = (uint8_t)(low >> 16);
    data[3] = (uint8_t)(low >> 24);
    data[4] = (uint8_t)(high);
    data[5] = (uint8_t)(high >> 8);
    data[6] = (uint8_t)(high >> 16);
    data[7] = (uint8_t)(high >> 24);

    CAN1->RF0R |= (1U << 5); /* RFOM0 */
}

void can_init_polling(uint8_t loopback)
{
    rcc_can1_init();
    gpio_can1_pb8_pb9();

    /* Exit Sleep mode */
    CAN1->MCR &= ~(1U << 1); 
    while ((CAN1->MSR & (1U << 1)) != 0U)
    {
        /* Wait for the CAN1 peripheral to leave sleep mode (SLAK) */
    }

    /* Initialize CAN1 in init mode */
    CAN1->MCR |= (1U << 0); // INRQ: Initialization Request
    while ((CAN1->MSR & (1U << 0)) == 0U)
    {
        /* Wait for the CAN1 peripheral to be in init mode (INAK) */
    }

    /*
     * 500 kbit/s from PCLK1 = 16 MHz.
     * BRP = 1, TS1 = 12, TS2 = 1 -> 16 time quanta, sample point 87.5%.
     * 16 MHz / ((1 + 1) * 16) = 500 kbit/s. BTR = 0x001C0001 in normal mode.
     * LBKM is bit 30. Bit 3 belongs to BRP, so setting it would make 100 kbit/s.
     */
    uint32_t btr = (1U << 0) | (12U << 16) | (1U << 20);
    if (loopback != 0U)
    {
        btr |= (1U << 30); /* LBKM: internal loopback, self-ACK */
    }
    CAN1->BTR = btr;

    CAN1->MCR |= (1U << 2); // TXFP: Transmit FIFO Priority
    CAN1->MCR &= ~(1U << 3); // RFLM: Receive FIFO Lock Mode
    CAN1->MCR |= (1U << 4); // NART: Not Automatic Retransmission
    CAN1->MCR &= ~(1U << 5); // AWUM: Automatic Wakeup Mode
    CAN1->MCR |= (1U << 6); // ABOM: Automatic Bus-Off Management
    CAN1->MCR &= ~(1U << 7); // TTCM: Time Triggered Communication Mode

    /* Filter ID: 0x321*/
    can_filter_std(0x321);

    /* Initialize CAN1 in normal mode */
    CAN1->MCR &= ~(1U << 0); // INRQ
    while ((CAN1->MSR & (1U << 0)) != 0U)
    {
        /* Wait for the CAN1 peripheral to be in normal mode: INAK = 0 */
    }
}

void can_send_start(uint16_t std_id, const uint8_t *data, uint8_t dlc)
{
    /* TXRQ is set inside the mailbox write. The caller does not wait for RQCP0. */
    can_write_mailbox0(std_id, data, dlc);
}

uint8_t can_send(uint16_t std_id, const uint8_t *data, uint8_t dlc)
{
    can_write_mailbox0(std_id, data, dlc);

    while ((CAN1->TSR & (1U << 0)) == 0U) {
        /* RQCP0: this request has ended. NART = 1, so a missing ACK still completes. */
    }

    uint8_t ok = 0U;
    if ((CAN1->TSR & (1U << 1)) != 0U) {
        ok = 1U; /* TXOK0 */
    }

    /* RQCP0, TXOK0, ALST0, and TERR0 are cleared by writing 1. */
    CAN1->TSR |= (1U << 0) | (1U << 1) | (1U << 2) | (1U << 3);
    return ok;
}

/* data[] holds 8 bytes. The FIFO registers are copied in full, including bytes past DLC. */
uint8_t can_receive_polling(uint16_t *std_id, uint8_t *data, uint8_t *dlc)
{
    uint32_t spins = 1000000U;

    while (((CAN1->RF0R & 3U) == 0U) && (spins != 0U)) {
        spins--; /* FMP0 = 0: FIFO0 doesn't have a frame */
    }
    if ((CAN1->RF0R & 3U) == 0U) {
        return 0U;
    }

    can_read_fifo(std_id, data, dlc);
    return 1U;
}

void can_rx_enable(void)
{
    CAN1->IER |= (1U << 1); /* FMPIE0: FIFO0 pending requests CAN1_RX0_IRQn */
    NVIC_EnableIRQ(CAN1_RX0_IRQn);
}

void CAN1_RX0_IRQHandler(void)
{
    uint16_t id;
    uint8_t data[8];
    uint8_t dlc;
    uint8_t i;

    if ((CAN1->RF0R & 3U) == 0U) {
        return; /* FMP0 = 0: nothing in FIFO0 */
    }

    can_read_fifo(&id, data, &dlc);
    for (i = 0U; i < 8U; i++) {
        g_can_data[i] = data[i];
    }
    g_can_dlc = dlc;
    (void)id; /* Filter 0 already required standard ID 0x321. */
    g_can_rx_flag = 1U; /* Set last, after the bytes main is about to read. */
}

void can_sce_enable(void)
{
    CAN1->IER |= (1U << 11); /* LECIE */
    CAN1->IER |= (1U << 10); /* BOFIE */
    CAN1->IER |= (1U << 15); /* ERRIE. LECIE and BOFIE stay quiet while this bit is 0. */
    NVIC_EnableIRQ(CAN1_SCE_IRQn);
}

void CAN1_SCE_IRQHandler(void)
{
    uint32_t esr = CAN1->ESR;

    g_can_lec = (uint8_t)((esr >> 4) & 7U);  /* LEC, bits 6:4 */
    g_can_boff = (uint8_t)((esr >> 2) & 1U); /* BOFF */

    CAN1->ESR |= (7U << 4);  /* Write 111 to clear LEC. The next error can set it again. */
    CAN1->MSR &= ~(1U << 2); /* ERRI is cleared by writing 0. */
}

void can_recover(void)
{
    /* Leave bus-off: request init, then return to normal mode. */
    CAN1->MCR |= (1U << 0);
    while ((CAN1->MSR & (1U << 0)) == 0U) {
        /* INAK */
    }
    CAN1->MCR &= ~(1U << 0);
    while ((CAN1->MSR & (1U << 0)) != 0U) {
        /* In bus-off, INAK stays 1 until the recovery sequence finishes. */
    }
}


