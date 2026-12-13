/*
 * cockpit_gw - Lightweight QNX OS 8.0 HTTP/JSON Gateway for /dev/edr
 *
 * Serves /api/status, /api/verify, /api/trigger, /api/tamper, /api/scenario/<0..3>
 * over TCP port 8090 so the SDV Digital Cockpit UI can inspect and drive /dev/edr.
 */
#include "edr_abi.h"

#include <arpa/inet.h>
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static void send_json(int cfd, int status, const char *body) {
    char hdr[256];
    int hlen = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: application/json\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n\r\n",
        status, (status == 200) ? "OK" : "ERROR", strlen(body));
    ssize_t u1 = write(cfd, hdr, (size_t)hlen);
    ssize_t u2 = write(cfd, body, strlen(body));
    (void)u1; (void)u2;
}

static void handle_client(int cfd, int edr_fd) {
    char req[1024];
    ssize_t n = read(cfd, req, sizeof(req) - 1);
    if (n <= 0) return;
    req[n] = '\0';

    char body[2048];
    if (strstr(req, "GET /api/status") == req) {
        edr_status_t st;
        memset(&st, 0, sizeof(st));
        if (devctl(edr_fd, DCMD_EDR_GET_STATUS, &st, sizeof(st), NULL) == EOK) {
            snprintf(body, sizeof(body),
                "{\"ticks\":%llu,\"dropped\":%llu,\"sealed\":%u,\"capturing\":%u,"
                "\"tamper_refused\":%u,\"chain_valid\":%u,\"jitter_p50_us\":%u,"
                "\"jitter_p99_us\":%u,\"jitter_max_us\":%u,\"scenario\":%u,\"ivi_load\":%u,"
                "\"speed_cmps\":%d,\"accel_long_mmps2\":%d,\"accel_lat_mmps2\":%d,"
                "\"brake_bar_x10\":%u,\"steer_deg_x10\":%d,\"throttle_pct\":%u,\"aeb_state\":%u}",
                (unsigned long long)st.ticks_captured, (unsigned long long)st.samples_dropped,
                st.sealed_records, st.capture_active, st.tamper_attempts_refused, st.chain_valid,
                st.jitter_p50_us, st.jitter_p99_us, st.jitter_max_us, st.current_scenario, st.ivi_load_active,
                st.latest.speed_cmps, st.latest.accel_long_mmps2, st.latest.accel_lat_mmps2,
                st.latest.brake_bar_x10, st.latest.steer_deg_x10, st.latest.throttle_pct, st.latest.aeb_state);
            send_json(cfd, 200, body);
        } else {
            send_json(cfd, 500, "{\"error\":\"devctl_status_failed\"}");
        }
    } else if (strstr(req, "GET /api/verify") == req) {
        uint32_t ok = 0;
        devctl(edr_fd, DCMD_EDR_VERIFY_CHAIN, &ok, sizeof(ok), NULL);
        snprintf(body, sizeof(body), "{\"chain_valid\":%s}", ok ? "true" : "false");
        send_json(cfd, 200, body);
    } else if (strstr(req, "POST /api/trigger") == req) {
        int rc = devctl(edr_fd, DCMD_EDR_TRIGGER, NULL, 0, NULL);
        snprintf(body, sizeof(body), "{\"triggered\":%s}", (rc == EOK) ? "true" : "false");
        send_json(cfd, 200, body);
    } else if (strstr(req, "POST /api/tamper") == req) {
        uint32_t eid = 1;
        int rc = devctl(edr_fd, DCMD_EDR_ATTEMPT_TAMPER, &eid, sizeof(eid), NULL);
        snprintf(body, sizeof(body), "{\"refused\":%s,\"errno\":%d}", (rc == EROFS) ? "true" : "false", rc);
        send_json(cfd, 200, body);
    } else if (strstr(req, "POST /api/scenario/") == req) {
        uint32_t sc = (uint32_t)atoi(req + strlen("POST /api/scenario/"));
        devctl(edr_fd, DCMD_EDR_SET_SCENARIO, &sc, sizeof(sc), NULL);
        snprintf(body, sizeof(body), "{\"scenario\":%u}", sc);
        send_json(cfd, 200, body);
    } else {
        send_json(cfd, 404, "{\"error\":\"not_found\"}");
    }
}

int main(int argc, char **argv) {
    int port = (argc > 1) ? atoi(argv[1]) : 8090;
    int edr_fd = open(EDR_DEV_PATH, O_RDWR);
    if (edr_fd < 0) {
        perror("cockpit_gw: open /dev/edr");
        return 1;
    }

    int sfd = socket(AF_INET, SOCK_STREAM, 0);
    int yes = 1;
    setsockopt(sfd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons((uint16_t)port);
    if (bind(sfd, (struct sockaddr *)&addr, sizeof(addr)) != 0 || listen(sfd, 16) != 0) {
        perror("cockpit_gw: bind/listen");
        return 1;
    }

    fprintf(stdout, "cockpit_gw: listening on :%d -> %s\n", port, EDR_DEV_PATH);
    fflush(stdout);

    for (;;) {
        int cfd = accept(sfd, NULL, NULL);
        if (cfd < 0) continue;
        handle_client(cfd, edr_fd);
        close(cfd);
    }
    return 0;
}
