// SPDX-License-Identifier: Apache-2.0

#include "AirodumpScanner.h"

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/parseint.h>
#include <android-base/properties.h>
#include <android-base/strings.h>
#include <android-base/unique_fd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

namespace {
constexpr char kBinary[] = "/vendor/bin/airodump-ng";
constexpr char kSnapshot[] = "/data/vendor/matrixx-wifi-monitor/networks";
constexpr char kLog[] = "/data/vendor/matrixx-wifi-monitor/airodump.log";
constexpr size_t kMaxNetworks = 64;
constexpr size_t kMaxClients = 32;
constexpr size_t kClientsPerProperty = 6;
constexpr size_t kClientProperties = (kMaxClients + kClientsPerProperty - 1) / kClientsPerProperty;

int64_t Elapsed() {
    timespec now{};
    if (clock_gettime(CLOCK_BOOTTIME, &now) != 0) return 0;
    return static_cast<int64_t>(now.tv_sec) * 1000 + now.tv_nsec / 1000000;
}

void Publish(const std::string& key, const std::string& value) {
    const std::string property = "vendor.matrixx.monitor." + key;
    if (android::base::GetProperty(property, "") != value) android::base::SetProperty(property, value);
}

void ClearNetworks(size_t begin, size_t end) {
    for (size_t index = begin; index < end; ++index) {
        const auto suffix = std::to_string(index);
        Publish("network" + suffix, "");
        Publish("ssid" + suffix, "");
    }
}

void PublishClients(const std::string& bssid, const std::vector<std::string>& clients) {
    Publish("client_bssid", bssid);
    for (size_t slot = 0; slot < kClientProperties; ++slot) {
        std::string addresses;
        const size_t first = slot * kClientsPerProperty;
        for (size_t index = first; index < clients.size() && index < first + kClientsPerProperty; ++index) {
            if (!addresses.empty()) addresses += ' ';
            addresses += clients[index];
        }
        Publish("clients" + std::to_string(slot), addresses);
    }
}

bool IsHex(const std::string& text, size_t maximum) {
    return !text.empty() && text.size() <= maximum && text.size() % 2 == 0 &&
           std::all_of(text.begin(), text.end(), [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F');
           });
}
}  // namespace

AirodumpScanner::~AirodumpScanner() { Stop(); }

void AirodumpScanner::Clear() {
    Publish("scan_generation", std::to_string(++generation_));
    ClearNetworks(0, kMaxNetworks);
    PublishClients("", {});
    Publish("network_count", "0");
    Publish("scan_elapsed", "0");
    Publish("scan_generation", std::to_string(++generation_));
    published_ = 0;
}

bool AirodumpScanner::Start(const std::string& connectedBssid) {
    Stop();
    connectedBssid_ = connectedBssid.size() == 12 && IsHex(connectedBssid, 12) ? connectedBssid : "";
    if (access(kBinary, X_OK) != 0) {
        Publish("scanner", "unavailable");
        return false;
    }
    unlink(kSnapshot);
    android::base::unique_fd input(open("/dev/null", O_RDONLY | O_CLOEXEC));
    android::base::unique_fd output(open(kLog, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600));
    if (input < 0 || output < 0) {
        PLOG(ERROR) << "Cannot prepare Wi-Fi diagnostic output";
        Publish("scanner", "error");
        return false;
    }
    const pid_t parent = getpid();
    pid_ = fork();
    if (pid_ == 0) {
        // No shell or external script. A crashed daemon must not leave a scanner behind.
        if (prctl(PR_SET_PDEATHSIG, SIGTERM) != 0 || getppid() != parent ||
            dup2(input.get(), STDIN_FILENO) < 0 || dup2(output.get(), STDOUT_FILENO) < 0 ||
            dup2(output.get(), STDERR_FILENO) < 0) _exit(126);
        rlimit limit{128 * 1024, 128 * 1024};
        if (setrlimit(RLIMIT_FSIZE, &limit) != 0) _exit(126);
        if (connectedBssid_.empty()) {
            execl(kBinary, "airodump-ng", "--write-interval", "1", "--matrixx-status",
                  kSnapshot, "wlan0", nullptr);
        } else {
            execl(kBinary, "airodump-ng", "--write-interval", "1", "--matrixx-status",
                  kSnapshot, "--matrixx-connected-ap", connectedBssid_.c_str(), "wlan0", nullptr);
        }
        _exit(127);
    }
    if (pid_ < 0) {
        PLOG(ERROR) << "Cannot start Wi-Fi scanner";
        Publish("scanner", "error");
        return false;
    }
    started_ = Elapsed();
    Publish("scanner", "starting");
    return true;
}

void AirodumpScanner::Stop() {
    if (pid_ > 0) {
        kill(pid_, SIGTERM);
        bool finished = false;
        for (int attempt = 0; attempt < 10; ++attempt) {
            const pid_t result = waitpid(pid_, nullptr, WNOHANG);
            if (result == pid_ || (result < 0 && errno == ECHILD)) {
                finished = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        if (!finished) {
            kill(pid_, SIGKILL);
            while (waitpid(pid_, nullptr, 0) < 0 && errno == EINTR) {}
        }
        pid_ = -1;
    }
    Clear();
    connectedBssid_.clear();
    unlink(kSnapshot);
    Publish("scanner", "off");
}

void AirodumpScanner::Refresh() {
    if (pid_ <= 0) return;
    int status = 0;
    const pid_t result = waitpid(pid_, &status, WNOHANG);
    if (result == pid_ || (result < 0 && errno == ECHILD)) {
        LOG(ERROR) << "Wi-Fi scanner exited, status=" << status;
        pid_ = -1;
        Clear();
        unlink(kSnapshot);
        Publish("scanner", "error");
        return;
    }
    std::string snapshot;
    const bool available = android::base::ReadFileToString(kSnapshot, &snapshot);
    const auto lines = android::base::Split(snapshot, "\n");
    int64_t timestamp = 0;
    const auto header = lines.empty() ? std::vector<std::string>{} : android::base::Split(lines[0], " ");
    const int64_t now = Elapsed();
    if (!available || snapshot.size() > 16384 || header.size() != 2 ||
        header[0] != "MATRIXX_WIFI_V1" || !android::base::ParseInt(header[1], &timestamp) ||
        timestamp <= 0 || timestamp > now || now - timestamp > 5000) {
        if (now - started_ > 6000) {
            LOG(ERROR) << "Wi-Fi scanner stopped publishing diagnostics";
            Stop();
            Publish("scanner", "error");
        }
        return;
    }
    if (timestamp == published_) return;
    Publish("scan_generation", std::to_string(++generation_));
    const int previousCount = android::base::GetIntProperty<int>(
        "vendor.matrixx.monitor.network_count", 0, 0, kMaxNetworks);
    size_t count = 0;
    bool matchingClientScope = false;
    std::vector<std::string> clients;
    for (size_t index = 1; index < lines.size(); ++index) {
        const auto fields = android::base::Split(lines[index], " ");
        if (fields.size() == 2 && fields[0] == "CLIENTS") {
            matchingClientScope = !connectedBssid_.empty() && fields[1] == connectedBssid_;
            continue;
        }
        if (fields.size() == 2 && fields[0] == "CLIENT") {
            if (matchingClientScope && clients.size() < kMaxClients &&
                fields[1].size() == 12 && IsHex(fields[1], 12)) clients.push_back(fields[1]);
            continue;
        }
        if (count >= kMaxNetworks || fields.size() != 9 || fields[0].size() != 12 || !IsHex(fields[0], 12) ||
            (fields[7] != "-" && !IsHex(fields[7], 64))) continue;
        bool valid = true;
        for (size_t field = 1; field < fields.size(); ++field) {
            if (field == 7) continue;
            int64_t number = 0;
            if (!android::base::ParseInt(fields[field], &number)) valid = false;
        }
        if (!valid) continue;
        std::string metadata;
        for (size_t field = 0; field < fields.size(); ++field) {
            if (field == 7) continue;
            if (!metadata.empty()) metadata += ' ';
            metadata += fields[field];
        }
        if (metadata.size() > 80) continue;
        Publish("network" + std::to_string(count), metadata);
        Publish("ssid" + std::to_string(count), fields[7] == "-" ? "" : fields[7]);
        ++count;
    }
    ClearNetworks(count, previousCount);
    if (matchingClientScope) PublishClients(connectedBssid_, clients);
    else PublishClients("", {});
    Publish("network_count", std::to_string(count));
    Publish("scan_elapsed", std::to_string(timestamp));
    Publish("scan_generation", std::to_string(++generation_));
    Publish("scanner", "active");
    published_ = timestamp;
}
