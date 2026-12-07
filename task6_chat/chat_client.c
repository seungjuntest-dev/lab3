/*
 * 과제 6. 채팅 클라이언트 (select 사용)
 *
 *  표준입력과 서버 소켓을 select 로 동시에 감시하여
 *  - 키보드 입력이 오면 서버로 전송
 *  - 서버 메시지가 오면 화면에 출력
 *
 * 사용법: ./chat_client [host] [port] [닉네임]   (기본 127.0.0.1 9100)
 */
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

static int connect_to(const char *host, const char *port)
{
    struct addrinfo hints = { .ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM }, *res, *rp;
    int err = getaddrinfo(host, port, &hints, &res);
    if (err) { fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(err)); return -1; }
    int fd = -1;
    for (rp = res; rp; rp = rp->ai_next) {
        fd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (fd < 0) continue;
        if (connect(fd, rp->ai_addr, rp->ai_addrlen) == 0) break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    return fd;
}

int main(int argc, char *argv[])
{
    const char *host = argc > 1 ? argv[1] : "127.0.0.1";
    const char *port = argc > 2 ? argv[2] : "9100";

    int fd = connect_to(host, port);
    if (fd < 0) { perror("connect"); return 1; }

    if (argc > 3) {                              /* 접속하자마자 닉네임 설정 */
        char cmd[64];
        int n = snprintf(cmd, sizeof cmd, "/nick %s\n", argv[3]);
        if (write(fd, cmd, n) < 0) { perror("write"); return 1; }
    }

    for (;;) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(STDIN_FILENO, &rfds);
        FD_SET(fd, &rfds);
        if (select(fd + 1, &rfds, NULL, NULL, NULL) < 0) { perror("select"); break; }

        if (FD_ISSET(fd, &rfds)) {
            char buf[2048];
            ssize_t n = read(fd, buf, sizeof buf);
            if (n <= 0) { printf("서버와의 연결이 끊어졌습니다.\n"); break; }
            fwrite(buf, 1, n, stdout);
            fflush(stdout);
        }
        if (FD_ISSET(STDIN_FILENO, &rfds)) {
            char buf[1024];
            ssize_t n = read(STDIN_FILENO, buf, sizeof buf);
            if (n <= 0) {                        /* Ctrl+D */
                if (write(fd, "/quit\n", 6) < 0) perror("write");
                break;
            }
            if (write(fd, buf, n) < 0) { perror("write"); break; }
        }
    }
    close(fd);
    return 0;
}
