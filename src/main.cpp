
#include <arpa/inet.h>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <sys/socket.h>
#include <sys/statvfs.h>
#include <thread>
#include <unistd.h>

constexpr int PORT = 8080;
constexpr int UPDATE_INTERVAL = 5;

struct SystemStats {
  double temperature = 0.0;
  double uptime = 0.0;
  double cpuUsage = 0.0;

  unsigned long totalMemory = 0;
  unsigned long usedMemory = 0;

  double diskTotal = 0.0;
  double diskUsed = 0.0;

  double load1 = 0.0;
  double load5 = 0.0;
  double load15 = 0.0;

  std::string hostname;
  std::string updated;
};

SystemStats stats;

// Read CPU temperature
double getTemperature() {
  std::ifstream file("/sys/class/thermal/thermal_zone0/temp");

  double temp = 0.0;

  if (file)
    file >> temp;

  return temp / 1000.0;
}

// Read system uptime
double getUptime() {
  std::ifstream file("/proc/uptime");

  double uptime = 0.0;

  if (file)
    file >> uptime;

  return uptime;
}

// Read CPU usage
double getCpuUsage() {
  static unsigned long long previousIdle = 0;
  static unsigned long long previousTotal = 0;

  std::ifstream file("/proc/stat");

  std::string cpu;
  unsigned long long user, nice, system, idle, iowait;
  unsigned long long irq, softirq, steal;

  file >> cpu >> user >> nice >> system >> idle >> iowait >> irq >> softirq >>
      steal;

  unsigned long long total =
      user + nice + system + idle + iowait + irq + softirq + steal;

  unsigned long long idleTotal = idle + iowait;

  unsigned long long totalDiff = total - previousTotal;
  unsigned long long idleDiff = idleTotal - previousIdle;

  previousTotal = total;
  previousIdle = idleTotal;

  if (totalDiff == 0)
    return 0.0;

  return 100.0 * (totalDiff - idleDiff) / totalDiff;
}

// Read memory information
void getMemory() {
  std::ifstream file("/proc/meminfo");

  std::string label;
  unsigned long value;
  std::string unit;

  unsigned long total = 0;
  unsigned long available = 0;

  while (file >> label >> value >> unit) {
    if (label == "MemTotal:")
      total = value;

    if (label == "MemAvailable:")
      available = value;
  }

  stats.totalMemory = total / 1024;
  stats.usedMemory = (total - available) / 1024;
}

// Read disk usage
void getDisk() {
  struct statvfs disk{};

  if (statvfs("/", &disk) != 0)
    return;

  stats.diskTotal = static_cast<double>(disk.f_blocks) * disk.f_frsize /
                    (1024.0 * 1024.0 * 1024.0);

  stats.diskUsed = static_cast<double>(disk.f_blocks - disk.f_bfree) *
                   disk.f_frsize / (1024.0 * 1024.0 * 1024.0);
}

// Read system load
void getLoad() {
  std::ifstream file("/proc/loadavg");

  if (file)
    file >> stats.load1 >> stats.load5 >> stats.load15;
}

// Read hostname
void getHostname() {
  char hostname[256]{};

  if (gethostname(hostname, sizeof(hostname)) == 0)
    stats.hostname = hostname;
}

// Collect all system information
void updateStats() {
  stats.temperature = getTemperature();
  stats.uptime = getUptime();
  stats.cpuUsage = getCpuUsage();

  getMemory();
  getDisk();
  getLoad();
  getHostname();

  auto now =
      std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());

  stats.updated = std::ctime(&now);

  if (!stats.updated.empty())
    stats.updated.pop_back();

  std::cout << "System statistics updated" << std::endl;
}

// Format uptime
std::string formatUptime(double seconds) {
  int days = seconds / 86400;
  int hours = static_cast<int>(seconds) / 3600 % 24;
  int minutes = static_cast<int>(seconds) / 60 % 60;

  return std::to_string(days) + "d " + std::to_string(hours) + "h " +
         std::to_string(minutes) + "m";
}

// Generate HTTP response
std::string getResponse() {
  std::ostringstream body;

  body << "Raspberry Pi System Monitor\n"
       << "===========================\n\n"

       << "Hostname: " << stats.hostname << "\n"
       << "Uptime: " << formatUptime(stats.uptime) << "\n"
       << "Updated: " << stats.updated << "\n\n"

       << "CPU\n"
       << "Temperature: " << stats.temperature << " C\n"
       << "Usage: " << stats.cpuUsage << "%\n\n"

       << "Memory\n"
       << "Used: " << stats.usedMemory << " MB\n"
       << "Total: " << stats.totalMemory << " MB\n\n"

       << "Disk\n"
       << "Used: " << stats.diskUsed << " GB\n"
       << "Total: " << stats.diskTotal << " GB\n\n"

       << "Load Average\n"
       << "1 min: " << stats.load1 << "\n"
       << "5 min: " << stats.load5 << "\n"
       << "15 min: " << stats.load15 << "\n";

  std::string content = body.str();

  return "HTTP/1.1 200 OK\r\n"
         "Content-Type: text/plain; charset=utf-8\r\n"
         "Content-Length: " +
         std::to_string(content.size()) +
         "\r\n"
         "Connection: close\r\n"
         "\r\n" +
         content;
}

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

  updateStats();

  std::thread monitor([] {
    while (true) {
      std::this_thread::sleep_for(std::chrono::seconds(UPDATE_INTERVAL));

      updateStats();
    }
  });

  monitor.detach();

  std::cout << "System monitor listening on port " << PORT << std::endl;

  while (true) {
    int client = accept(server, nullptr, nullptr);

    if (client < 0)
      continue;

    char buffer[1024]{};
    recv(client, buffer, sizeof(buffer), 0);

    std::string response = getResponse();

    send(client, response.c_str(), response.size(), 0);

    close(client);
  }

  close(server);
  return 0;
}
