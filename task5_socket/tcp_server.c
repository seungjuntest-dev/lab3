/*
 * 과제 5. 소켓 기초 - TCP 에코 서버 (반복 서버)
 * socket -> setsockopt -> bind -> listen -> accept -> read/write -> close
 *
 * 사용법: ./tcp_server [port]   (기본 9000)
 */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    int port = argc > 1 ? atoi(argv[1]) : 9000;
    setvbuf(stdout, NULL, _IOLBF, 0);
    int lfd = socket(AF_INET, SOCK_STREAM, 0);
    if (lfd < 0) { perror("socket"); return 1; }

    int on = 1;
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);
    if (bind(lfd, (struct sockaddr *)&addr, sizeof addr) < 0) { perror("bind"); return 1; }
    if (listen(lfd, 5) < 0) { perror("listen"); return 1; }
    printf("TCP 에코 서버 대기 중 (port %d)\n", port);

    for (;;) {
        struct sockaddr_in cli;
        socklen_t len = sizeof cli;
        int cfd = accept(lfd, (struct sockaddr *)&cli, &len);
        if (cfd < 0) { perror("accept"); continue; }
        printf("접속: %s:%d\n", inet_ntoa(cli.sin_addr), ntohs(cli.sin_port));

        char buf[1024];
        ssize_t n;
        while ((n = read(cfd, buf, sizeof buf)) > 0) {
            printf("수신 %zd바이트: %.*s", n, (int)n, buf);
            if (buf[n - 1] != '\n') printf("\n");
            if (write(cfd, buf, n) != n) {      /* 받은 그대로 돌려준다 */
                perror("write");
                break;
            }
        }
        printf("접속 종료: %s:%d\n", inet_ntoa(cli.sin_addr), ntohs(cli.sin_port));
        close(cfd);
    }
}
