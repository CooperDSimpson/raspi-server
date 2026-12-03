#include <arpa/inet.h>
#include <chrono>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iostream>
#include <mutex>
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
std::mutex statsMutex;

// CPU temperature
double getTemperature() {
  std::ifstream file("/sys/class/thermal/thermal_zone0/temp");

  double temp = 0.0;

  if (file)
    file >> temp;

  return temp / 1000.0;
}

// System uptime
double getUptime() {
  std::ifstream file("/proc/uptime");

  double uptime = 0.0;

  if (file)
    file >> uptime;

  return uptime;
}

// CPU usage
double getCpuUsage() {
  static unsigned long long previousIdle = 0;
  static unsigned long long previousTotal = 0;

  std::ifstream file("/proc/stat");

  std::string cpu;
  unsigned long long user, nice, system, idle;
  unsigned long long iowait, irq, softirq, steal;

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

// Memory usage
void getMemory(SystemStats &data) {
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

  data.totalMemory = total / 1024;
  data.usedMemory = (total - available) / 1024;
}

// Disk usage
void getDisk(SystemStats &data) {
  struct statvfs disk{};

  if (statvfs("/", &disk) != 0)
    return;

  data.diskTotal = static_cast<double>(disk.f_blocks) * disk.f_frsize /
                   (1024.0 * 1024.0 * 1024.0);

  data.diskUsed = static_cast<double>(disk.f_blocks - disk.f_bfree) *
                  disk.f_frsize / (1024.0 * 1024.0 * 1024.0);
}

// Load averages
void getLoad(SystemStats &data) {
  std::ifstream file("/proc/loadavg");

  if (file)
    file >> data.load1 >> data.load5 >> data.load15;
}

// Hostname
void getHostname(SystemStats &data) {
  char hostname[256]{};

  if (gethostname(hostname, sizeof(hostname)) == 0)
    data.hostname = hostname;
}

// Update all statistics
void updateStats() {
  SystemStats updated;

  updated.temperature = getTemperature();
  updated.uptime = getUptime();
  updated.cpuUsage = getCpuUsage();

  getMemory(updated);
  getDisk(updated);
  getLoad(updated);
  getHostname(updated);

  auto now =
      std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());

  updated.updated = std::ctime(&now);

  if (!updated.updated.empty())
    updated.updated.pop_back();

  {
    std::lock_guard<std::mutex> lock(statsMutex);
    stats = updated;
  }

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

// Generate plain-text statistics
std::string getStats() {
  SystemStats data;

  {
    std::lock_guard<std::mutex> lock(statsMutex);
    data = stats;
  }

  std::ostringstream body;

  body << "Raspberry Pi System Monitor\n"
       << "===========================\n\n"

       << "Hostname: " << data.hostname << "\n"
       << "Uptime: " << formatUptime(data.uptime) << "\n"
       << "Updated: " << data.updated << "\n\n"

       << "CPU\n"
       << "Temperature: " << data.temperature << " C\n"
       << "Usage: " << data.cpuUsage << "%\n\n"

       << "Memory\n"
       << "Used: " << data.usedMemory << " MB\n"
       << "Total: " << data.totalMemory << " MB\n\n"

       << "Disk\n"
       << "Used: " << data.diskUsed << " GB\n"
       << "Total: " << data.diskTotal << " GB\n\n"

       << "Load Average\n"
       << "1 min: " << data.load1 << "\n"
       << "5 min: " << data.load5 << "\n"
       << "15 min: " << data.load15 << "\n";

  return body.str();
}

// Generate HTML dashboard

std::string getDashboard() {
  return R"(
<!DOCTYPE html>
<html>
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <title>Raspberry Pi Monitor</title>

    <style>
        * {
            box-sizing: border-box;
        }

        body {
            background: #111;
            color: #eee;
            font-family: monospace;
            margin: 0;
            padding: 30px;
        }

        h1 {
            color: #80cbc4;
        }

        h2 {
            font-size: 15px;
            color: #aaa;
        }

        .grid {
            display: grid;
            grid-template-columns: repeat(auto-fit, minmax(220px, 1fr));
            gap: 15px;
            max-width: 1000px;
        }

        .card {
            background: #1e1e1e;
            padding: 20px;
            border-radius: 8px;
            border: 1px solid #333;
            border-left: 4px solid #555;
            transition: border-color 0.3s;
        }

        .value {
            font-size: 28px;
            margin-top: 12px;
            transition: color 0.3s;
        }

        .label {
            color: #888;
            margin-top: 8px;
        }

        .healthy {
            color: #4ade80;
            border-left-color: #4ade80;
        }

        .warning {
            color: #facc15;
            border-left-color: #facc15;
        }

        .critical {
            color: #f87171;
            border-left-color: #f87171;
        }

        .neutral {
            color: #aaa;
            border-left-color: #555;
        }

        .footer {
            color: #777;
            margin-top: 25px;
        }

        .status {
            display: inline-block;
            padding: 5px 10px;
            border-radius: 5px;
            background: #222;
            margin-top: 10px;
        }
    </style>
</head>

<body>

    <h1>Raspberry Pi Monitor</h1>
    <p id="hostname">Connecting...</p>

    <div class="grid">

        <div class="card" id="temperatureCard">
            <h2>CPU Temperature</h2>
            <div class="value" id="temperature">--</div>
            <div class="label" id="temperatureStatus">Waiting...</div>
        </div>

        <div class="card" id="cpuCard">
            <h2>CPU Usage</h2>
            <div class="value" id="cpu">--</div>
            <div class="label" id="cpuStatus">Waiting...</div>
        </div>

        <div class="card" id="memoryCard">
            <h2>Memory Usage</h2>
            <div class="value" id="memory">--</div>
            <div class="label" id="memoryTotal"></div>
            <div class="label" id="memoryStatus">Waiting...</div>
        </div>

        <div class="card" id="diskCard">
            <h2>Disk Usage</h2>
            <div class="value" id="disk">--</div>
            <div class="label" id="diskTotal"></div>
            <div class="label" id="diskStatus">Waiting...</div>
        </div>

        <div class="card neutral" id="uptimeCard">
            <h2>System Uptime</h2>
            <div class="value" id="uptime">--</div>
            <div class="label">Time since last boot</div>
        </div>

        <div class="card" id="loadCard">
            <h2>Load Average</h2>
            <div class="value" id="load">--</div>
            <div class="label">1 / 5 / 15 minutes</div>
            <div class="label" id="loadStatus">Waiting...</div>
        </div>

    </div>

    <p class="footer">
        Last updated: <span id="updated">--</span>
        <br>
        Refresh interval: 5 seconds
        <br>
        Connection:
        <span id="connection" class="status">Connecting...</span>
    </p>

    <script>
        function setHealth(cardId, valueId, statusId, level, message) {
            const card = document.getElementById(cardId);
            const value = document.getElementById(valueId);
            const status = document.getElementById(statusId);

            card.classList.remove("healthy", "warning", "critical", "neutral");
            value.classList.remove("healthy", "warning", "critical", "neutral");

            card.classList.add(level);
            value.classList.add(level);

            status.textContent = message;
        }

        function classify(value, warning, critical) {
            if (!Number.isFinite(value))
                return ["neutral", "Unavailable"];

            if (value >= critical)
                return ["critical", "Critical"];

            if (value >= warning)
                return ["warning", "Elevated"];

            return ["healthy", "Healthy"];
        }

        async function update() {
            const connection = document.getElementById("connection");

            try {
                const response = await fetch("/stats", {
                    cache: "no-store"
                });

                if (!response.ok)
                    throw new Error("HTTP " + response.status);

                const text = await response.text();
                const values = {};

                text.split("\n").forEach(line => {
                    const index = line.indexOf(":");

                    if (index === -1)
                        return;

                    values[line.substring(0, index).trim()] =
                        line.substring(index + 1).trim();
                });

                document.getElementById("hostname").textContent =
                    values["Hostname"] || "--";

                const temperature = parseFloat(values["Temperature"]);
                const cpu = parseFloat(values["Usage"]);

                const memoryUsed = parseFloat(values["Used"]);
                const memoryTotal = parseFloat(values["Total"]);

                // Note: The current text format uses duplicate
                // Used/Total labels for memory and disk.
                // This parser is replaced with JSON in a future version.

                const uptime = values["Uptime"];

                const load1 = parseFloat(values["1 min"]);
                const load5 = parseFloat(values["5 min"]);
                const load15 = parseFloat(values["15 min"]);

                // Temperature
                document.getElementById("temperature").textContent =
                    Number.isFinite(temperature) ? temperature.toFixed(1) + " °C" : "--";

                let health = classify(temperature, 60, 75);

                setHealth("temperatureCard", "temperature",
                    "temperatureStatus", health[0], health[1]);

                // CPU
                document.getElementById("cpu").textContent =
                    Number.isFinite(cpu) ? cpu.toFixed(1) + "%" : "--";

                health = classify(cpu, 70, 90);

                setHealth("cpuCard", "cpu", "cpuStatus",
                    health[0], health[1]);

                // Memory
                document.getElementById("memory").textContent =
                    Number.isFinite(memoryUsed) ? memoryUsed + " MB" : "--";

                document.getElementById("memoryTotal").textContent =
                    "Total: " + (values["Total"] || "--");

                // Disk and memory currently share text labels.
                // Their individual percentages require distinct fields.

                // Uptime
                document.getElementById("uptime").textContent =
                    uptime || "--";

                // Load average
                document.getElementById("load").textContent =
                    [load1, load5, load15].map(v =>
                        Number.isFinite(v) ? v.toFixed(2) : "--"
                    ).join(" / ");

                // Load is assessed relative to the Pi's 4 CPU cores.
                health = classify(load1, 3, 4);

                setHealth("loadCard", "load", "loadStatus",
                    health[0], health[1]);

                document.getElementById("updated").textContent =
                    values["Updated"] || "--";

                connection.textContent = "Connected";
                connection.style.color = "#4ade80";

            } catch (error) {
                connection.textContent = "Disconnected";
                connection.style.color = "#f87171";
            }
        }

        update();
        setInterval(update, 5000);
    </script>

</body>
</html>
)";
}

// Send HTTP response
void sendResponse(int client, const std::string &content,
                  const std::string &contentType) {
  std::string response = "HTTP/1.1 200 OK\r\n"
                         "Content-Type: " +
                         contentType +
                         "\r\n"
                         "Content-Length: " +
                         std::to_string(content.size()) +
                         "\r\n"
                         "Connection: close\r\n"
                         "\r\n" +
                         content;

  send(client, response.c_str(), response.size(), MSG_NOSIGNAL);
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

    ssize_t received = recv(client, buffer, sizeof(buffer) - 1, 0);

    if (received > 0) {
      std::string request(buffer, received);

      if (request.rfind("GET /stats ", 0) == 0) {
        sendResponse(client, getStats(), "text/plain; charset=utf-8");
      } else if (request.rfind("GET / ", 0) == 0 ||
                 request.rfind("GET / HTTP", 0) == 0) {
        sendResponse(client, getDashboard(), "text/html; charset=utf-8");
      } else {
        std::string response = "HTTP/1.1 404 Not Found\r\n"
                               "Content-Length: 0\r\n"
                               "Connection: close\r\n\r\n";

        send(client, response.c_str(), response.size(), MSG_NOSIGNAL);
      }
    }

    close(client);
  }

  close(server);
  return 0;
}
