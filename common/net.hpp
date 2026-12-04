#pragma once
#include <string>
#include <cerrno>
#include <sys/types.h>
#include <sys/socket.h>

inline int read_line(int fd, std::string& line) {
    line.clear();
    while (true) {
        char c;
        ssize_t n = recv(fd, &c, 1, 0);
        if (n == 1) {
            line += c;
            if (c == '\n') return 1;
            if (line.size() > 4096) {        
                errno = EMSGSIZE;
                return -1;
            }
        }
        else if (n == 0) return 0;
        else if (errno == EINTR) continue;
        else return -1;                      
    }
}