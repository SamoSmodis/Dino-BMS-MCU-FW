#include "ti_msp_dl_config.h"
#include "BQ769x2_protocol.h"
#include "BQ34Z100.h"
#include "CAN.h"

/* Debug variables */
volatile uint32_t gPingRxCount = 0;


/* Variables defined in BQ769x2_protocol.c */
extern uint16_t CellVoltage[16];
extern float    Temperature[3];
extern int16_t  Pack_Current;
extern uint16_t CB_ActiveCells;

/* batt is defined in main.c */
extern BQ_Data_t batt;

/* ────────────────────────────────────────────────────
 * Encoding helpers — VESC uses big-endian byte order
 * ──────────────────────────────────────────────────── */

/* float32_auto: raw IEEE 754 float, big-endian (matches VESC buffer_append_float32_auto) */
static void append_f32(uint8_t *buf, int32_t *idx, float val)
{
    union { float f; uint8_t b[4]; } u;
    u.f = val;
    buf[(*idx)++] = u.b[3];
    buf[(*idx)++] = u.b[2];
    buf[(*idx)++] = u.b[1];
    buf[(*idx)++] = u.b[0];
}

/* float16 with explicit scale — VESC stores (val * scale) as int16 big-endian */
static void append_f16(uint8_t *buf, int32_t *idx, float val, float scale)
{
    int16_t v = (int16_t)(val * scale);
    buf[(*idx)++] = (uint8_t)((uint16_t)v >> 8);
    buf[(*idx)++] = (uint8_t)(v & 0xFF);
}



/* ────────────────────────────────────────────────────
 * Low-level transmit — extended 29-bit ID
 * ──────────────────────────────────────────────────── */

static void CAN_send_ext(uint32_t id, uint8_t *data, uint8_t dlc)
{
    DL_MCAN_TxBufElement tx;
    uint8_t i;

    tx.id  = id;   /* Extended 29-bit ID — no shift needed when xtd=1 */
    tx.xtd = 1U;   /* Extended ID */
    tx.rtr = 0U;
    tx.esi = 0U;
    tx.dlc = dlc;
    tx.brs = 0U;
    tx.fdf = 0U;
    tx.efc = 0U;
    tx.mm  = 0U;

    for (i = 0; i < dlc; i++) {
        tx.data[i] = data[i];
    }

    DL_MCAN_writeMsgRam(MCAN0_INST, DL_MCAN_MEM_TYPE_BUF, 0U, &tx);
    DL_MCAN_TXBufAddReq(MCAN0_INST, 0U);
    while ((DL_MCAN_getTxBufReqPend(MCAN0_INST) & 0x1U) != 0U);

}

/* ────────────────────────────────────────────────────
 * BMS status broadcast functions
 * ──────────────────────────────────────────────────── */

/* Total pack voltage + charge voltage */
void CAN_BMS_send_vtot(void)
{
    uint8_t buf[8];
    int32_t idx = 0;
    append_f32(buf, &idx, (float)Stack_Voltage / 1000.0f);       /* V */
    append_f32(buf, &idx, (float)BQ_CHARGE_VOLTAGE_MV / 1000.0f); /* V */
    CAN_send_ext(CAN_BMS_ID(CAN_PACKET_BMS_V_TOT), buf, 8U);
}

/* Pack current */
void CAN_BMS_send_current(void)
{
    uint8_t buf[8];
    int32_t idx = 0;
    float i_a = (float)Pack_Current / 1000.0f;  /* A */
    append_f32(buf, &idx, i_a);
    append_f32(buf, &idx, i_a);  /* IC current = same, no separate measurement */
    CAN_send_ext(CAN_BMS_ID(CAN_PACKET_BMS_I), buf, 8U);
}

/* Maps sequential cell position (0-12) to CellVoltage[] array index */
static const uint8_t cell_map[CAN_BMS_CELL_COUNT] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 13, 15
};


/* Individual cell voltages — 3 cells per frame, multiple frames for 13 cells */
void CAN_BMS_send_vcell(void)
{
    uint8_t buf[8];
    int32_t idx;
    uint8_t cell;

    for (cell = 0U; cell < CAN_BMS_CELL_COUNT; cell += 3U) {
        idx = 0;
        buf[idx++] = cell;               /* index of first cell in this frame */
        buf[idx++] = CAN_BMS_CELL_COUNT; /* total cell count */

        /* 3 cells per frame — pad with 0 if beyond last cell */
        append_f16(buf, &idx,
            (cell + 0U < CAN_BMS_CELL_COUNT) ? (float)CellVoltage[cell_map[cell + 0U]] / 1000.0f : 0.0f,
            1000.0f);
        append_f16(buf, &idx,
            (cell + 1U < CAN_BMS_CELL_COUNT) ? (float)CellVoltage[cell_map[cell + 1U]] / 1000.0f : 0.0f,
            1000.0f);
        append_f16(buf, &idx,
            (cell + 2U < CAN_BMS_CELL_COUNT) ? (float)CellVoltage[cell_map[cell + 2U]] / 1000.0f : 0.0f,
            1000.0f);


        CAN_send_ext(CAN_BMS_ID(CAN_PACKET_BMS_V_CELL), buf, 8U);
    }
}

/* Cell balancing status */
void CAN_BMS_send_bal(void)
{
    uint8_t buf[8] = {0};
    buf[0] = CAN_BMS_CELL_COUNT;
    buf[1] = (uint8_t)(CB_ActiveCells & 0xFFU);
    buf[2] = (uint8_t)((CB_ActiveCells >> 8U) & 0xFFU);
    CAN_send_ext(CAN_BMS_ID(CAN_PACKET_BMS_BAL), buf, 8U);
}

/* Temperatures — all 3 sensors fit in one frame */
void CAN_BMS_send_temps(void)
{
    uint8_t buf[8];
    int32_t idx = 0;
    buf[idx++] = 0U;                      /* starting sensor index */
    buf[idx++] = CAN_BMS_TEMP_SENSOR_COUNT;
    append_f16(buf, &idx, Temperature[0], 100.0f);  /* °C, scale 1e2 */
    append_f16(buf, &idx, Temperature[1], 100.0f);
    append_f16(buf, &idx, Temperature[2], 100.0f);
    CAN_send_ext(CAN_BMS_ID(CAN_PACKET_BMS_TEMPS), buf, 8U);
}

/* SOC, SOH, min/max cell voltage, max temperature, status flags */
void CAN_BMS_send_soc_soh_stat(void)
{
    uint8_t buf[8];
    int32_t idx = 0;
    uint8_t i;
    uint16_t cell_min = 0xFFFFU, cell_max = 0U;
    float temp_max = -128.0f;
    uint8_t status = 0U;

    /* Find min/max cell voltage */
    for (i = 0U; i < CAN_BMS_CELL_COUNT; i++) {
        uint16_t v = CellVoltage[cell_map[i]];
        if (v < cell_min) cell_min = v;
        if (v > cell_max) cell_max = v;
    }   

    /* Find max temperature */
    for (i = 0U; i < CAN_BMS_TEMP_SENSOR_COUNT; i++) {
        if (Temperature[i] > temp_max) temp_max = Temperature[i];
    }

    /* Status byte */
    if (batt.flags & BQ_FLAG_CHG) status |= (1U << 0);  /* is charging */
    if (CB_ActiveCells != 0U)     status |= (1U << 1);  /* is balancing */
    status |= (1U << 2);                                  /* charge allowed */
    if (batt.flags & BQ_FLAG_CHG) status |= (1U << 3);  /* charge OK */

    append_f16(buf, &idx, (float)cell_min / 1000.0f, 1000.0f);  /* min cell V */
    append_f16(buf, &idx, (float)cell_max / 1000.0f, 1000.0f);  /* max cell V */
    buf[idx++] = (uint8_t)((uint32_t)batt.soc_pct * 255U / 100U); /* SOC 0–255 */
    buf[idx++] = (uint8_t)((uint32_t)batt.soh_pct * 255U / 100U); /* SOH 0–255 */
    buf[idx++] = (uint8_t)(int8_t)temp_max;                        /* max temp °C */
    buf[idx++] = status;

    CAN_send_ext(CAN_BMS_ID(CAN_PACKET_BMS_SOC_SOH_TEMP_STAT), buf, 8U);
}


/* Send all BMS status messages in sequence */
void CAN_BMS_send_all(void)
{
    CAN_BMS_send_soc_soh_stat();
    CAN_BMS_send_vtot();
    CAN_BMS_send_current();
    CAN_BMS_send_vcell();       /* sends 5 frames for 13 cells */
    CAN_BMS_send_bal();
    CAN_BMS_send_temps();
}

/* ────────────────────────────────────────────────────
 * RX handler — called from MCAN IRQ in main.c
 * ──────────────────────────────────────────────────── */

void CAN_BMS_handle_rx(uint32_t id, uint8_t *data, uint8_t dlc)
{
    uint8_t pkt_type = (uint8_t)((id >> 8U) & 0xFFU);
    (void)dlc;

    switch (pkt_type) {
        case CAN_PACKET_PING:
        {
            /* Only respond if PING is addressed to our controller ID */
            if ((id & 0xFFU) == CAN_BMS_CONTROLLER_ID) {
                gPingRxCount++;
                uint32_t pong_id = ((uint32_t)CAN_PACKET_PONG << 8U) | (uint32_t)data[0];
                uint8_t pong[2] = { CAN_BMS_CONTROLLER_ID, 1U };
                CAN_send_ext(pong_id, pong, 2U);
            }
            break;
        }



        default:
            break;
    }
}
