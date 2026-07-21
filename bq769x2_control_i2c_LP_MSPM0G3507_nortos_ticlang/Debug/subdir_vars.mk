################################################################################
# Automatically-generated file. Do not edit!
################################################################################

SHELL = cmd.exe

# Add inputs and outputs from these tool invocations to the build variables 
SYSCFG_SRCS += \
../bq769x2_control_i2c.syscfg 

C_SRCS += \
../BQ34Z100.c \
../BQ769x2_protocol.c \
../CAN.c \
../I2C_communication.c \
./ti_msp_dl_config.c \
C:/ti/mspm0_sdk_2_10_00_04/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g350x_ticlang.c \
../main.c 

GEN_CMDS += \
./device_linker.cmd 

GEN_FILES += \
./device_linker.cmd \
./device.opt \
./ti_msp_dl_config.c 

C_DEPS += \
./BQ34Z100.d \
./BQ769x2_protocol.d \
./CAN.d \
./I2C_communication.d \
./ti_msp_dl_config.d \
./startup_mspm0g350x_ticlang.d \
./main.d 

GEN_OPTS += \
./device.opt 

OBJS += \
./BQ34Z100.o \
./BQ769x2_protocol.o \
./CAN.o \
./I2C_communication.o \
./ti_msp_dl_config.o \
./startup_mspm0g350x_ticlang.o \
./main.o 

GEN_MISC_FILES += \
./device.cmd.genlibs \
./ti_msp_dl_config.h \
./Event.dot 

OBJS__QUOTED += \
"BQ34Z100.o" \
"BQ769x2_protocol.o" \
"CAN.o" \
"I2C_communication.o" \
"ti_msp_dl_config.o" \
"startup_mspm0g350x_ticlang.o" \
"main.o" 

GEN_MISC_FILES__QUOTED += \
"device.cmd.genlibs" \
"ti_msp_dl_config.h" \
"Event.dot" 

C_DEPS__QUOTED += \
"BQ34Z100.d" \
"BQ769x2_protocol.d" \
"CAN.d" \
"I2C_communication.d" \
"ti_msp_dl_config.d" \
"startup_mspm0g350x_ticlang.d" \
"main.d" 

GEN_FILES__QUOTED += \
"device_linker.cmd" \
"device.opt" \
"ti_msp_dl_config.c" 

C_SRCS__QUOTED += \
"../BQ34Z100.c" \
"../BQ769x2_protocol.c" \
"../CAN.c" \
"../I2C_communication.c" \
"./ti_msp_dl_config.c" \
"C:/ti/mspm0_sdk_2_10_00_04/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g350x_ticlang.c" \
"../main.c" 

SYSCFG_SRCS__QUOTED += \
"../bq769x2_control_i2c.syscfg" 


