#include <iostream>
#include <string>
#include <cstring>
#include <cerrno>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <sys/time.h>
#include "../common/net.hpp"

enum class State {Compose, SendingRequest, WaitingForReply, ReadingReply, HandleError, Done};

int main(){
    std::cout << "client started" << "\n";

    // create socket
    int file_descriptor = socket(AF_INET, SOCK_STREAM, 0);
    if (file_descriptor == -1){
        std::cerr << "socket: " << std::strerror(errno) << "\n";
        return 1;
    }
    std::cout << "socket created, file descriptor = " << file_descriptor << "\n";
    
    // connect
    sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(5000);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr); // presentation to network
    if (connect(file_descriptor, (sockaddr*)&addr, sizeof(addr)) == -1){
        std::cerr << "connect: " << strerror(errno) << "\n";
        close(file_descriptor);
        return 1;
    }
    std::cout << "connected\n";

    // timeout 
    timeval tv;
    tv.tv_sec = 30;
    tv.tv_usec = 0;
    // set socket option               (socket option, receive timeout)
    if (setsockopt(file_descriptor, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) == -1){ 
        std::cerr << "setsokopt: " << std::strerror(errno) << "\n";
        close(file_descriptor);
        return 1;
    } 

    State state = State::Compose;

    std::string request;
    std::string reply;
    std::string error_text;
    bool should_exit = false;
    int code_exit = 0;
    while (state != State::Done){
        switch(state){
            case State::Compose: { //send 
                std::cout << "your message: ";
                if (!std::getline(std::cin, request)){
                    state = State::Done;
                    break;
                }
                request += '\n';
                if (request.size() > 4096){
                    std::cerr << "message is too long\n";
                    request.clear();
                    break;
                }
                should_exit = (request == "/exit\n");
                state = State::SendingRequest;
                break;
            }

            case State::SendingRequest: {
                size_t total_sent = 0;
                while (total_sent < request.size()){
                    ssize_t sent = send(file_descriptor, request.c_str() + total_sent, request.size() - total_sent, MSG_NOSIGNAL);
                    if (sent == -1){
                        if (errno == EINTR) {
                            continue;
                        }
                        error_text = std::strerror(errno);
                        state = State::HandleError;
                        break;
                    }
                    if (sent == 0){
                        error_text = "connection closed";
                        state = State::HandleError;
                        break;
                    }
                    total_sent += sent;
                }
                if (state != State::HandleError){
                    state = State::WaitingForReply;
                }
                break;
            }

            case State::WaitingForReply: { 
                reply.clear();

                std::string line;
                bool end_received = false;
                while (true) {
                    int rec = read_line(file_descriptor, line);
                    if (rec == 1){
                        if (line == "<END>\n"){
                            end_received = true;
                            break;
                        }
                        reply += line;
                    }
                    else if (rec == 0){
                        error_text = "server closed connection";
                        state = State::HandleError;
                        break;
                    }
                    else { // rec == -1
                        if (errno == EAGAIN || errno == EWOULDBLOCK){ //timeout related errors
                            error_text = "timeout";
                        }
                        else {
                            error_text = std::strerror(errno);
                        }
                        state = State::HandleError;
                        break;
                    }
                }
                if (end_received) {
                    state = State::ReadingReply;
                }
                break;
            }
            case State::ReadingReply: { //recv
                std::cout << "server: " << reply;
                if (should_exit) {
                    state = State::Done;
                }
                else {
                    state = State::Compose;
                }
                break;
            }
            case State::HandleError: {
                std::cerr << "error: " << error_text << "\n";
                code_exit = 1;
                state = State::Done;
                break;
            }
            default:
                state = State::Done;
                break;
        }
    }

    close(file_descriptor);
    std::cout << "client stopped\n";
    return code_exit;

}