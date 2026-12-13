#include <stdint.h>
#include "rcc.h"
#include "gpio.h"
#include "tim2_5.h"
#include "can.h"
#include "stm32f446re.h"

/*
 * Project 3. One standard CAN frame sets the 1 kHz duty on PA5.
 * ID 0x321, DLC 2. Byte 0 is the low half of the permille, byte 1 the high half.
 * CAN1_RX0_IRQHandler stores those bytes and sets g_can_rx_flag. main writes CCR1.
 * UIE stays 0, so the Project 1 update interrupt does not step the duty.
 */
int main(void)
{
    rcc_init();
    gpio_tim2_ch1_pa5();
    tim2_pwm_init(0, 15999); /* PSC = 0, ARR = 15999: 16 MHz / 16000 = 1 kHz */
    tim2_pwm_set_duty_cycle(1, 200); /* Visible until the first frame arrives. */
    TIM2->CR1 |= (1U << 0); /* CEN */

    can_init_polling(0); /* Normal mode, 500 kbit/s, filter accepts 0x321. */
    can_rx_enable();
    can_sce_enable();

    while (1) {
        if (g_can_rx_flag != 0U) {
            uint16_t duty = (uint16_t)g_can_data[0]
                          | ((uint16_t)g_can_data[1] << 8);
            uint8_t dlc = g_can_dlc;
            g_can_rx_flag = 0U;

            if (dlc >= 2U) {
                if (duty > 1000U) {
                    duty = 1000U;
                }
                tim2_pwm_set_duty_cycle(1, duty);
            }
        } else {
            /* CAN1_RX0_IRQHandler sets the flag. Sleep until that interrupt. */
            __WFI();
        }
    }
}
