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

//******************************************************************************
// BQ Parameters ***************************************************************
//******************************************************************************
// Global Variables for cell voltages, temperatures, Stack voltage, PACK Pin voltage, LD Pin voltage, CC2 current
uint16_t CellVoltage[16] = {0x01, 0x02, 0x03, 0x04, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
float Temperature[3]     = {0, 0, 0};
uint16_t Stack_Voltage   = 0x00;
uint16_t Pack_Voltage    = 0x00;
uint16_t LD_Voltage      = 0x00;
int16_t Pack_Current     = 0x00;
uint16_t AlarmBits       = 0x00;

uint8_t value_SafetyStatusA;  // Safety Status Register A
uint8_t value_SafetyStatusB;  // Safety Status Register B
uint8_t value_SafetyStatusC;  // Safety Status Register C
uint8_t value_PFStatusA;      // Permanent Fail Status Register A
uint8_t value_PFStatusB;      // Permanent Fail Status Register B
uint8_t value_PFStatusC;      // Permanent Fail Status Register C
uint8_t FET_Status;  // FET Status register contents  - Shows states of FETs
uint16_t CB_ActiveCells;  // Cell Balancing Active Cells
uint16_t MFG_Status = 0;     // debug: ManufacturingStatus subcommand result
uint16_t Batt_Status = 0;    // debug: BatteryStatus direct register result


uint8_t UV_Fault             = 0;  // under-voltage fault state
uint8_t OV_Fault             = 0;  // over-voltage fault state
uint8_t SCD_Fault            = 0;  // short-circuit fault state
uint8_t OCD1_Fault            = 0;  // over-current 1 fault state
uint8_t OCD2_Fault            = 0;  // over-current 2 fault state
uint8_t OCC_Fault           = 0;    // over-current charge fault state
uint8_t ProtectionsTriggered = 0;  // Set to 1 if any protection triggers
uint8_t UTC_Fault            = 0;   // under-temperature-charge fault state
uint8_t OTC_Fault           = 0;    // over-temperature-charge fault state
uint8_t UTD_Fault           = 0;    // under-temperature-discharge fault state
uint8_t OTD_Fault           = 0;    // over-temperature-discharge fault state

uint8_t LD_ON = 0;  // Load Detect status bit
uint8_t DSG   = 0;  // discharge FET state
uint8_t CHG   = 0;  // charge FET state
uint8_t PCHG  = 0;  // pre-charge FET state
uint8_t PDSG  = 0;  // pre-discharge FET state

uint32_t AccumulatedCharge_Int;   // in AFE_READPASSQ func
uint32_t AccumulatedCharge_Frac;  // in AFE_READPASSQ func
uint32_t AccumulatedCharge_Time;  // in AFE_READPASSQ func

// Arrays
//uint8_t RX_data [2] = {0x00, 0x00};// used for DirectCommand func, used in several functions to store data read from BQ769x2
//uint8_t RX_32Byte [32] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
//    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};//used in Subcommands read function
unsigned char RX_32Byte[32] = {0x00};
unsigned char RX_data[2]    = {0x00};

//**********************************BQ Parameters *********************************

//**********************************Function prototypes **********************************
void delayUS(uint16_t us)
{  // Sets the delay in microseconds.
    uint16_t ms;
    char i;
    ms = us / 1000;
    for (i = 0; i < ms; i++) delay_cycles(32000);
}

unsigned char Checksum(unsigned char *ptr, unsigned char len)
// Calculates the checksum when writing to a RAM register. The checksum is the inverse of the sum of the bytes.
{
    unsigned char i;
    unsigned char checksum = 0;

    for (i = 0; i < len; i++) checksum += ptr[i];

    checksum = 0xff & ~checksum;

    return (checksum);
}

unsigned char CRC8(unsigned char *ptr, unsigned char len)
//Calculates CRC8 for passed bytes. Used in i2c read and write functions
{
    unsigned char i;
    unsigned char crc = 0;
    while (len-- != 0) {
        for (i = 0x80; i != 0; i /= 2) {
            if ((crc & 0x80) != 0) {
                crc *= 2;
                crc ^= 0x107;
            } else
                crc *= 2;

            if ((*ptr & i) != 0) crc ^= 0x107;
        }
        ptr++;
    }
    return (crc);
}

void DirectCommands(uint8_t command, uint16_t data, uint8_t type)
// See the TRM or the BQ76952 header file for a full list of Direct Commands
{  //type: R = read, W = write
    uint8_t TX_data[2] = {0x00, 0x00};

    //little endian format
    TX_data[0] = data & 0xff;
    TX_data[1] = (data >> 8) & 0xff;

    if (type == R) {                       //Read
        I2C_ReadReg(command, RX_data, 2);  //RX_data is a global variable
        //        delay_cycles(64000);delay_cycles(64000);
        //        delay_cycles(40000); // for 400k Test
        delayUS(2000);
        delayUS(2000);  //success in 100k
    }
    if (type == W) {  //write
        //Control_status, alarm_status, alarm_enable all 2 bytes long
        I2C_WriteReg(command, TX_data, 2);
        delayUS(2000);
        delayUS(2000);
    }
}

void CommandSubcommands(uint16_t command)  //For Command only Subcommands
// See the TRM or the BQ76952 header file for a full list of Command-only subcommands
{  //For DEEPSLEEP/SHUTDOWN subcommand you will need to call this function twice consecutively

    uint8_t TX_Reg[2] = {0x00, 0x00};

    //TX_Reg in little endian format
    TX_Reg[0] = command & 0xff;
    TX_Reg[1] = (command >> 8) & 0xff;

    I2C_WriteReg(0x3E, TX_Reg, 2);
    delayUS(2000);
}

void Subcommands(uint16_t command, uint16_t data, uint8_t type)
// See the TRM or the BQ76952 header file for a full list of Subcommands
{
    //security keys and Manu_data writes dont work with this function (reading these commands works)
    //max readback size is 32 bytes i.e. DASTATUS, CUV/COV snapshot
    uint8_t TX_Reg[4]    = {0x00, 0x00, 0x00, 0x00};
    uint8_t TX_Buffer[2] = {0x00, 0x00};

    //TX_Reg in little endian format
    TX_Reg[0] = command & 0xff;
    TX_Reg[1] = (command >> 8) & 0xff;

    if (type == R) {  //read
        I2C_WriteReg(0x3E, TX_Reg, 2);
        delayUS(2000);
        I2C_ReadReg(0x40, RX_32Byte, 32);  //RX_32Byte is a global variable
    } else if (type == W) {
        //FET_Control, REG12_Control
        TX_Reg[2] = data & 0xff;
        I2C_WriteReg(0x3E, TX_Reg, 3);
        delayUS(1000);
        TX_Buffer[0] = Checksum(TX_Reg, 3);
        TX_Buffer[1] = 0x05;  //combined length of registers address and data
        I2C_WriteReg(0x60, TX_Buffer, 2);
        delayUS(1000);
    } else if (type == W2) {  //write data with 2 bytes
        //CB_Active_Cells, CB_SET_LVL
        TX_Reg[2] = data & 0xff;
        TX_Reg[3] = (data >> 8) & 0xff;
        I2C_WriteReg(0x3E, TX_Reg, 4);
        delayUS(1000);
        TX_Buffer[0] = Checksum(TX_Reg, 4);
        TX_Buffer[1] = 0x06;  //combined length of registers address and data
        I2C_WriteReg(0x60, TX_Buffer, 2);
        delayUS(1000);
    }
}

void BQ769x2_SetRegister(uint16_t reg_addr, uint32_t reg_data, uint8_t datalen)
{
    uint8_t TX_Buffer[2]  = {0x00, 0x00};
    uint8_t TX_RegData[6] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

    //TX_RegData in little endian format
    TX_RegData[0] = reg_addr & 0xff;
    TX_RegData[1] = (reg_addr >> 8) & 0xff;
    TX_RegData[2] = reg_data & 0xff;  //1st byte of data

    switch (datalen) {
        case 1:  //1 byte datalength
            I2C_WriteReg(0x3E, TX_RegData, 3);
            delayUS(2000);
            TX_Buffer[0] = Checksum(TX_RegData, 3);
            TX_Buffer[1] =
                0x05;  //combined length of register address and data
            I2C_WriteReg(0x60, TX_Buffer, 2);  // Write the checksum and length
            delayUS(2000);
            break;
        case 2:  //2 byte datalength
            TX_RegData[3] = (reg_data >> 8) & 0xff;
            I2C_WriteReg(0x3E, TX_RegData, 4);
            delayUS(2000);
            TX_Buffer[0] = Checksum(TX_RegData, 4);
            TX_Buffer[1] =
                0x06;  //combined length of register address and data
            I2C_WriteReg(0x60, TX_Buffer, 2);  // Write the checksum and length
            delayUS(2000);
            break;
        case 4:  //4 byte datalength, Only used for CCGain and Capacity Gain
            TX_RegData[3] = (reg_data >> 8) & 0xff;
            TX_RegData[4] = (reg_data >> 16) & 0xff;
            TX_RegData[5] = (reg_data >> 24) & 0xff;
            I2C_WriteReg(0x3E, TX_RegData, 6);
            delayUS(2000);
            TX_Buffer[0] = Checksum(TX_RegData, 6);
            TX_Buffer[1] =
                0x08;  //combined length of register address and data
            I2C_WriteReg(0x60, TX_Buffer, 2);  // Write the checksum and length
            delayUS(2000);
            break;
    }
}
//************************************BQ769X2 Functions*********************************
void BQ769x2_Init()
{
    // Configures all parameters in device RAM

    // Enter CONFIGUPDATE mode (Subcommand 0x0090) - It is required to be in CONFIG_UPDATE mode to program the device RAM settings
    // See TRM for full description of CONFIG_UPDATE mode
    CommandSubcommands(SET_CFGUPDATE);
    delayUS(8000);

    // After entering CONFIG_UPDATE mode, RAM registers can be programmed. When programming RAM, checksum and length must also be
    // programmed for the change to take effect. All of the RAM registers are described in detail in the BQ769x2 TRM.
    // An easier way to find the descriptions is in the BQStudio Data Memory screen. When you move the mouse over the register name,
    // a full description of the register and the bits will pop up on the screen.

    // DO NOT USE! CAUSES BQ MALFUNCTION, PROTECTIONS DONT WORK, TEMPERATURE MEASUREMENTS INCORRECT!!!!
    // SAMO: Reset all RAM configs from previous flashes or debug sessions.
    /*
    CommandSubcommands(BQ769x2_RESET);
    delayUS(8000);
    */
    
    // 'Power Config' - 0x9234 = 0x2D80
    // Setting the DSLP_LDO bit allows the LDOs to remain active when the device goes into Deep Sleep mode
    // Set wake speed bits to 00 for best performance
    BQ769x2_SetRegister(PowerConfig, 0x2D80, 2);

    // 'REG0 Config' - set REG0_EN bit to enable pre-regulator
    BQ769x2_SetRegister(REG0Config, 0x01, 1);

    // 'REG12 Config' - Enable REG1 with 3.3V output (0x0D for 3.3V, 0x0F for 5V)
    BQ769x2_SetRegister(REG12Config, 0x0F, 1);

    // Set DFETOFF pin to control BOTH CHG and DSG FET - 0x92FB = 0x42 (set to 0x00 to disable)
    BQ769x2_SetRegister(DFETOFFPinConfig, 0x00, 1);

    // Set up ALERT Pin - 0x92FC = 0x2A
    // This configures the ALERT pin to drive high (REG1 voltage) when enabled.
    // The ALERT pin can be used as an interrupt to the MCU when a protection has triggered or new measurements are available
    BQ769x2_SetRegister(ALERTPinConfig, 0x2A, 1);

    // Set TS1 to measure Cell Temperature - 0x92FD = 0x07
    // SAMO: Set TS1 to measure and use for protections. 0x07
    BQ769x2_SetRegister(TS1Config, 0x07, 1);

    // SAMO: Set TS2 to measure only. 0x0B
    BQ769x2_SetRegister(TS2Config, 0x0B, 1);
    //BQ769x2_SetRegister(TS2Config, 0x00, 1);    // Disabled for testing.
    //BQ769x2_SetRegister(TS2Config, 0x03, 1);      // Pin set to ADC/NTC in.
    //BQ769x2_SetRegister(TS2Config, 0x0C, 1);        // Unused pin, measure.


    // Set TS3 to measure temperature and use for FET protections. 0x0F
    BQ769x2_SetRegister(TS3Config, 0x0F, 1);  
    //BQ769x2_SetRegister(TS3Config, 0x00, 1);    // Disabled for testing.   
    //BQ769x2_SetRegister(TS3Config, 0x03, 1);        // Pin set to ADC/NTC in.
    //BQ769x2_SetRegister(TS3Config, 0x07, 1);    // NTC in, cell protection active.
    //BQ769x2_SetRegister(TS3Config, 0x3B, 1);        // NTC pin, meas and raw ADC

    // Set HDQ to measure Cell Temperature - 0x9300 = 0x07
    BQ769x2_SetRegister(HDQPinConfig, 0x00, 1);  // No thermistor installed on EVM HDQ pin, so set to 0x00

    // 'VCell Mode' - Enable 16 cells - 0x9304 = 0x0000; Writing 0x0000 sets the default of 16 cells
    // If you connect all J23 and J14 on EVM, enable all cells(all is in simulation mode).
    // SAMO: 13 cell config, where pins VC12, VC13, VC15 are not used.
    // SAMO: reg. binary values 1010 0111 1111 1111, hex value 0xA7FF
    BQ769x2_SetRegister(VCellMode, 0xA7FF, 2);

    // Enable protections in 'Enabled Protections A' 0x9261 = 0xBC
    // Enables SCD (short-circuit), OCD1 (over-current in discharge), OCC (over-current in charge),
    // COV (over-voltage), CUV (under-voltage)
    // SAMO: Disable all protections for testing 0x00
    // SAMO: Enable UV 0x04
    // SAMO: Enable UV OV 0x0C
    // SAMO: Enable UV OV OCD OCC 0x3C
    BQ769x2_SetRegister(EnabledProtectionsA, 0x3C, 1);

    // Enable all protections in 'Enabled Protections B' 0x9262 = 0xF7
    // Enables OTF (over-temperature FET), OTINT (internal over-temperature), OTD (over-temperature in discharge),
    // OTC (over-temperature in charge), UTINT (internal under-temperature), UTD (under-temperature in discharge), UTC (under-temperature in charge)
    // SAMO: Disable all protections for testing 0x00
    // SAMO: Enable UTC UTD OTC OTD 0x33
    BQ769x2_SetRegister(EnabledProtectionsB, 0x33, 1);

    // SAMO: Disable all protections for testing 0x00
    BQ769x2_SetRegister(EnabledProtectionsC, 0x00, 1);

    // 'Default Alarm Mask' - 0x..82 Enables the FullScan and ADScan bits, default value = 0xF800
    BQ769x2_SetRegister(DefaultAlarmMask, 0xF882, 2);

    // Set up Cell Balancing Configuration - 0x9335 = 0x03   -  Automated balancing while in Relax or Charge modes
    // Also see "Cell Balancing with BQ769x2 Battery Monitors" document on ti.com
    BQ769x2_SetRegister(BalancingConfiguration, 0x03, 1);

    // If you connect all J23 and J14 on EVM, enable all cells(all is in simulation mode). Every cell voltage is 750mV
    // Set the minimum cell balance voltage in charge - 0x933B = 750_mV-25 mV
    BQ769x2_SetRegister(CellBalanceMinCellVCharge, 750 - 50, 2);
    // Set the minimum cell balance voltage in rest - 0x933F = pBattParamsCfg->u16MinFullChgVoltThd_mV-100 mV
    BQ769x2_SetRegister(CellBalanceMinCellVRelax, 750 - 50, 2);

    // SAMO: Set the number of simultaneous balancing cells
    // SAMO: 13 cels -> set value 13 0x0D
    // SAMO: 4 cells -> set value 4 0x04
    BQ769x2_SetRegister(CellBalanceMaxCells, 0x04, 2);

    // Set up CUV (under-voltage) Threshold - 0x9275 = 0x0D (657.8 mV)
    // CUV Threshold is this value multiplied by 50.6mV
    // SAMO: For UV = 2500 mV set to 49 (0x31).
    // SAMO: 49 x 50.6 mV = 2479 mV.
    BQ769x2_SetRegister(CUVThreshold, 0x31, 1);

    // Set up COV (over-voltage) Threshold - 0x9278 = 0x10 (809.6 mV)
    // COV Threshold is this value multiplied by 50.6mV
    // SAMO: For OV = 4200 mV set to 83 (0x53).
    // SAMO: 83 x 50.6 mV = 4200 mV.
    BQ769x2_SetRegister(COVThreshold, 0x53, 1);

    // Set COV recovery hysteresis
    // 200 mV hysteresis -> 200 mV / 50.6 mV = 4 (0x04).
    // 100 mV hysteresis -> 100 mV / 50.6 mV = 2 (0x02).
    BQ769x2_SetRegister(COVRecoveryHysteresis, 0x02, 1);

    // Set up OCC (over-current in charge) Threshold - 0x9280 = 0x01 (2 A) (10 mV = 10A across 1mOhm sense resistor) Units in 2mV
    // SAMO: Set to 10 A at 1 mR shunt -> 10 mV. In units of 2 mV, this is 10 mV / 2 mV = 5. 0x05.
    // SAMO: Set to 4 A at 1 mR shunt -> 4 mV. In units of 2 mV, this is 4 mV / 2 mV = 2. 0x02.
    BQ769x2_SetRegister(OCCThreshold, 0x05, 1);

    // Set up OCD1 (over-current in discharge) Threshold - 0x9282 = -1 (-2 A) (20 mV = 20A across 1mOhm sense resistor) units of 2mV
    // SAMO: Set to 40 A at 1 mR shunt -> 40 mV. In units of 2 mV, this is 40 mV / 2 mV = 20. 0x14.
    BQ769x2_SetRegister(OCD1Threshold, 0x14, 1);

    // Set up SCD Threshold - 0x9286 = 0x05 (100 mV = 100A across 1mOhm sense resistor)  0x05=100mV
    // SAMO: Set to 40 A at 1 mR shunt. Use setting 2 (0x02) -> 40 mV
    BQ769x2_SetRegister(SCDThreshold, 0x02, 1);

    // Set up SCD Delay - 0x9287 = 0x03 (30 us) Enabled with a delay of (value - 1) * 15 �s; min value of 1
    BQ769x2_SetRegister(SCDDelay, 0x03, 1);

    // Set up SCDL Latch Limit to 1 to set SCD recovery only with load removal 0x9295 = 0x01
    // If this is not set, then SCD will recover based on time (SCD Recovery Time parameter).
    BQ769x2_SetRegister(SCDLLatchLimit, 0x01, 1);

    delayUS(8000);
    // Exit CONFIGUPDATE mode  - Subcommand 0x0092
    CommandSubcommands(EXIT_CFGUPDATE);
    delayUS(8000);

    CommandSubcommands(FET_ENABLE);
    delayUS(8000);
    
    //CommandSubcommands(ALL_FETS_ON); // SAMO: I want to manually turn the fets ON/OFF
    //delayUS(8000);



    CommandSubcommands(SLEEP_DISABLE);
    delayUS(8000);
}

// ********************************* BQ769x2 Status and Fault Commands   *****************************************

void BQ769x2_ReadAlarmStatus()
{
    // Read this register to find out why the ALERT pin was asserted
    DirectCommands(AlarmStatus, 0x00, R);
    AlarmBits = (uint16_t) RX_data[1] * 256 + (uint16_t) RX_data[0];
}

void BQ769x2_ReadSafetyStatus()
{
    // Read Safety Status A/B/C and find which bits are set
    // This shows which primary protections have been triggered

    // Safety status A register read.
    DirectCommands(SafetyStatusA, 0x00, R);
    value_SafetyStatusA = (RX_data[1] * 256 + RX_data[0]);
    //Example Fault Flags
    /* SAMO: Original code example - OCD read not working.
    UV_Fault  = ((0x4 & RX_data[0]) >> 2);
    OV_Fault  = ((0x8 & RX_data[0]) >> 3);
    SCD_Fault = ((0x8 & RX_data[1]) >> 3);
    OCD_Fault = ((0x2 & RX_data[1]) >> 1);
    OCC_Fault = (0b0001 & RX_data[1]);
    */

    // SAMO: Fault flags
    // Read separate bits in the Safety Status A register.
    UV_Fault    = (CUV_FAULT_BITMASK & value_SafetyStatusA) >> 2;
    OV_Fault    = (COV_FAULT_BITMASK & value_SafetyStatusA) >> 3;
    OCC_Fault   = (OCC_FAULT_BITMASK & value_SafetyStatusA) >> 4;
    OCD1_Fault  = (OCD1_FAULT_BITMASK & value_SafetyStatusA) >> 5;
    OCD2_Fault  = (OCD2_FAULT_BITMASK & value_SafetyStatusA) >> 6;
    SCD_Fault   = (SCD_FAULT_BITMASK & value_SafetyStatusA) >> 7;  

    // Safety status B register read.
    DirectCommands(SafetyStatusB, 0x00, R);
    value_SafetyStatusB = (RX_data[1] * 256 + RX_data[0]);
    // Fault flags B.
    UTC_Fault = (UTC_Fault_BitMask   & RX_data[0]);          // Save bit 0 as UTC_Fault.
    UTD_Fault = (UTD_Fault_BitMask   & RX_data[0]) >> 1;     // Save bit 1 as UTD_Fault.
    OTC_Fault = (OTC_Fault_BitMask   & RX_data[0]) >> 4;     // Save bit 4 as OTC_Fault.
    OTD_Fault = (OTD_Fault_BitMask   & RX_data[0]) >> 5;     // Save bit 5 as OTD_Fault.

    DirectCommands(SafetyStatusC, 0x00, R);
    value_SafetyStatusC = (RX_data[1] * 256 + RX_data[0]);

    if ((value_SafetyStatusA + value_SafetyStatusB + value_SafetyStatusC) >
        1) {
        ProtectionsTriggered = 1;
    } else {
        ProtectionsTriggered = 0;
    }
}

void BQ769x2_ReadPFStatus()
{
    // Read Permanent Fail Status A/B/C and find which bits are set
    // This shows which permanent failures have been triggered
    DirectCommands(PFStatusA, 0x00, R);
    value_PFStatusA = ((RX_data[1] << 8) + RX_data[0]);
    DirectCommands(PFStatusB, 0x00, R);
    value_PFStatusB = ((RX_data[1] << 8) + RX_data[0]);
    DirectCommands(PFStatusC, 0x00, R);
    value_PFStatusC = ((RX_data[1] << 8) + RX_data[0]);
}

void BQ769x2_ReadFETStatus()
{
    // SAMO
    // Read FET Status to see which FETs are enabled.
    DirectCommands(FETStatus, 0x00, R);

    FET_Status = RX_data[0];
    DSG = ((0x4 & RX_data[0]) >> 2);    // DSG FET state.
    CHG = (0x1 & RX_data[0]);           // CHG FET state.
    PCHG = ((0x2 & RX_data[0]) >> 1);   // PCHG FET state.
    PDSG = ((0x8 & RX_data[0]) >> 3);   // PDSG FET state.
}

void BQ769x2_ReadCBStatus()
{
    // Read BatteryStatus (0x12) - check device mode (CHG/RELAX required for balancing)
    DirectCommands(BatteryStatus, 0x00, R);
    Batt_Status = ((uint16_t)RX_data[1] << 8) | RX_data[0];

    // Read ManufacturingStatus (0x0057) - check CB_EN bit
    Subcommands(MANUFACTURINGSTATUS, 0x00, R);
    MFG_Status = ((uint16_t)RX_32Byte[1] << 8) | RX_32Byte[0];

    // Read active balancing cells
    Subcommands(CB_ACTIVE_CELLS, 0x00, R);
    CB_ActiveCells = ((uint16_t)RX_32Byte[1] << 8) | RX_32Byte[0];
}






// ********************************* End of BQ769x2 Status and Fault Commands   *****************************************

// ********************************* BQ769x2 Measurement Commands   *****************************************

uint16_t BQ769x2_ReadVoltage(uint8_t command)
// This function can be used to read a specific cell voltage or stack / pack / LD voltage
{
    //RX_data is global var
    DirectCommands(command, 0x00, R);
    if (command >= Cell1Voltage &&
        command <= Cell16Voltage) {  //Cells 1 through 16 (0x14 to 0x32)
        return (RX_data[1] * 256 + RX_data[0]);  //voltage is reported in mV
    } else {                                     //stack, Pack, LD
        return 10 * (RX_data[1] * 256 +
                        RX_data[0]);  //voltage is reported in 0.01V units
    }
}

void BQ769x2_ReadAllVoltages()
// Reads all cell voltages, Stack voltage, PACK pin voltage, and LD pin voltage
{
    unsigned char x;
    int cellvoltageholder = Cell1Voltage;  //Cell1Voltage is 0x14
    for (x = 0; x < 16; x++) {             //Reads all cell voltages
        CellVoltage[x]    = BQ769x2_ReadVoltage(cellvoltageholder);
        cellvoltageholder = cellvoltageholder + 2;
    }
    Stack_Voltage = BQ769x2_ReadVoltage(StackVoltage);
    Pack_Voltage  = BQ769x2_ReadVoltage(PACKPinVoltage);
    LD_Voltage    = BQ769x2_ReadVoltage(LDPinVoltage);
}

void BQ769x2_ReadCurrent()
// Reads PACK current
{
    DirectCommands(CC2Current, 0x00, R);
    Pack_Current =
        (int16_t)((uint16_t) RX_data[1] * 256 +
                  (uint16_t) RX_data[0]);  // current is reported in mA
}

float BQ769x2_ReadTemperature(uint8_t command)
{
    DirectCommands(command, 0x00, R);
    //RX_data is a global var
    return (0.1 * (float) (RX_data[1] * 256 + RX_data[0])) -
           273.15;  // converts from 0.1K to Celcius
}

void BQ769x2_ReadAllTemperatures()
{
    
    Temperature[0] = BQ769x2_ReadTemperature(TS1Temperature);
    Temperature[1] = BQ769x2_ReadTemperature(TS2Temperature);
    Temperature[2] = BQ769x2_ReadTemperature(TS3Temperature);
    

 
}

void BQ769x2_ReadPassQ()
{  // Read Accumulated Charge and Time from DASTATUS6
    Subcommands(DASTATUS6, 0x00, R);
    AccumulatedCharge_Int  = ((RX_32Byte[3] << 24) + (RX_32Byte[2] << 16) +
                             (RX_32Byte[1] << 8) + RX_32Byte[0]);  //Bytes 0-3
    AccumulatedCharge_Frac = ((RX_32Byte[7] << 24) + (RX_32Byte[6] << 16) +
                              (RX_32Byte[5] << 8) + RX_32Byte[4]);  //Bytes 4-7
    AccumulatedCharge_Time =
        ((RX_32Byte[11] << 24) + (RX_32Byte[10] << 16) + (RX_32Byte[9] << 8) +
            RX_32Byte[8]);  //Bytes 8-11
}

void BQ769x2_EnableAllFETs()  // Enable FET and Trun on all FET
{
    CommandSubcommands(FET_ENABLE);
    delayUS(500);
    CommandSubcommands(ALL_FETS_ON);
    delayUS(500);
}
//************************************End of BQ769x2 Measurement Commands******************************************
