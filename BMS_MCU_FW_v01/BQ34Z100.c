#include "BQ34Z100.h"
#include "ti_msp_dl_config.h"
#include <string.h>
#include <stdio.h>

/* ════════════════════════════════════════════════════════════
 * Low-level I2C primitives
 * ════════════════════════════════════════════════════════════ */

#define I2C_TIMEOUT  50000u

static bool i2c_wait_idle(void)
{
    uint32_t t = I2C_TIMEOUT;
    while (!(DL_I2C_getControllerStatus(I2C1)
             & DL_I2C_CONTROLLER_STATUS_IDLE) && --t);
    return t > 0;
}

static bool i2c_wait_not_busy(void)
{
    uint32_t t = I2C_TIMEOUT;
    while ((DL_I2C_getControllerStatus(I2C1)
            & DL_I2C_CONTROLLER_STATUS_BUSY_BUS) && --t);
    return t > 0;
}

static bool i2c_no_error(void)
{
    return !(DL_I2C_getControllerStatus(I2C1)
             & DL_I2C_CONTROLLER_STATUS_ERROR);
}

static bool bq_write_byte(uint8_t cmd, uint8_t data)
{
    uint8_t buf[2] = { cmd, data };
    if (!i2c_wait_idle()) return false;
    DL_I2C_fillControllerTXFIFO(I2C1, buf, 2);
    DL_I2C_startControllerTransfer(I2C1, BQ34Z100_ADDR,
        DL_I2C_CONTROLLER_DIRECTION_TX, 2);
    if (!i2c_wait_not_busy()) return false;
    if (!i2c_no_error())      return false;
    if (!i2c_wait_idle())     return false;
    return true;
}

static bool bq_write_word_raw(uint8_t cmd, uint8_t lo, uint8_t hi)
{
    uint8_t buf[3] = { cmd, lo, hi };
    if (!i2c_wait_idle()) return false;
    DL_I2C_fillControllerTXFIFO(I2C1, buf, 3);
    DL_I2C_startControllerTransfer(I2C1, BQ34Z100_ADDR,
        DL_I2C_CONTROLLER_DIRECTION_TX, 3);
    if (!i2c_wait_not_busy()) return false;
    if (!i2c_no_error())      return false;
    if (!i2c_wait_idle())     return false;
    return true;
}

static bool bq_read_byte(uint8_t reg, uint8_t *out)
{
    if (!i2c_wait_idle()) return false;
    DL_I2C_fillControllerTXFIFO(I2C1, &reg, 1);
    DL_I2C_startControllerTransfer(I2C1, BQ34Z100_ADDR,
        DL_I2C_CONTROLLER_DIRECTION_TX, 1);
    if (!i2c_wait_not_busy()) return false;
    if (!i2c_no_error())      return false;
    if (!i2c_wait_idle())     return false;

    DL_I2C_startControllerTransfer(I2C1, BQ34Z100_ADDR,
        DL_I2C_CONTROLLER_DIRECTION_RX, 1);
    if (!i2c_wait_not_busy()) return false;
    if (!i2c_no_error())      return false;
    if (!i2c_wait_idle())     return false;

    *out = DL_I2C_receiveControllerData(I2C1);
    return true;
}

bool bq_read_word(uint8_t reg, uint16_t *out)
{
    if (!i2c_wait_idle()) return false;
    DL_I2C_fillControllerTXFIFO(I2C1, &reg, 1);
    DL_I2C_startControllerTransfer(I2C1, BQ34Z100_ADDR,
        DL_I2C_CONTROLLER_DIRECTION_TX, 1);
    if (!i2c_wait_not_busy()) return false;
    if (!i2c_no_error())      return false;
    if (!i2c_wait_idle())     return false;

    DL_I2C_startControllerTransfer(I2C1, BQ34Z100_ADDR,
        DL_I2C_CONTROLLER_DIRECTION_RX, 2);
    if (!i2c_wait_not_busy()) return false;
    if (!i2c_no_error())      return false;
    if (!i2c_wait_idle())     return false;

    uint8_t lo = DL_I2C_receiveControllerData(I2C1);
    uint8_t hi = DL_I2C_receiveControllerData(I2C1);
    *out = (uint16_t)lo | ((uint16_t)hi << 8);
    return true;
}

bool bq_control_cmd(uint16_t subcmd)
{
    return bq_write_word_raw(BQ_CMD_CONTROL,
        (uint8_t)(subcmd & 0xFF),
        (uint8_t)(subcmd >> 8));
}

/* ════════════════════════════════════════════════════════════
 * Debug helper
 * ════════════════════════════════════════════════════════════ */

static void bq_print_seal_state(void)
{
    bq_control_cmd(BQ_SUBCMD_CONTROL_STATUS);
    delay_cycles(1600000);
    uint16_t status = 0;
    bq_read_word(BQ_CMD_CONTROL, &status);
    uint8_t sec = (status >> 14) & 0x03;
    printf("Control Status: 0x%04X  SEC=%u (%s)\r\n", status, sec,
        sec == 0 ? "Full Access" :
        sec == 1 ? "Unsealed" :
                   "Sealed");
}

/* ════════════════════════════════════════════════════════════
 * Data Flash block read / write
 * ════════════════════════════════════════════════════════════ */

/*
 * BQ_DF_CLASS  (0x3E) — write class ID here to select the block
 * BQ_DF_BLOCK  (0x3F) — write block number here
 * BQ_DF_BUF    (0x40-0x5F) — 32-byte data buffer
 * BQ_DF_CHKSUM (0x60) — write computed checksum here
 * BQ_DF_LEN    (0x61) — writing 0x00 enables RAM mode;
 *                        writing 0x24 (36) commits the block to NVM
 *
 * IMPORTANT: 0x61 serves dual purpose.
 *   - Write 0x00 → enters Data Flash RAM access mode (bq_enter_df_access)
 *   - Write 0x24 → commits current buffer to NVM (after checksum is written)
 * Do NOT call bq_enter_df_access() between writes within a configure
 * sequence — it resets the mode and corrupts the pending write.
 */

#define BQ_DF_LEN_ENABLE_RAM  0x00
#define BQ_DF_LEN_COMMIT_NVM  0x24   /* 32 data bytes + 4 overhead = 36 */

static bool bq_read_df_block(uint8_t class_id, uint8_t block_num,
                              uint8_t *buf)
{
    if (!bq_write_byte(BQ_DF_CLASS, class_id)) return false;
    delay_cycles(320000);

    if (!bq_write_byte(BQ_DF_BLOCK, block_num)) return false;
    delay_cycles(320000);

    for (uint8_t i = 0; i < 32; i++) {
        if (!bq_read_byte(BQ_DF_BUF_BASE + i, &buf[i])) return false;
    }
    return true;
}

/*
 * Write a 32-byte block to Data Flash and commit to NVM.
 * Caller must have already called bq_enter_df_access() once
 * before the first write — do NOT call it again between blocks.
 */
static bool bq_write_df_block(uint8_t class_id, uint8_t block_num,
                               uint8_t *new_buf)
{
    printf("  DF write: class=%u block=%u\r\n", class_id, block_num);

    /* Re-enable RAM access mode */
    if (!bq_write_byte(BQ_DF_LEN, BQ_DF_LEN_ENABLE_RAM))
        { printf("  FAIL: re-enable RAM mode\r\n"); return false; }
    delay_cycles(320000);

    /* Select the block */
    if (!bq_write_byte(BQ_DF_CLASS, class_id))
        { printf("  FAIL: write class_id\r\n"); return false; }
    delay_cycles(320000);

    if (!bq_write_byte(BQ_DF_BLOCK, block_num))
        { printf("  FAIL: write block_num\r\n"); return false; }
    delay_cycles(320000);

    /* Write 32 bytes */
    for (uint8_t i = 0; i < 32; i++) {
        if (!bq_write_byte(BQ_DF_BUF_BASE + i, new_buf[i])) {
            printf("  FAIL: write buf byte %u\r\n", i);
            return false;
        }
    }
    printf("  all 32 buf bytes written OK\r\n");

    /* Read back all 32 bytes to compute checksum from what the
     * gauge actually has — some bytes may be read-only         */
    uint8_t verify[32];
    for (uint8_t i = 0; i < 32; i++) {
        if (!bq_read_byte(BQ_DF_BUF_BASE + i, &verify[i])) {
            printf("  FAIL: readback byte %u\r\n", i);
            return false;
        }
        if (verify[i] != new_buf[i]) {
            printf("  MISMATCH byte[%u]: wrote 0x%02X got 0x%02X\r\n",
                i, new_buf[i], verify[i]);
        }
    }

    /* Compute checksum from what the gauge actually has */
    uint8_t gauge_sum = 0;
    for (uint8_t i = 0; i < 32; i++) gauge_sum += verify[i];
    uint8_t gauge_checksum = 255 - gauge_sum;
    printf("  gauge checksum=0x%02X\r\n", gauge_checksum);

    /* Write checksum */
    if (!bq_write_byte(BQ_DF_CHECKSUM, gauge_checksum))
        { printf("  FAIL: write checksum\r\n"); return false; }
    delay_cycles(6400000);  /* 200ms before commit */

    /* Verify still in Full Access before committing */
    printf("  attempting commit...\r\n");
    bq_print_seal_state();

    /* Commit to NVM */
    if (!bq_write_byte(BQ_DF_LEN, BQ_DF_LEN_COMMIT_NVM))
        { printf("  FAIL: commit write\r\n"); return false; }
    delay_cycles(6400000);  /* 200ms NVM write time */

    /* Verify after commit — class 64 auto-populates derived bytes
     * so its checksum will change after commit, which is expected  */
    uint8_t readback = 0;
    if (!bq_read_byte(BQ_DF_CHECKSUM, &readback))
        { printf("  FAIL: post-commit readback\r\n"); return false; }

    if (readback != gauge_checksum) {
        printf("  post-commit checksum changed 0x%02X->0x%02X "
               "(gauge auto-populated derived values — OK)\r\n",
               gauge_checksum, readback);
    } else {
        printf("  post-commit readback=0x%02X OK\r\n", readback);
    }

    return true;
}

static void bq_wake(void)
{
    (void)bq_write_byte(0x00, 0x00);  /* NACK expected — cast to void */
    delay_cycles(32000000);
    printf("  wake sent\r\n");
}

/* ════════════════════════════════════════════════════════════
 * Helpers
 * ════════════════════════════════════════════════════════════ */

static void put_u16_be(uint8_t *buf, uint8_t offset, uint16_t val)
{
    buf[offset]     = (uint8_t)(val >> 8);
    buf[offset + 1] = (uint8_t)(val & 0xFF);
}

static bool bq_unseal_full_access(void)
{
    /* Step 1: Unseal */
    if (!bq_control_cmd(BQ_SUBCMD_UNSEAL_1)) return false;
    delay_cycles(3200000);
    if (!bq_control_cmd(BQ_SUBCMD_UNSEAL_2)) return false;
    delay_cycles(3200000);

    /* Step 2: Full Access (required for Data Flash writes) */
    if (!bq_control_cmd(0xFFFF)) return false;
    delay_cycles(3200000);
    if (!bq_control_cmd(0xFFFF)) return false;
    delay_cycles(3200000);

    return true;
}

/* ════════════════════════════════════════════════════════════
 * Pack configuration
 * ════════════════════════════════════════════════════════════ */

static bool bq_configure_pack(void)
{
    uint8_t block[32];

    /* ── Class 48: Gas Gauging parameters ── */
    printf("cfg: writing class 48...\r\n");
    if (!bq_read_df_block(48, 0, block))
        { printf("FAIL: read class 48\r\n"); return false; }
    put_u16_be(block, 0,  BQ_DESIGN_CAPACITY_MAH);
    put_u16_be(block, 2,  BQ_DESIGN_ENERGY_MWH);
    put_u16_be(block, 6,  BQ_CHARGE_VOLTAGE_MV);
    put_u16_be(block, 10, BQ_TERMINATE_VOLTAGE_MV);
    put_u16_be(block, 16, BQ_TAPER_CURRENT_MA);
    if (!bq_write_df_block(48, 0, block))
        { printf("FAIL: write class 48\r\n"); return false; }
    delay_cycles(3200000);

    /* ── Class 64: Pack Configuration ── */
    printf("cfg: writing class 64...\r\n");
    if (!bq_read_df_block(64, 0, block))
        { printf("FAIL: read class 64\r\n"); return false; }
    printf("  class 64 full block before:\r\n");
    for (uint8_t i = 0; i < 32; i++) {
        printf("    [%02u] 0x%02X\r\n", i, block[i]);
    }
    block[0] = block[0] | BQ_PACK_CFG_VOLTSEL;                       /* VOLTSEL = 1 */
    block[1] = (block[1] & 0xF0) | (uint8_t)(BQ_SERIES_CELLS - 1);  /* series cells */
    printf("  class 64 raw[0:1] after:  0x%02X 0x%02X\r\n", block[0], block[1]);
    if (!bq_write_df_block(64, 0, block))
        { printf("FAIL: write class 64\r\n"); return false; }
    delay_cycles(3200000);

    /* Read back class 64 to verify */
    printf("  class 64 full block after commit:\r\n");
    uint8_t verify[32];
    if (!bq_write_byte(BQ_DF_LEN, BQ_DF_LEN_ENABLE_RAM)) return false;
    delay_cycles(320000);
    if (bq_read_df_block(64, 0, verify)) {
        for (uint8_t i = 0; i < 32; i++) {
            printf("    [%02u] 0x%02X%s\r\n", i, verify[i],
                verify[i] != block[i] ? "  <-- CHANGED" : "");
        }
    }

    /* ── Class 68: Current Measurement (sense resistor only) ── */
    printf("cfg: writing class 68...\r\n");
    if (!bq_read_df_block(68, 0, block))
        { printf("FAIL: read class 68\r\n"); return false; }
    printf("  class 68 full block before:\r\n");
    for (uint8_t i = 0; i < 32; i++) {
        printf("    [%02u] 0x%02X\r\n", i, block[i]);
    }
    put_u16_be(block, 0, BQ_SENSE_RESISTOR_TENTH_MOHM);
    if (!bq_write_df_block(68, 0, block))
        { printf("FAIL: write class 68\r\n"); return false; }
    delay_cycles(3200000);

    /* Read back class 68 to verify */
    printf("  class 68 full block after commit:\r\n");
    uint8_t verify68[32];
    if (!bq_write_byte(BQ_DF_LEN, BQ_DF_LEN_ENABLE_RAM)) return false;
    delay_cycles(320000);
    if (bq_read_df_block(68, 0, verify68)) {
        for (uint8_t i = 0; i < 32; i++) {
            printf("    [%02u] 0x%02X%s\r\n", i, verify68[i],
                verify68[i] != block[i] ? "  <-- CHANGED" : "");
        }
        uint16_t actual_sense = ((uint16_t)verify68[0] << 8) | verify68[1];
        printf("  actual sense resistor = %u tenths mOhm\r\n", actual_sense);
    }

    /* ── Class 104: Calibration Data — Voltage Divider ── */
    printf("cfg: writing class 104...\r\n");
    if (!bq_read_df_block(104, 0, block))
        { printf("FAIL: read class 104\r\n"); return false; }
    printf("  class 104 raw[0:5] before: %02X %02X %02X %02X %02X %02X\r\n",
        block[0], block[1], block[2], block[3], block[4], block[5]);
    put_u16_be(block, 4, BQ_VOLTAGE_DIVIDER_VAL);
    if (!bq_write_df_block(104, 0, block))
        { printf("FAIL: write class 104\r\n"); return false; }
    delay_cycles(3200000);

    /* Read back class 104 to verify */
    uint8_t verify104[32];
    if (!bq_write_byte(BQ_DF_LEN, BQ_DF_LEN_ENABLE_RAM)) return false;
    delay_cycles(320000);
    if (bq_read_df_block(104, 0, verify104)) {
        printf("  class 104 raw[0:5] after commit: %02X %02X %02X %02X %02X %02X\r\n",
            verify104[0], verify104[1], verify104[2],
            verify104[3], verify104[4], verify104[5]);
        uint16_t actual_vdiv = ((uint16_t)verify104[4] << 8) | verify104[5];
        printf("  actual Voltage Divider = %u (expect %u)\r\n",
            actual_vdiv, BQ_VOLTAGE_DIVIDER_VAL);
    }

    /* ── Hardware RESET so VOLTSEL takes effect ── */
    printf("cfg: sending hardware RESET...\r\n");
    if (!bq_control_cmd(0x0041))
        { printf("FAIL: RESET\r\n"); return false; }
    delay_cycles(96000000);  /* 3s reboot */

    /* Re-wake and re-unseal after hardware reset */
    printf("cfg: waking and unsealing after RESET...\r\n");
    bq_wake();
    if (!bq_unseal_full_access())
        { printf("FAIL: unseal post-RESET\r\n"); return false; }

    /* Verify class 64 survived the hardware RESET */
    printf("cfg: verifying class 64 after RESET...\r\n");
    if (!bq_write_byte(BQ_DF_LEN, BQ_DF_LEN_ENABLE_RAM)) return false;
    delay_cycles(320000);
    uint8_t post_reset_64[32];
    if (bq_read_df_block(64, 0, post_reset_64)) {
        printf("  [00]=0x%02X (expect 0x20, VOLTSEL bit 5 set)\r\n", post_reset_64[0]);
        printf("  [01]=0x%02X (expect 0x0C, 13 series cells)\r\n", post_reset_64[1]);
        if (post_reset_64[0] & BQ_PACK_CFG_VOLTSEL)
            printf("  VOLTSEL = 1 OK\r\n");
        else
            printf("  VOLTSEL = 0 FAIL — bit was lost after RESET\r\n");
    }

    /* ── Start Impedance Track ── */
    printf("cfg: sending IT_ENABLE...\r\n");
    if (!bq_control_cmd(BQ_SUBCMD_IT_ENABLE))
        { printf("FAIL: IT_ENABLE\r\n"); return false; }
    delay_cycles(1600000);

    /* ── Final SOFT_RESET ── */
    printf("cfg: sending SOFT_RESET...\r\n");
    if (!bq_control_cmd(BQ_SUBCMD_SOFT_RESET))
        { printf("FAIL: SOFT_RESET\r\n"); return false; }
    delay_cycles(160000000);

    return true;
}

/* ════════════════════════════════════════════════════════════
 * Public API
 * ════════════════════════════════════════════════════════════ */



bool bq_force_reconfigure(void)
{
    printf("Force reset: waking gauge...\r\n");
    bq_wake();

    printf("Force reset: unsealing...\r\n");
    if (!bq_unseal_full_access())
        { printf("FAIL: unseal pre-reset\r\n"); return false; }

    printf("Force reset: sending FULL_RESET...\r\n");
    if (!bq_control_cmd(BQ_SUBCMD_FULL_RESET))
        { printf("FAIL: FULL_RESET\r\n"); return false; }
    delay_cycles(64000000);  /* 2s */

    printf("Force reset: waking after reset...\r\n");
    bq_wake();

    printf("Force reset: done, unsealing again...\r\n");
    if (!bq_unseal_full_access())
        { printf("FAIL: unseal post-reset\r\n"); return false; }

    bq_print_seal_state();

    printf("Force reset: reconfiguring...\r\n");
    return bq_configure_pack();
}

bool bq_init(void)
{
    delay_cycles(96000000);  /* 3s boot wait */

    printf("bq_init: waking gauge...\r\n");
    bq_wake();

    printf("bq_init: unsealing...\r\n");
    if (!bq_unseal_full_access()) {
        printf("FAIL: bq_unseal\r\n");
        return false;
    }

    /* Enter DF access to read current config */
    if (!bq_write_byte(BQ_DF_LEN, BQ_DF_LEN_ENABLE_RAM)) {
        printf("FAIL: df_access\r\n");
        return false;
    }
    delay_cycles(3200000);

    /* Read and verify class 48 */
    printf("bq_init: reading class 48...\r\n");
    uint8_t block[32];
    if (!bq_read_df_block(48, 0, block)) {
        printf("FAIL: read class 48\r\n");
        return false;
    }
    uint16_t stored_cap = ((uint16_t)block[0] << 8) | block[1];
    printf("bq_init: Design Capacity = %u mAh (expect %u)\r\n",
        stored_cap, BQ_DESIGN_CAPACITY_MAH);

    /* Read and verify class 64 */
    printf("bq_init: reading class 64...\r\n");
    uint8_t block64[32];
    if (!bq_read_df_block(64, 0, block64)) {
        printf("FAIL: read class 64\r\n");
        return false;
    }
    uint8_t stored_cells = (block64[1] & 0x0F) + 1;
    bool voltsel_set = (block64[0] & BQ_PACK_CFG_VOLTSEL) != 0;
    printf("bq_init: Series cells = %u (expect %u)\r\n",
        stored_cells, BQ_SERIES_CELLS);
    printf("bq_init: VOLTSEL = %u (expect 1)\r\n", voltsel_set ? 1 : 0);

    /* Read and verify class 68 */
    printf("bq_init: reading class 68...\r\n");
    uint8_t block68[32];
    if (!bq_read_df_block(68, 0, block68)) {
        printf("FAIL: read class 68\r\n");
        return false;
    }
    uint16_t stored_sense = ((uint16_t)block68[0] << 8) | block68[1];
    printf("bq_init: Sense resistor = %u tenths mOhm (expect %u)\r\n",
        stored_sense, BQ_SENSE_RESISTOR_TENTH_MOHM);

    /* Read and verify class 104 */
    printf("bq_init: reading class 104...\r\n");
    uint8_t block104[32];
    if (!bq_read_df_block(104, 0, block104)) {
        printf("FAIL: read class 104\r\n");
        return false;
    }
    uint16_t stored_vdiv = ((uint16_t)block104[4] << 8) | block104[5];
    printf("bq_init: Voltage Divider = %u (expect %u)\r\n",
        stored_vdiv, BQ_VOLTAGE_DIVIDER_VAL);

    bool configured = (stored_cap   == BQ_DESIGN_CAPACITY_MAH)      &&
                      (stored_cells == BQ_SERIES_CELLS)              &&
                      (stored_sense == BQ_SENSE_RESISTOR_TENTH_MOHM) &&
                      (stored_vdiv  == BQ_VOLTAGE_DIVIDER_VAL)       &&
                      voltsel_set;

    if (!configured) {
        printf("bq_init: configuration needed, running bq_configure_pack...\r\n");
        if (!bq_configure_pack()) {
            printf("FAIL: bq_configure_pack\r\n");
            return false;
        }
    } else {
        printf("bq_init: all parameters correct, skipping configuration\r\n");
    }

    printf("bq_init: done\r\n");
    return true;
}

bool bq_read_all(BQ_Data_t *d)
{
    uint16_t raw;

    if (!bq_read_word(BQ_CMD_STATE_OF_CHARGE, &raw)) return false;
    d->soc_pct = (uint8_t)(raw & 0xFF);

    if (!bq_read_word(BQ_CMD_STATE_OF_HEALTH, &raw)) return false;
    d->soh_pct = (uint8_t)(raw & 0xFF);

    if (!bq_read_word(BQ_CMD_REMAINING_CAP, &raw)) return false;
    d->remaining_mah = raw;

    if (!bq_read_word(BQ_CMD_FULL_CHARGE_CAP, &raw)) return false;
    d->full_cap_mah = raw;

    if (!bq_read_word(BQ_CMD_VOLTAGE, &raw)) return false;
    d->voltage_mv = raw;

    if (!bq_read_word(BQ_CMD_AVG_CURRENT, &raw)) return false;
    d->current_ma = (int16_t)raw;

    if (!bq_read_word(BQ_CMD_TEMPERATURE, &raw)) return false;
    d->temperature_dc = (int16_t)(raw - 2731);

    if (!bq_read_word(BQ_CMD_TIME_TO_EMPTY, &raw)) return false;
    d->tte_min = raw;

    if (!bq_read_word(BQ_CMD_TIME_TO_FULL, &raw)) return false;
    d->ttf_min = raw;

    if (!bq_read_word(BQ_CMD_FLAGS, &raw)) return false;
    d->flags = raw;

    return true;
}