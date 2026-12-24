// Asks nexHEN's daemon to reload ShellUI, exactly as its Debug > Reload ShellUI button does.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
int main(void) {
    const char request[9] = {0}; // command ACTION=0, then ARG_INT=0 ACTION_RESTART_SHELLUI=0
    char reply[256];
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(9030)};
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct timeval wait = {.tv_sec = 10};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    if (connect(fd, (struct sockaddr *)&to, sizeof to) || send(fd, request, sizeof request, 0) != sizeof request) {
        perror("nexHEN daemon");
        return 1;
    }
    shutdown(fd, SHUT_WR);
    ssize_t n = recv(fd, reply, sizeof reply, 0);
    printf("reload: %zd bytes, status %d\n", n, n >= 4 ? reply[3] : -1);
    close(fd);
    return n > 0 ? 0 : 1; // no answer is not a reload
}
