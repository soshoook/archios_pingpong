#include <iostream>
#include <sys/types.h>    // ssize_t
#include <sys/socket.h>   // socket, bind, listen, accept
#include <netinet/in.h>   // sockaddr_in, htons, INADDR_ANY
#include <unistd.h>       // close
#include <cstring>        // memset, strerror
#include <cerrno>
#include <fstream>
#include <vector>
#include "../common/net.hpp"

enum class State {WaitingRequest, HandleRequest, SendingReply, Error, Done};

int main(){
    std::cout << "server started" << "\n";

    // create socket
    int file_descriptor = socket(AF_INET, SOCK_STREAM, 0);
    if (file_descriptor == -1){
        std::cerr << "socket: " << strerror(errno) << "\n";
        return 1;
    }
    std::cout << "socket created, file descriptor = " << file_descriptor << "\n";

    int yes = 1;
    if (setsockopt(file_descriptor, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) == -1){
        std::cerr << "setsockopt: " << std::strerror(errno) << "\n";
        close(file_descriptor);
        return 1;
    }

    // bind
    sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(5000);
    if (bind(file_descriptor, (sockaddr*)&addr, sizeof(addr)) == -1){
        std::cerr << "bind: " << std::strerror(errno) << "\n";
        close(file_descriptor);
        return 1;
    }
    std::cout << "bind is ok, port 5000\n";

    // listen
    if (listen(file_descriptor, 5) == -1){
        std::cerr << "listen: " << std::strerror(errno) << "\n";
        close(file_descriptor);
        return 1;
    }
    std::cout << "waiting for a client..." << "\n";
    while (std::getline(history_file, line)) {
        if (line.empty() || line == "<END>") continue;
        history.push_back(line + "\n");
    }
    std::vector<std::string> history;

    //загружаем историю при запуске сервера
    std::ifstream history_file("chat_history.txt");
    std::string line;

    while (std::getline(history_file, line)) {
        history.push_back(line + "\n");
    }

    while (true){
        int client_fd = accept(file_descriptor, nullptr, nullptr);
        if (client_fd == -1){
            std::cerr << "accept: " << std::strerror(errno) << "\n";
            continue;
        }
        // timeout 
        timeval tv;
        tv.tv_sec = 30;
        tv.tv_usec = 0;
        // set socket option               (socket option, receive timeout)
        if (setsockopt(client_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) == -1){ 
            std::cerr << "setsokopt: " << std::strerror(errno) << "\n";
            close(client_fd);
            continue;
        }
        
        State state = State::WaitingRequest;
        ssize_t rec = 0;
        std::string msg;
        std::string error_text;
        std::string reply;
        bool should_close = false;

        while (state != State::Done) {
            switch (state){
                case State::WaitingRequest: {
                    rec = read_line(client_fd, msg);
                    if (rec == 1){
                        state = State::HandleRequest;
                    }
                    else if (rec == 0){
                        error_text = "client closed connection\n";
                        state = State::Done;
                    }
                    else {
                        if (errno == EAGAIN || errno == EWOULDBLOCK){
                            error_text = "timeout";
                        }
                        else {
                            error_text = std::strerror(errno);
                        }
                        state = State::Error;
                    }
                    break;
                }
                case State::HandleRequest: {
                    if (msg == "ping\n") {
                        std::cout << "received: " << msg;
                        reply = "pong\n";
                    }
                    else if (msg == "/exit\n") {
                        reply = "goodbye!\n";
                        should_close = true;
                    }
                    else if (msg == "/help\n") {
                        reply = "commands:\n";
                        reply += "/history - show chat history\n";
                        reply += "/help - show commands\n";
                        reply += "/exit - disconnect\n";
                    }
                    else if (msg == "/history\n") {
                        if (history.empty()) {
                            reply = "history is empty\n";
                        }
                        else {
                            reply = "chat history:\n";

                            for (const std::string& message : history) {
                                reply += message;
                            }
                        }
                    }
                    else if (msg == "\n" || msg == "<END>\n") {
                        reply = "error: empty or reserved message\n";
                    }
                    else {
                        std::cout << "message: " << msg;                  
                        history.push_back(msg); //добавляем сообщение в историю
                        std::ofstream file("chat_history.txt", std::ios::app);// сохраняем сообщение в файл
                        file << msg;
                        reply = "server received: " + msg;
                    }

                    reply += "<END>\n";
                    state = State::SendingReply;
                    break;
                }
                case State::SendingReply: {
                size_t total_sent = 0;
                while (total_sent < reply.size()) {
                    ssize_t sent = send(client_fd, reply.c_str() + total_sent, reply.size() - total_sent, MSG_NOSIGNAL);

                    if (sent == -1) {
                        if (errno == EINTR) {
                            continue;
                        }
                        error_text = std::strerror(errno);
                        state = State::Error;
                        break;
                    }
                    if (sent == 0) {
                        error_text = "connection closed";
                        state = State::Error;
                        break;
                    }
                    total_sent += sent;
                }

                if (state != State::Error) {
                    state = should_close ? State::Done : State::WaitingRequest;
                }

                break;
            }
                case State::Error: {
                    std::cerr << "client error: " << error_text << "\n";
                    state = State::Done;
                    break;
                }
                default:
                    break;
            }
        }
        close(client_fd);
    }

}