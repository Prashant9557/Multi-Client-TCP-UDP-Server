// Multi-Client TCP/UDP Chat Server (Linux)
// C++17 | POSIX sockets | Pthreads | std::mutex
// Build: g++ -std=c++17 -Wall -Wextra -pthread server.cpp -o server
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <iostream>
#include <map>
#include <mutex>
#include <string>

constexpr int TCP_PORT = 8080;
constexpr int UDP_PORT = 8081;
constexpr int BUFFER_SIZE = 1024;
constexpr int MAX_CLIENTS = 10;

// Shared state, guarded by clients_lock
std::map<int, std::string> clients;  // socket fd -> name
int active_connections = 0;          // includes clients still typing a name
std::mutex clients_lock;

// MSG_NOSIGNAL: a disconnected peer must not kill the server with SIGPIPE
void send_text(int sock, const std::string &msg)
{
    send(sock, msg.c_str(), msg.size(), MSG_NOSIGNAL);
}

void broadcast(const std::string &msg, int sender)
{
    std::lock_guard<std::mutex> guard(clients_lock);
    for (const auto &[sock, name] : clients)
        if (sock != sender)
            send_text(sock, msg);
}

void trim_newline(std::string &s)
{
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r'))
        s.pop_back();
}

void release_client(int sock)
{
    {
        std::lock_guard<std::mutex> guard(clients_lock);
        clients.erase(sock);
        --active_connections;
    }
    close(sock);
}

void *handle_client(void *arg)
{
    int sock = *static_cast<int *>(arg);
    delete static_cast<int *>(arg);
    char buffer[BUFFER_SIZE];

    send_text(sock, "Enter your name: ");
    ssize_t n = recv(sock, buffer, sizeof(buffer), 0);
    if (n <= 0)
    {
        release_client(sock);
        return nullptr;
    }
    std::string name(buffer, n);
    trim_newline(name);

    {
        std::lock_guard<std::mutex> guard(clients_lock);
        clients[sock] = name;
    }
    std::cout << "[+] " << name << " joined" << std::endl;
    broadcast(">> " + name + " joined the chat!\n", sock);

    while ((n = recv(sock, buffer, sizeof(buffer), 0)) > 0)
    {
        std::string msg(buffer, n);
        trim_newline(msg);
        std::cout << "[" << name << "]: " << msg << std::endl;
        broadcast("[" + name + "]: " + msg + "\n", sock);
    }

    release_client(sock);
    std::cout << "[-] " << name << " left" << std::endl;
    broadcast(">> " + name + " left.\n", sock);
    return nullptr;
}

void *udp_listener(void *arg)
{
    int sock = *static_cast<int *>(arg);
    char buffer[BUFFER_SIZE];

    while (true)
    {
        sockaddr_in peer{};
        socklen_t len = sizeof(peer);
        ssize_t n = recvfrom(sock, buffer, sizeof(buffer), 0,
                             reinterpret_cast<sockaddr *>(&peer), &len);
        if (n < 0)
            continue;

        std::string msg(buffer, n);
        char ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &peer.sin_addr, ip, sizeof(ip));
        std::cout << "[UDP " << ip << "]: " << msg << std::endl;

        std::string reply = "[UDP Echo]: " + msg;
        sendto(sock, reply.c_str(), reply.size(), 0,
               reinterpret_cast<sockaddr *>(&peer), len);
    }
    return nullptr;
}

// Creates a socket of the given type and binds it; returns -1 on failure
int open_socket(int type, int port)
{
    int sock = socket(AF_INET, type, 0);
    if (sock < 0)
    {
        perror("socket");
        return -1;
    }
    int opt = 1;
    if (type == SOCK_STREAM)
        setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);
    if (bind(sock, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0)
    {
        perror("bind");
        close(sock);
        return -1;
    }
    return sock;
}

bool start_detached(void *(*fn)(void *), void *arg)
{
    pthread_t thread;
    if (pthread_create(&thread, nullptr, fn, arg) != 0)
        return false;
    pthread_detach(thread);
    return true;
}

int main()
{
    int tcp_sock = open_socket(SOCK_STREAM, TCP_PORT);
    static int udp_sock = open_socket(SOCK_DGRAM, UDP_PORT);
    if (tcp_sock < 0 || udp_sock < 0)
        return 1;
    if (listen(tcp_sock, MAX_CLIENTS) < 0)
    {
        perror("listen");
        return 1;
    }
    if (!start_detached(udp_listener, &udp_sock))
    {
        std::cerr << "UDP thread failed" << std::endl;
        return 1;
    }
    std::cout << "TCP port " << TCP_PORT << " | UDP port " << UDP_PORT << std::endl;

    while (true)
    {
        int client = accept(tcp_sock, nullptr, nullptr);
        if (client < 0)
        {
            if (errno != EINTR)
                perror("accept");
            continue;
        }

        bool full;
        {
            std::lock_guard<std::mutex> guard(clients_lock);
            full = active_connections >= MAX_CLIENTS;
            if (!full)
                ++active_connections;
        }
        if (full)
        {
            send_text(client, "Server full. Try later.\n");
            close(client);
            continue;
        }

        int *arg = new int(client);
        if (!start_detached(handle_client, arg))
        {
            delete arg;
            release_client(client);
        }
    }
}