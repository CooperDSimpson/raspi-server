
#include <arpa/inet.h>
#include <cstring>
#include <iostream>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

constexpr int PORT = 8080;

int main() {
  int server = socket(AF_INET, SOCK_STREAM, 0);

  if (server < 0) {
    perror("socket");
    return 1;
  }

  int opt = 1;
  setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = INADDR_ANY;
  address.sin_port = htons(PORT);

  if (bind(server, (sockaddr *)&address, sizeof(address)) < 0) {
    perror("bind");
    close(server);
    return 1;
  }

  if (listen(server, 10) < 0) {
    perror("listen");
    close(server);
    return 1;
  }

  std::cout << "Heartbeat server listening on port " << PORT << std::endl;

  while (true) {
    int client = accept(server, nullptr, nullptr);

    if (client < 0)
      continue;

    char buffer[1024]{};
    recv(client, buffer, sizeof(buffer), 0);

    std::string body = "Heartbeat OK (:\n";

    std::string response = "HTTP/1.1 200 OK\r\n"
                           "Content-Type: text/plain\r\n"
                           "Content-Length: " +
                           std::to_string(body.size()) +
                           "\r\n"
                           "Connection: close\r\n"
                           "\r\n" +
                           body;

    send(client, response.c_str(), response.size(), 0);

    std::cout << "Heartbeat sent to client" << std::endl;

    close(client);
  }

  close(server);
  return 0;
}
