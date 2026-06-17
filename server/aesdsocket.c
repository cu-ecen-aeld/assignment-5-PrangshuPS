#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <syslog.h>
#include <fcntl.h>
#include <errno.h>

volatile sig_atomic_t exit_flag = 0;

void signal_handler(int signum)
{
    (void)signum;
    syslog(LOG_INFO, "Caught signal, exiting");
    exit_flag = 1;
}

int main(int argc, char *argv[])
{
    int daemon_mode = 0;
    if (argc > 1 && strcmp(argv[1], "-d") == 0) {
        daemon_mode = 1;
    }

    openlog(NULL, LOG_PID, LOG_USER);

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = signal_handler;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    int listen_fd = -1, conn_fd = -1;

    listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        perror("socket");
        return 1;
    }

    int opt = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in serv;
    memset(&serv, 0, sizeof(serv));
    serv.sin_family = AF_INET;
    serv.sin_addr.s_addr = INADDR_ANY;
    serv.sin_port = htons(9000);

    if (bind(listen_fd, (struct sockaddr *)&serv, sizeof(serv)) < 0) {
        perror("bind");
        close(listen_fd);
        return 1;
    }

    if (listen(listen_fd, 5) < 0) {
        perror("listen");
        close(listen_fd);
        return 1;
    }

    if (daemon_mode) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            close(listen_fd);
            return 1;
        }
        if (pid > 0) {
            // parent exits
            close(listen_fd);
            return 0;
        }
        // child
        if (setsid() < 0) {
            perror("setsid");
            // continue anyway
        }
        close(STDIN_FILENO);
        close(STDOUT_FILENO);
        close(STDERR_FILENO);
    }

    while (!exit_flag) {
        struct sockaddr_in client;
        socklen_t clen = sizeof(client);
        conn_fd = accept(listen_fd, (struct sockaddr *)&client, &clen);
        if (conn_fd < 0) {
            if (errno == EINTR && exit_flag)
                break;
            continue;
        }

        char addr[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client.sin_addr, addr, sizeof(addr));
        syslog(LOG_INFO, "Accepted connection from %s", addr);

        int data_fd = open("/var/tmp/aesdsocketdata", O_CREAT | O_WRONLY | O_APPEND, 0644);
        if (data_fd < 0) data_fd = -1;

        ssize_t r;
        char buf[1024];
        int found_nl = 0;
        while (!found_nl && (r = recv(conn_fd, buf, sizeof(buf), 0)) > 0) {
            for (ssize_t i = 0; i < r; ++i) if (buf[i] == '\n') { found_nl = 1; break; }
            if (data_fd >= 0) {
                ssize_t w = write(data_fd, buf, r);
                (void)w;
            }
        }

        if (data_fd >= 0) close(data_fd);

        // Reopen and send entire file
        int send_fd = open("/var/tmp/aesdsocketdata", O_RDONLY);
        if (send_fd >= 0) {
            while ((r = read(send_fd, buf, sizeof(buf))) > 0) {
                ssize_t off = 0;
                while (off < r) {
                    ssize_t s = send(conn_fd, buf + off, r - off, 0);
                    if (s < 0) break;
                    off += s;
                }
                if (r < 0) break;
            }
            close(send_fd);
        }

        syslog(LOG_INFO, "Closed connection from %s", addr);
        close(conn_fd);
        conn_fd = -1;
    }

    if (listen_fd >= 0) close(listen_fd);
    if (conn_fd >= 0) close(conn_fd);
    unlink("/var/tmp/aesdsocketdata");
    closelog();
    return 0;
}
