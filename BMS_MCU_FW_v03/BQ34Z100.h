#ifndef BQ34Z100_H
#define BQ34Z100_H

#include <stdint.h>
#include <stdbool.h>

/* ── Gauge I2C address ── */
#define BQ34Z100_ADDR   0x55

/* ── Standard command registers ── */
#define BQ_CMD_CONTROL          0x00
#define BQ_CMD_STATE_OF_CHARGE  0x02
#define BQ_CMD_REMAINING_CAP    0x04
#define BQ_CMD_FULL_CHARGE_CAP  0x06
#define BQ_CMD_VOLTAGE          0x08
#define BQ_CMD_AVG_CURRENT      0x0A
#define BQ_CMD_TEMPERATURE      0x0C
#define BQ_CMD_FLAGS            0x0E
#define BQ_CMD_TIME_TO_EMPTY    0x16
#define BQ_CMD_TIME_TO_FULL     0x18
#define BQ_CMD_STATE_OF_HEALTH  0x28

/* ── Control() subcommands ── */
#define BQ_SUBCMD_CONTROL_STATUS  0x0000
#define BQ_SUBCMD_DEVICE_TYPE     0x0001
#define BQ_SUBCMD_FW_VERSION      0x0002
#define BQ_SUBCMD_IT_ENABLE       0x0021
#define BQ_SUBCMD_SOFT_RESET      0x0042
#define BQ_SUBCMD_FULL_RESET      0x0041
#define BQ_SUBCMD_UNSEAL_1        0x0414
#define BQ_SUBCMD_UNSEAL_2        0x3672

/* ── Data Flash access registers ── */
#define BQ_DF_CLASS     0x3E
#define BQ_DF_BLOCK     0x3F
#define BQ_DF_BUF_BASE  0x40
#define BQ_DF_CHECKSUM  0x60
#define BQ_DF_LEN       0x61   /* 0x00 = enable RAM mode, 0x24 = commit to NVM */

/* ── FLAGS register bits ── */
#define BQ_FLAG_DSG       (1 << 0)   /* Discharging */
#define BQ_FLAG_SOCF      (1 << 1)   /* SoC critically low */
#define BQ_FLAG_SOC1      (1 << 2)   /* SoC threshold 1 */
#define BQ_FLAG_BAT_DET   (1 << 3)   /* Battery detected */
#define BQ_FLAG_WAIT_ID   (1 << 4)   /* Learning in progress */
#define BQ_FLAG_CHG       (1 << 8)   /* Charging */
#define BQ_FLAG_FC        (1 << 9)   /* Fully charged */
#define BQ_FLAG_UT        (1 << 14)  /* Under temperature */
#define BQ_FLAG_OT        (1 << 15)  /* Over temperature */


/* ── Pack configuration — edit these to match your hardware ── */
#define BQ_DESIGN_CAPACITY_MAH    4200    /* One cell = 4200 mAh (1P) */
#define BQ_DESIGN_ENERGY_MWH      15540   /* 4200 * 3.7V nominal       */
#define BQ_CHARGE_VOLTAGE_MV      54600   /* 4.2V * 13 cells           */
#define BQ_TERMINATE_VOLTAGE_MV   39000   /* 3.0V * 13 cells           */
#define BQ_TAPER_CURRENT_MA       210     /* ~5% of design capacity    */
#define BQ_SERIES_CELLS           13
#define BQ_SENSE_RESISTOR_TENTH_MOHM  10  /* 1 mOhm stored as 10 (x0.1)*/
#define BQ_PACK_VOLTAGE_DIVIDER   60   /* (R69 + R72) / R72 = 969k / 16k */
/* Voltage Divider = (R_top/R_bottom) * 1000 / series_cells
 * = (953000/16000) * 1000 / 13 = 4581                      */
#define BQ_VOLTAGE_DIVIDER_VAL   4581
/* Pack Configuration class 64 offset 0 high byte bit 5 = VOLTSEL */
#define BQ_PACK_CFG_VOLTSEL      (1 << 5)





/* ── Battery data structure ── */
typedef struct {
    uint8_t  soc_pct;           /* State of charge 0-100 %          */
    uint8_t  soh_pct;           /* State of health 0-100 %          */
    uint16_t remaining_mah;     /* Remaining capacity in mAh        */
    uint16_t full_cap_mah;      /* Full charge capacity in mAh      */
    uint16_t voltage_mv;        /* Pack voltage in mV               */
    int16_t  current_ma;        /* Current in mA (negative=discharge)*/
    int16_t  temperature_dc;    /* Temperature in °C * 10           */
    uint16_t tte_min;           /* Time to empty in minutes         */
    uint16_t ttf_min;           /* Time to full in minutes          */
    uint16_t flags;             /* Raw FLAGS register               */
} BQ_Data_t;

/* ── Public API ── */
bool bq_init(void);             /* Call once at startup             */
bool bq_read_all(BQ_Data_t *d); /* Call periodically to get data    */
bool bq_read_word(uint8_t reg, uint16_t *out);
bool bq_control_cmd(uint16_t subcmd);
bool bq_force_reconfigure(void);


#endif /* BQ34Z100_H */