// TCP Chat Client (Linux)
// Build: g++ -std=c++17 -Wall -Wextra -pthread client.cpp -o client
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cstdlib>
#include <iostream>
#include <string>

constexpr const char *SERVER_IP = "127.0.0.1";
constexpr int TCP_PORT = 8080;
constexpr int BUFFER_SIZE = 1024;

int sock = -1;
std::atomic<bool> quitting{false};

// Background thread: prints messages from the server
void *receive_messages(void *)
{
    char buffer[BUFFER_SIZE];
    ssize_t n;
    while ((n = recv(sock, buffer, sizeof(buffer), 0)) > 0)
    {
        std::cout.write(buffer, n);
        std::cout.flush();
    }
    if (!quitting)
    {
        std::cout << "\n[Disconnected from server]" << std::endl;
        std::exit(0);
    }
    return nullptr;
}

int main()
{
    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0)
    {
        perror("socket");
        return 1;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(TCP_PORT);
    inet_pton(AF_INET, SERVER_IP, &addr.sin_addr);

    if (connect(sock, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0)
    {
        perror("connect (is the server running?)");
        close(sock);
        return 1;
    }
    std::cout << "Connected. Type /quit to exit." << std::endl;

    pthread_t receiver;
    if (pthread_create(&receiver, nullptr, receive_messages, nullptr) != 0)
    {
        std::cerr << "Thread creation failed" << std::endl;
        close(sock);
        return 1;
    }

    std::string msg;
    while (std::getline(std::cin, msg) && msg != "/quit")
    {
        msg += '\n';
        if (send(sock, msg.c_str(), msg.size(), MSG_NOSIGNAL) < 0)
            break;
    }

    // Unblock recv, wait for the thread, then close
    quitting = true;
    shutdown(sock, SHUT_RDWR);
    pthread_join(receiver, nullptr);
    close(sock);
    return 0;
}