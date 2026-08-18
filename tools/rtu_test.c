/* Console diagnostic: scan parity/DTR combinations over Modbus RTU. */
#include <modbus.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

/* Pre-configure DTR/RTS on the port; settings persist for the next open. */
static void preset_dtr_rts(const char *port, int enable)
{
    HANDLE h = CreateFileA(port, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                           OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        printf("  [preset] can't open %s (err %lu)\n", port, GetLastError());
        return;
    }
    DCB dcb;
    dcb.DCBlength = sizeof(DCB);
    if (GetCommState(h, &dcb)) {
        dcb.fDtrControl = enable ? DTR_CONTROL_ENABLE : DTR_CONTROL_DISABLE;
        dcb.fRtsControl = enable ? RTS_CONTROL_ENABLE : RTS_CONTROL_DISABLE;
        if (!SetCommState(h, &dcb))
            printf("  [preset] SetCommState failed (err %lu)\n", GetLastError());
    }
    CloseHandle(h);
}

static int try_read(const char *port, int baud, char parity, int slave, int addr, int dtr)
{
    printf("--- baud=%d parity=%c slave=%d dtr=%s ---\n",
           baud, parity, slave, dtr ? "ON" : "OFF");
    preset_dtr_rts(port, dtr);

    modbus_t *ctx = modbus_new_rtu(port, baud, parity, 8, 1);
    if (!ctx) {
        printf("  new_rtu failed: %s\n", modbus_strerror(errno));
        return 0;
    }
    modbus_set_slave(ctx, slave);
    modbus_set_response_timeout(ctx, 0, 500000); /* 500 ms */

    if (modbus_connect(ctx) == -1) {
        printf("  connect failed: %s\n", modbus_strerror(errno));
        modbus_free(ctx);
        return 0;
    }
    modbus_set_socket(ctx, 1);

    int got_response = 0;

    uint8_t bits[8] = {0};
    errno = 0;
    int rc = modbus_read_bits(ctx, addr, 1, bits);
    printf("  read_bits rc=%d errno=%d (%s) value=%d\n",
           rc, errno, modbus_strerror(errno), bits[0]);
    if (rc != -1 || (errno != ETIMEDOUT && errno != 0))
        got_response = 1;

    uint16_t regs[8] = {0};
    errno = 0;
    rc = modbus_read_registers(ctx, addr, 1, regs);
    printf("  read_regs rc=%d errno=%d (%s) value=%u\n",
           rc, errno, modbus_strerror(errno), regs[0]);
    if (rc != -1 || (errno != ETIMEDOUT && errno != 0))
        got_response = 1;

    modbus_close(ctx);
    modbus_free(ctx);

    if (got_response)
        printf("  >>> DEVICE RESPONDED <<<\n");
    return got_response;
}

/* Pre-set RTS/DTR mode; the driver keeps DCB between opens. */
static void preset_line_control(const char *port, DWORD dtrMode, DWORD rtsMode)
{
    HANDLE h = CreateFileA(port, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                           OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return;
    DCB dcb;
    dcb.DCBlength = sizeof(DCB);
    if (GetCommState(h, &dcb)) {
        dcb.fDtrControl = dtrMode;
        dcb.fRtsControl = rtsMode;
        SetCommState(h, &dcb);
    }
    CloseHandle(h);
}

static int g_stop_bits = 1;
static int g_addr = 0;

/* Fast probe: single FC03 read with a short timeout. Returns 1 on any reply. */
static int probe(const char *port, int baud, char parity, int slave)
{
    modbus_t *ctx = modbus_new_rtu(port, baud, parity, 8, g_stop_bits);
    if (!ctx)
        return 0;
    modbus_set_slave(ctx, slave);
    modbus_set_response_timeout(ctx, 0, 200000); /* 200 ms */
    if (modbus_connect(ctx) == -1) {
        modbus_free(ctx);
        return 0;
    }
    modbus_set_socket(ctx, 1);

    uint16_t regs[4] = {0};
    errno = 0;
    int rc = modbus_read_registers(ctx, g_addr, 1, regs);
    int responded = (rc != -1) || (errno != ETIMEDOUT && errno != 0);
    if (responded)
        printf(">>> RESPONSE: baud=%d parity=%c slave=%d addr=%d rc=%d errno=%d (%s) value=%u\n",
               baud, parity, slave, g_addr, rc, errno, modbus_strerror(errno), regs[0]);
    modbus_close(ctx);
    modbus_free(ctx);
    return responded;
}

int main(int argc, char *argv[])
{
    const char *port = argc > 1 ? argv[1] : "COM3";

    if (argc > 2 && strcmp(argv[2], "tcp") == 0) {
        /* usage: rtu_test <ip> tcp [tcp_port] [slave] [addr] */
        int tcp_port = argc > 3 ? atoi(argv[3]) : 502;
        int slave = argc > 4 ? atoi(argv[4]) : 1;
        int addr = argc > 5 ? atoi(argv[5]) : 122;
        printf("TCP %s:%d slave=%d addr=%d\n", port, tcp_port, slave, addr);
        modbus_t *ctx = modbus_new_tcp(port, tcp_port);
        if (!ctx) return 1;
        modbus_set_debug(ctx, TRUE);
        modbus_set_slave(ctx, slave);
        modbus_set_response_timeout(ctx, 1, 0);
        if (modbus_connect(ctx) == -1) {
            printf("connect failed: %s\n", modbus_strerror(errno));
            modbus_free(ctx);
            return 1;
        }
        printf("connected!\n");
        uint16_t regs[4] = {0};
        errno = 0;
        int rc = modbus_read_registers(ctx, addr, 1, regs);
        printf("FC03 rc=%d errno=%d (%s) value=%u\n",
               rc, errno, modbus_strerror(errno), regs[0]);
        errno = 0;
        rc = modbus_read_input_registers(ctx, addr, 1, regs);
        printf("FC04 rc=%d errno=%d (%s) value=%u\n",
               rc, errno, modbus_strerror(errno), regs[0]);
        modbus_close(ctx);
        modbus_free(ctx);
        return 0;
    }

    if (argc > 2 && strcmp(argv[2], "coils") == 0) {
        int baud = argc > 3 ? atoi(argv[3]) : 115200;
        int slave = argc > 4 ? atoi(argv[4]) : 53;
        modbus_t *ctx = modbus_new_rtu(port, baud, 'N', 8, 2);
        if (!ctx) return 1;
        modbus_set_debug(ctx, TRUE);
        modbus_set_slave(ctx, slave);
        modbus_set_response_timeout(ctx, 0, 500000);
        if (modbus_connect(ctx) == -1) {
            printf("connect failed: %s\n", modbus_strerror(errno));
            modbus_free(ctx);
            return 1;
        }
        modbus_set_socket(ctx, 1);

        uint8_t bits[8] = {0};
        printf("=== read 2 bits from addr 0 (one request) ===\n");
        int rc = modbus_read_bits(ctx, 0, 2, bits);
        printf("rc=%d coil0=%d coil1=%d\n\n", rc, bits[0], bits[1]);

        printf("=== read 1 bit from addr 0 ===\n");
        rc = modbus_read_bits(ctx, 0, 1, bits);
        printf("rc=%d value=%d\n\n", rc, bits[0]);

        printf("=== read 1 bit from addr 1 ===\n");
        rc = modbus_read_bits(ctx, 1, 1, bits);
        printf("rc=%d value=%d\n", rc, bits[0]);

        modbus_close(ctx);
        modbus_free(ctx);
        return 0;
    }

    if (argc > 2 && strcmp(argv[2], "probe") == 0) {
        int baud = argc > 3 ? atoi(argv[3]) : 115200;
        int slave = argc > 4 ? atoi(argv[4]) : 53;
        g_stop_bits = argc > 5 ? atoi(argv[5]) : 2;
        g_addr = argc > 6 ? atoi(argv[6]) : 20;
        printf("probe %s baud=%d slave=%d 8N%d addr=%d\n",
               port, baud, slave, g_stop_bits, g_addr);
        fflush(stdout);
        if (probe(port, baud, 'N', slave))
            return 0;
        printf("No response.\n");
        return 1;
    }

    if (argc > 2 && strcmp(argv[2], "scan") == 0) {
        const int bauds[] = {4800, 9600, 19200, 38400, 57600, 115200};
        const char parities[] = {'N', 'E'};
        int found = 0;
        for (int b = 0; b < 6; ++b) {
            for (int p = 0; p < 2; ++p) {
                printf("scanning baud=%d parity=%c slaves 1..10...\n",
                       bauds[b], parities[p]);
                fflush(stdout);
                for (int s = 1; s <= 10; ++s)
                    found += probe(port, bauds[b], parities[p], s);
            }
        }
        printf(found ? "Scan done, responses above.\n" : "Scan done: NO responses.\n");
        return found ? 0 : 1;
    }

    if (argc > 2 && strcmp(argv[2], "rts") == 0) {
        int baud = argc > 3 ? atoi(argv[3]) : 9600;
        int slave = argc > 4 ? atoi(argv[4]) : 1;
        struct { const char *name; DWORD dtr; DWORD rts; } modes[] = {
            {"DTR=EN  RTS=TOGGLE", DTR_CONTROL_ENABLE, RTS_CONTROL_TOGGLE},
            {"DTR=DIS RTS=TOGGLE", DTR_CONTROL_DISABLE, RTS_CONTROL_TOGGLE},
            {"DTR=EN  RTS=EN",     DTR_CONTROL_ENABLE, RTS_CONTROL_ENABLE},
            {"DTR=EN  RTS=DIS",    DTR_CONTROL_ENABLE, RTS_CONTROL_DISABLE},
            {"DTR=DIS RTS=EN",     DTR_CONTROL_DISABLE, RTS_CONTROL_ENABLE},
            {"DTR=DIS RTS=DIS",    DTR_CONTROL_DISABLE, RTS_CONTROL_DISABLE},
        };
        for (int m = 0; m < 6; ++m) {
            printf("--- %s ---\n", modes[m].name);
            fflush(stdout);
            preset_line_control(port, modes[m].dtr, modes[m].rts);
            for (char par = 0; par < 2; ++par)
                if (probe(port, baud, par ? 'E' : 'N', slave)) {
                    printf(">>> WORKS with %s\n", modes[m].name);
                    return 0;
                }
        }
        printf("No response in any RTS/DTR mode.\n");
        return 1;
    }

    int baud = argc > 2 ? atoi(argv[2]) : 9600;
    int slave = argc > 3 ? atoi(argv[3]) : 1;
    int addr = argc > 4 ? atoi(argv[4]) : 0;

    const char parities[] = {'N', 'E', 'O'};
    for (int d = 0; d <= 1; ++d)
        for (int p = 0; p < 3; ++p)
            if (try_read(port, baud, parities[p], slave, addr, d))
                return 0;

    printf("No response in any combination.\n");
    return 1;
}
