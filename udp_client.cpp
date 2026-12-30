// UDP Echo Client (Linux)
// Build: g++ -std=c++17 -Wall -Wextra udp_client.cpp -o udp_client
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <cstdio>
#include <iostream>
#include <string>

constexpr const char *SERVER_IP = "127.0.0.1";
constexpr int UDP_PORT = 8081;
constexpr int BUFFER_SIZE = 1024;

int main()
{
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
    {
        perror("socket");
        return 1;
    }

    // UDP can lose packets, so don't wait for a reply forever
    timeval timeout{2, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(UDP_PORT);
    inet_pton(AF_INET, SERVER_IP, &addr.sin_addr);

    std::cout << "UDP client ready. Type a message (/quit to exit):" << std::endl;

    char buffer[BUFFER_SIZE];
    std::string msg;
    while (std::getline(std::cin, msg) && msg != "/quit")
    {
        if (sendto(fd, msg.c_str(), msg.size(), 0,
                   reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0)
        {
            perror("sendto");
            continue;
        }

        ssize_t n = recvfrom(fd, buffer, sizeof(buffer), 0, nullptr, nullptr);
        if (n < 0)
            std::cout << "No reply (is the server running?)" << std::endl;
        else
            std::cout << std::string(buffer, n) << std::endl;
    }

    close(fd);
    return 0;
}