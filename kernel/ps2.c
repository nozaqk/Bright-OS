/*
 * Polled i8042 keyboard driver (ADR 0018).
 */

#include "ps2.h"

#include "ioport.h"

#define PS2_DATA       0x60
#define PS2_STATUS     0x64   /* read: status; write: controller command */

#define ST_OUT_FULL    0x01u  /* output buffer has a byte for the host */
#define ST_IN_FULL     0x02u  /* input buffer still holds a byte for the controller */
#define ST_AUX         0x20u  /* the byte in the output buffer came from the second port */

#define CMD_READ_CFG   0x20u
#define CMD_WRITE_CFG  0x60u
#define CMD_DIS_PORT1  0xADu
#define CMD_EN_PORT1   0xAEu
#define CMD_DIS_PORT2  0xA7u
#define CMD_TEST_PORT1 0xABu
#define CMD_SELF_TEST  0xAAu

#define CFG_IRQ1       0x01u
#define CFG_IRQ12      0x02u
#define CFG_PORT1_OFF  0x10u  /* clock disabled */
#define CFG_TRANSLATE  0x40u  /* translate set 2 to set 1 */

#define KBD_RESET      0xFFu
#define KBD_ENABLE     0xF4u
#define KBD_ACK        0xFAu
#define KBD_BAT_OK     0xAAu
#define CTRL_SELF_OK   0x55u

#define SPIN_LIMIT     20000000u

static int wait_write(void)
{
    uint64_t i;

    for (i = 0; i < SPIN_LIMIT; i++) {
        if ((io_in8(PS2_STATUS) & ST_IN_FULL) == 0) {
            return 0;
        }
    }
    return -1;
}

static int wait_read(void)
{
    uint64_t i;

    for (i = 0; i < SPIN_LIMIT; i++) {
        if (io_in8(PS2_STATUS) & ST_OUT_FULL) {
            return 0;
        }
    }
    return -1;
}

static int send_cmd(uint8_t c)
{
    if (wait_write() != 0) {
        return -1;
    }
    io_out8(PS2_STATUS, c);
    return 0;
}

static int send_data(uint8_t d)
{
    if (wait_write() != 0) {
        return -1;
    }
    io_out8(PS2_DATA, d);
    return 0;
}

static int read_data(uint8_t *out)
{
    if (wait_read() != 0) {
        return -1;
    }
    *out = io_in8(PS2_DATA);
    return 0;
}

/* Sends one byte to the keyboard and waits for its acknowledgement. */
static int kbd_command(uint8_t d)
{
    uint8_t b;

    if (send_data(d) != 0 || read_data(&b) != 0 || b != KBD_ACK) {
        return -1;
    }
    return 0;
}

int ps2_init(void)
{
    uint8_t cfg;
    uint8_t b;
    int i;

    if (send_cmd(CMD_DIS_PORT1) != 0 || send_cmd(CMD_DIS_PORT2) != 0) {
        return -1;
    }
    for (i = 0; i < 16 && (io_in8(PS2_STATUS) & ST_OUT_FULL); i++) {
        (void)io_in8(PS2_DATA);
    }

    if (send_cmd(CMD_READ_CFG) != 0 || read_data(&cfg) != 0) {
        return -1;
    }
    cfg = (uint8_t)((cfg & ~(CFG_IRQ1 | CFG_IRQ12 | CFG_PORT1_OFF)) | CFG_TRANSLATE);
    if (send_cmd(CMD_WRITE_CFG) != 0 || send_data(cfg) != 0) {
        return -1;
    }

    if (send_cmd(CMD_SELF_TEST) != 0 || read_data(&b) != 0 || b != CTRL_SELF_OK) {
        return -1;
    }
    if (send_cmd(CMD_TEST_PORT1) != 0 || read_data(&b) != 0 || b != 0) {
        return -1;
    }

    if (send_cmd(CMD_EN_PORT1) != 0) {
        return -1;
    }
    /* Reset: ack, then the self test result; then enable scanning. */
    if (send_data(KBD_RESET) != 0 || read_data(&b) != 0 || b != KBD_ACK) {
        return -1;
    }
    if (read_data(&b) != 0 || b != KBD_BAT_OK) {
        return -1;
    }
    return kbd_command(KBD_ENABLE);
}

int ps2_poll(struct ps2_state *st, char *out)
{
    uint8_t status;

    while (((status = io_in8(PS2_STATUS)) & ST_OUT_FULL) != 0) {
        uint8_t code = io_in8(PS2_DATA);

        if (status & ST_AUX) {
            continue;
        }
        if (ps2_translate(st, code, out)) {
            return 1;
        }
    }
    return 0;
}
