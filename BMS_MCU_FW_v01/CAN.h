#ifndef CAN_H_
#define CAN_H_

#include <stdint.h>

/* ── BMS node configuration ── */
#define CAN_BMS_CONTROLLER_ID       10U
#define CAN_BMS_CELL_COUNT          13U
#define CAN_BMS_TEMP_SENSOR_COUNT    3U

/* ── VESC buffer/process packet types (bldc datatypes.h CAN_PACKET_ID) ── */
#define CAN_PACKET_FILL_RX_BUFFER        0x05U   /* 5  */
#define CAN_PACKET_PROCESS_RX_BUFFER     0x07U   /* 7  */
#define CAN_PACKET_PROCESS_SHORT_BUFFER  0x08U   /* 8  */

/* ── VESC BMS packet types (bldc datatypes.h CAN_PACKET_ID) ── */
#define CAN_PACKET_BMS_V_TOT             0x26U   /* 38 */
#define CAN_PACKET_BMS_I                 0x27U   /* 39 */
#define CAN_PACKET_BMS_AH_WH             0x28U   /* 40 */
#define CAN_PACKET_BMS_V_CELL            0x29U   /* 41 */
#define CAN_PACKET_BMS_BAL               0x2AU   /* 42 */
#define CAN_PACKET_BMS_TEMPS             0x2BU   /* 43 */
#define CAN_PACKET_BMS_SOC_SOH_TEMP_STAT 0x2DU   /* 45 */
#define CAN_PACKET_BMS_STATUS_1          0x40U   /* 64 */
#define CAN_PACKET_BMS_STATUS_2          0x41U   /* 65 */
#define CAN_PACKET_PING                  0x11U   /* 17 */
#define CAN_PACKET_PONG                  0x12U   /* 18 */

/* ── COMM command IDs ── */
#define COMM_FW_VERSION                  0x00U

/* ── Hardware type (PONG + COMM_FW_VERSION) ── */
#define HW_TYPE_VESC_BMS                 1U

/* CAN extended ID = (packet_type << 8) | controller_id */
#define CAN_BMS_ID(pkt)  (((uint32_t)(pkt) << 8U) | CAN_BMS_CONTROLLER_ID)

/* ── Public API ── */
void CAN_BMS_send_vtot(void);
void CAN_BMS_send_current(void);
void CAN_BMS_send_vcell(void);
void CAN_BMS_send_bal(void);
void CAN_BMS_send_temps(void);
void CAN_BMS_send_soc_soh_stat(void);
void CAN_BMS_send_all(void);
void CAN_BMS_handle_rx(uint32_t id, uint8_t *data, uint8_t dlc);

#endif /* CAN_H_ */
