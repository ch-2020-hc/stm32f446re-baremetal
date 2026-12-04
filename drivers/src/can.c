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

    /* Bit 31:21: STID in Tx, Bit 2: IDE in Tx*/
    CAN1->Filter[0].FR1 = ((uint32_t)std_id << 21); /* Mask Mode*/
    CAN1->Filter[0].FR2 = (0x7FFU << 21) | (1U << 2); /* ID Mode; Compare 11-bit ID and IDE */

    CAN1->FA1R |= (1U << 0);  /* FA1R: Filter Activation Register for filter 0 */
    CAN1->FMR &= ~(1U << 0);  /* FINIT: Active Filters Mode */
}

static void can_write_mailbox0(uint16_t std_id, const uint8_t *data, uint8_t dlc)
{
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

    /* Bit Timing Configuration for 500kbps */
    uint32_t btr = (1U << 0) | (12U << 16) | (1U << 20); // BRP | TS1 | TS2
    if (loopback != 0U)
    {
        btr |= (1U << 3); // LOOPBK: Loopback Mode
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



