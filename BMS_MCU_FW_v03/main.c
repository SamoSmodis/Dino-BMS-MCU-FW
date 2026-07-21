/*
 * Copyright (c) 2024, Texas Instruments Incorporated
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * *  Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *
 * *  Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * *  Neither the name of Texas Instruments Incorporated nor the names of
 *    its contributors may be used to endorse or promote products derived
 *    from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
 * THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR
 * CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
 * OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
 * OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE,
 * EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "BQ769x2_protocol.h"
#include "BQ34Z100.h"
#include "CAN.h"
#include <stdio.h>



char enableReadFlag = 0;
uint8_t DCDC_EN = 0;
uint8_t BQcommEn = 0;
uint8_t FGcommEn = 0;
uint8_t FETsEN = 0;
uint8_t CANcommEn = 0;

unsigned int debug[20] = {0};

unsigned char I2Ctxbuff1[8] = {0x90, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
unsigned char I2Ctxbuff[8]  = {0x12, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
unsigned char I2Ctxbuff2[8] = {0x92, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
unsigned char I2Crxbuff[8]  = {0x00};
unsigned char I2Crxbuff1[32] = {0x00};

uint32_t ts1_cfg = 0;
uint32_t ts2_cfg = 0;
uint32_t ts3_cfg = 0;

uint32_t occ_threshold_cfg = 0;

uint32_t enProtA_cfg = 0;

uint32_t BQ769x2_GetRegister(uint16_t reg_addr, uint8_t datalen);

uint16_t voltage_mv = 0;

uint16_t result = 0;

BQ_Data_t batt = {0};

volatile uint32_t gCANInterruptStatus = 0;
volatile bool     gCANServiceInt      = false;


// Charger state machine variables and function prototypes

#define CHG_V_HYS   1000U // 1000mV voltage hysteresis. Charger voltage must be 1000mV higher than battery voltage to enable the fets.
#define I_CHG_MIN   100 // 100mA is the threshold below which the charging is considered done.

typedef enum {
    CHG_STATE_IDLE,     // FETs off - waiting for charger connection
    CHG_STATE_ACTIVE,   // FETs on - charging in progress
    CHG_STATE_DONE      // FETs off - charge complete, waiting for charger unplug
} ChargerState_t;

ChargerState_t state = CHG_STATE_IDLE;  // Initial charger state is idle.

void Charger_State (void);  // State machine function prototype.




int main(void)
{
    /* Perform any initialization needed before using any board APIs */
    SYSCFG_DL_init();

    /* Set LED to indicate start of transfer */
    DL_GPIO_setPins(USER_GPIOs_USER_LED_1_PORT, USER_GPIOs_USER_LED_1_PIN);

    /* Configure GFC: reject non-matching extended/standard frames */
    DL_MCAN_setOpMode(MCAN0_INST, DL_MCAN_OPERATION_MODE_SW_INIT);
    while (DL_MCAN_OPERATION_MODE_SW_INIT != DL_MCAN_getOpMode(MCAN0_INST));
    DL_MCAN_ConfigParams mcanCfg = {0};
    mcanCfg.filterConfig.rrfe = 1U;
    mcanCfg.filterConfig.rrfs = 1U;
    mcanCfg.filterConfig.anfe = 2U;
    mcanCfg.filterConfig.anfs = 2U;
    DL_MCAN_config(MCAN0_INST, &mcanCfg);
    DL_MCAN_setOpMode(MCAN0_INST, DL_MCAN_OPERATION_MODE_NORMAL);
    while (DL_MCAN_OPERATION_MODE_NORMAL != DL_MCAN_getOpMode(MCAN0_INST));



    /* Enable MCAN RX interrupts */
    DL_MCAN_enableIntr(MCAN0_INST, MCAN_IE_RF0NE_MASK, 1U);
    DL_MCAN_selectIntrLine(MCAN0_INST, DL_MCAN_INTR_MASK_ALL, DL_MCAN_INTR_LINE_NUM_1);
    DL_MCAN_enableIntrLine(MCAN0_INST, DL_MCAN_INTR_LINE_NUM_1, 1U);
    DL_MCAN_clearInterruptStatus(MCAN0_INST, DL_MCAN_MSP_INTERRUPT_LINE1);
    DL_MCAN_enableInterrupt(MCAN0_INST, DL_MCAN_MSP_INTERRUPT_LINE1);



    NVIC_EnableIRQ(I2C_0_INST_INT_IRQN);
    NVIC_EnableIRQ(CANFD0_INT_IRQn);

    DL_SYSCTL_disableSleepOnExit();

    BQ769x2_Init();  // Configure all of the BQ769x2 register settings in simulation mode.
    delayUS(100000);

    // Enable the BAT+ to 5V DCDC
    DCDC_EN = 1;

    // Enable BMS BQ76952 communication
    BQcommEn = 1;

    // Enable fuel gauge communication
    FGcommEn = 1;

    // Enable CAN message transmit.
    CANcommEn = 1;

    // Enable charging FETs
    FETsEN = 1;

    /* Fuel gauge init */
    /*
    printf("Force reconfiguring gauge...\r\n");

    if (!bq_force_reconfigure())
    {
        printf("ERROR: Reconfigure failed\r\n");
        while(1);
    }

    printf("Reconfigure OK — waiting for gauge to stabilise...\r\n");
    delay_cycles(160000000);  // 5s
    */




    // BQ Reg. read for validation
    /*
    // Read the temperature sense TS1, TS2, and TS3 configs for validation
    ts1_cfg = BQ769x2_GetRegister(TS1Config, 1);
    ts2_cfg = BQ769x2_GetRegister(TS2Config, 1);
    ts3_cfg = BQ769x2_GetRegister(TS3Config, 1);

    // Read OCC configs for validation
    occ_threshold_cfg = BQ769x2_GetRegister(OCCThreshold, 1);

    // Read Enabled Protections A for validation
    enProtA_cfg = BQ769x2_GetRegister(EnabledProtectionsA, 1);
    */
    
    while (1) {

        // BQ76952 read
        if (BQcommEn == 1){        
            BQ769x2_ReadAlarmStatus();  // write 0x62, read 2 bytes.
            delayUS(10000);
            BQ769x2_ReadSafetyStatus();  // write 0x03, read 2 bytes. write 0x05, read 2 bytes. write 0x07, read 2 bytes.
            delayUS(10000);
            BQ769x2_ReadPFStatus();  // write 0x0B, read 2 bytes. write 0x0D, read 2 bytes. write 0x0F, read 2 bytes.
            delayUS(10000);
            BQ769x2_ReadAllVoltages();  // write 0x14, read 2 bytes. From 0x14 - 0x38
            delayUS(10000);
            BQ769x2_ReadCurrent();  // write 0x3A, read 2 bytes.
            delayUS(10000);
            BQ769x2_ReadAllTemperatures();  // write 0x70, read 2 bytes. write 0x72, read 2 bytes. write 0x74, read 2 bytes.
            delayUS(10000);
            BQ769x2_ReadPassQ();  // write 0x3E with 0x0076, read 0x40 with 32 bytes.
            delayUS(10000);
            BQ769x2_ReadFETStatus();    // Read fet status.
            delayUS(10000);
            BQ769x2_ReadCBStatus();    // Read CB_ACTIVE_CELLS bitmask (0x0083)
            delayUS(10000);

        }

        // DCDC Enable
        if (DCDC_EN == 1) {
            DL_GPIO_writePins(USER_GPIOs_DCDC_EN_PORT, USER_GPIOs_DCDC_EN_PIN);
        }
        else {
            DL_GPIO_clearPins(USER_GPIOs_DCDC_EN_PORT, USER_GPIOs_DCDC_EN_PIN);
        }


        // Fuel gauge read
        if (FGcommEn == 1){

            bq_read_all(&batt);
            
            delayUS(10000);
        }


        // Run charger state machine.
        Charger_State();


        // OLD - NOT NEEDED WITH Charger_State()
        // Enable / disable fets only if Pack_Voltage is atleast 90% of Stack_Voltage
        /*
        if (FETsEN == 1 && ( Pack_Voltage > 0.90 * Stack_Voltage) ) {
            CommandSubcommands(ALL_FETS_ON); 
            delayUS(8000);
        } 
        else {
            CommandSubcommands(ALL_FETS_OFF);
            delayUS(8000);
        }
        */

        
        // CAN test transmit
        if (CANcommEn == 1) {
            CAN_BMS_send_all();
        }
      

        
        DL_GPIO_togglePins(USER_GPIOs_USER_LED_1_PORT, USER_GPIOs_USER_LED_1_PIN);
        delay_cycles(16000000);
    }
}


void Charger_State(void)
{
    static uint16_t cnt = 0;                // Debounce counter to prevent measurement noise from triggering the disconnection.

    switch (state)
    {
        case CHG_STATE_IDLE:
            
            // Check if user has connected the charger.
            if (Pack_Voltage > (Stack_Voltage + CHG_V_HYS) ) {     // The charger (pack) voltage must be CHG_V_HYS higher than battery voltage so there is minimal inrush current.
                
                CommandSubcommands(ALL_FETS_ON);
                delayUS(10000);
                state = CHG_STATE_ACTIVE;           // Transition to ACTIVE state.
            }

            break;

        case CHG_STATE_ACTIVE:

            // Check if charging has completed.

            if (Pack_Current < I_CHG_MIN) cnt++;     // The charging current must drop below I_CHG_MIN to consider the charging complete. Each time increment the cnt by 1.   
            else cnt = 0;                           // If a measurement goes above the threshold reset the counter.

            if (cnt >= 5){                          // After five consecutive measurement below the threshold disable the fets and change state to IDLE.

                CommandSubcommands(ALL_FETS_OFF);
                delayUS(10000);
                state = CHG_STATE_DONE;             // Transition to DONE state.
                cnt = 0;
            }

            break;

        case CHG_STATE_DONE:

            // Check if user has disconnected the charger.

            if (Pack_Voltage < (Stack_Voltage - CHG_V_HYS) ) {     // If the charger voltage drops below the battery voltage this means that the user has disconnected the charger.

                state = CHG_STATE_IDLE;             // We change the state to IDLE to wait for the charger re-connection.
            }

            break;
    }
}


// Simple Fuel gauge command
/*
void BQ34Z100_GetVoltage(void)
{
    I2C_WriteReg(0x55, 0x08, 1);
    return;
}
*/

// ChatGPT function to read register settings for validation

uint32_t BQ769x2_GetRegister(uint16_t reg_addr, uint8_t datalen)
{
    uint8_t tx[2];
    uint8_t rx[4] = {0};

    tx[0] = reg_addr & 0xFF;
    tx[1] = (reg_addr >> 8) & 0xFF;

    I2C_WriteReg(0x3E, tx, 2);
    delayUS(2000);

    I2C_ReadReg(0x40, rx, datalen);
    delayUS(2000);

    if (datalen == 1) {
        return rx[0];
    } else if (datalen == 2) {
        return ((uint16_t)rx[1] << 8) | rx[0];
    } else {
        return ((uint32_t)rx[3] << 24) |
               ((uint32_t)rx[2] << 16) |
               ((uint32_t)rx[1] << 8)  |
               rx[0];
    }
}


// CAN IRQ Handler

void CANFD0_IRQHandler(void)
{
    switch (DL_MCAN_getPendingInterrupt(MCAN0_INST)) {
        case DL_MCAN_IIDX_LINE1:
        {
            uint32_t status = DL_MCAN_getIntrStatus(MCAN0_INST);
            DL_MCAN_clearIntrStatus(MCAN0_INST, status,
                DL_MCAN_INTR_SRC_MCAN_LINE_1);

            if ((status & MCAN_IR_RF0N_MASK) == MCAN_IR_RF0N_MASK) {
                DL_MCAN_RxBufElement rxMsg;
                DL_MCAN_RxFIFOStatus rxFS;
                rxFS.num     = DL_MCAN_RX_FIFO_NUM_0;
                rxFS.fillLvl = 0;
                while (rxFS.fillLvl == 0) {
                    DL_MCAN_getRxFIFOStatus(MCAN0_INST, &rxFS);
                }
                DL_MCAN_readMsgRam(MCAN0_INST, DL_MCAN_MEM_TYPE_FIFO,
                    0U, rxFS.num, &rxMsg);
                DL_MCAN_writeRxFIFOAck(MCAN0_INST, rxFS.num, rxFS.getIdx);
                CAN_BMS_handle_rx(rxMsg.id, rxMsg.data, (uint8_t)rxMsg.dlc);
            }
            break;
        }
        default:
            break;
    }
}



