/*
 * 과제 5. 소켓 기초 - UDP 에코 서버 (비연결형)
 * socket -> bind -> recvfrom -> sendto
 *
 * 사용법: ./udp_server [port]   (기본 9001)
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
    int port = argc > 1 ? atoi(argv[1]) : 9001;
    setvbuf(stdout, NULL, _IOLBF, 0);
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) { perror("socket"); return 1; }

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);
    if (bind(fd, (struct sockaddr *)&addr, sizeof addr) < 0) { perror("bind"); return 1; }
    printf("UDP 에코 서버 대기 중 (port %d)\n", port);

    for (;;) {
        char buf[1500];
        struct sockaddr_in cli;
        socklen_t len = sizeof cli;
        ssize_t n = recvfrom(fd, buf, sizeof buf, 0, (struct sockaddr *)&cli, &len);
        if (n < 0) { perror("recvfrom"); continue; }
        printf("%s:%d 로부터 %zd바이트: %.*s\n", inet_ntoa(cli.sin_addr), ntohs(cli.sin_port),
               n, (int)n, buf);
        sendto(fd, buf, n, 0, (struct sockaddr *)&cli, len);
    }
}
