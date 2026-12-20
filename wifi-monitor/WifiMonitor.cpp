// SPDX-License-Identifier: Apache-2.0

#include "AirodumpScanner.h"

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/parseint.h>
#include <android-base/properties.h>
#include <android-base/strings.h>
#include <android-base/unique_fd.h>
#include <linux/nl80211.h>
#include <net/if.h>
#include <netlink/genl/ctrl.h>
#include <netlink/genl/genl.h>
#include <netlink/msg.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <time.h>

#include <algorithm>
#include <chrono>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono_literals;
using android::base::GetProperty;
using android::base::ReadFileToString;
using android::base::SetProperty;
using android::base::WriteStringToFile;

namespace {
constexpr char kRequest[] = "vendor.matrixx.monitor.request";
constexpr char kState[] = "vendor.matrixx.monitor.state";
constexpr char kHeartbeat[] = "vendor.matrixx.monitor.heartbeat";
constexpr const char* kModePaths[] = {
    "/sys/module/hdd/parameters/con_mode",
    "/sys/module/wlan/parameters/con_mode",
};
const char* modePath = nullptr;
constexpr char kInterface[] = "wlan0";
constexpr char kDataPrefix[] = "vendor.matrixx.monitor.";

void Publish(const std::string& key, const std::string& value) {
    SetProperty(kDataPrefix + key, value);
}

bool Is24Ghz(int frequency) {
    return frequency >= 2412 && frequency <= 2472 && (frequency - 2412) % 5 == 0;
}

bool IsFrequency(int frequency) {
    return Is24Ghz(frequency) ||
           (frequency >= 5180 && frequency <= 5885 && frequency % 5 == 0);
}

bool ClientIsAlive() {
    timespec now{};
    if (clock_gettime(CLOCK_BOOTTIME, &now) != 0) return false;
    const int64_t elapsed = static_cast<int64_t>(now.tv_sec) * 1000 + now.tv_nsec / 1000000;
    const int64_t heartbeat = android::base::GetIntProperty<int64_t>(kHeartbeat, 0);
    return heartbeat > 0 && elapsed >= heartbeat && elapsed - heartbeat < 15000;
}

std::string ReadText(const std::string& path) {
    std::string value;
    return ReadFileToString(path, &value) ? android::base::Trim(value) : "";
}

bool WriteMode(const char* mode) {
    if (!WriteStringToFile(mode, modePath)) {
        PLOG(ERROR) << "Cannot change qcacld mode";
        return false;
    }
    return ReadText(modePath) == mode;
}

bool PowerOn() {
    // The driver's control device copies three bytes, including the terminator.
    if (!WriteStringToFile(std::string("ON\0", 3), "/dev/wlan")) {
        PLOG(ERROR) << "Cannot start WLAN driver";
        return false;
    }
    return true;
}

bool BringUp() {
    android::base::unique_fd fd(socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0));
    if (fd < 0) return false;
    ifreq request{};
    static_assert(sizeof(kInterface) <= IFNAMSIZ);
    std::copy(std::begin(kInterface), std::end(kInterface), request.ifr_name);
    if (ioctl(fd.get(), SIOCGIFFLAGS, &request) < 0) return false;
    request.ifr_flags |= IFF_UP;
    return ioctl(fd.get(), SIOCSIFFLAGS, &request) == 0;
}

class Wireless {
  public:
    Wireless() : socket_(nl_socket_alloc(), nl_socket_free) {
        if (socket_ && genl_connect(socket_.get()) == 0) {
            timeval timeout{5, 0};
            setsockopt(nl_socket_get_fd(socket_.get()), SOL_SOCKET, SO_RCVTIMEO,
                       &timeout, sizeof(timeout));
            family_ = genl_ctrl_resolve(socket_.get(), "nl80211");
        }
    }

    bool SetFrequency(int frequency) {
        auto message = Message(NL80211_CMD_SET_WIPHY);
        if (!message || nla_put_u32(message.get(), NL80211_ATTR_WIPHY_FREQ, frequency) < 0 ||
            nla_put_u32(message.get(), NL80211_ATTR_CHANNEL_WIDTH, NL80211_CHAN_WIDTH_20) < 0 ||
            nla_put_u32(message.get(), NL80211_ATTR_CENTER_FREQ1, frequency) < 0) {
            return false;
        }
        // cfg80211 and qcacld validate the frequency against the current regulatory domain.
        return nl_send_auto_complete(socket_.get(), message.get()) >= 0 &&
               nl_wait_for_ack(socket_.get()) == 0;
    }

    bool IsMonitor(int frequency) {
        auto message = Message(NL80211_CMD_GET_INTERFACE);
        if (!message) return false;
        Interface result;
        nl_socket_modify_cb(socket_.get(), NL_CB_VALID, NL_CB_CUSTOM, ReadInterface, &result);
        if (nl_send_auto_complete(socket_.get(), message.get()) < 0) return false;
        if (nl_recvmsgs_default(socket_.get()) < 0) return false;
        if (result.type != NL80211_IFTYPE_MONITOR || result.frequency != frequency) return false;
        Publish("frequency", std::to_string(result.frequency));
        Publish("rx_packets", ReadText("/sys/class/net/wlan0/statistics/rx_packets"));
        Publish("rx_bytes", ReadText("/sys/class/net/wlan0/statistics/rx_bytes"));
        Publish("rx_dropped", ReadText("/sys/class/net/wlan0/statistics/rx_dropped"));
        return true;
    }

    std::vector<int> PublishChannels() {
        auto message = Message(NL80211_CMD_GET_WIPHY);
        if (!message) return {};
        std::vector<int> frequencies;
        nl_socket_modify_cb(socket_.get(), NL_CB_VALID, NL_CB_CUSTOM, ReadChannels, &frequencies);
        if (nl_send_auto_complete(socket_.get(), message.get()) < 0 ||
            nl_recvmsgs_default(socket_.get()) < 0 || frequencies.empty()) return {};
        std::sort(frequencies.begin(), frequencies.end());
        frequencies.erase(std::unique(frequencies.begin(), frequencies.end()), frequencies.end());
        // Keep each property below Android's value limit, including on newer multiband radios.
        std::string chunks[8];
        size_t chunk = 0;
        for (int frequency : frequencies) {
            std::string value = std::to_string(frequency) + " ";
            if (chunks[chunk].size() + value.size() > 80) ++chunk;
            if (chunk == std::size(chunks)) break;
            chunks[chunk] += value;
        }
        for (size_t index = 0; index < std::size(chunks); ++index) {
            Publish("channels" + std::to_string(index), chunks[index]);
        }
        return frequencies;
    }

  private:
    struct Interface {
        int type = -1;
        int frequency = 0;
    };

    static int ReadInterface(nl_msg* message, void* data) {
        nlattr* attributes[NL80211_ATTR_MAX + 1]{};
        auto* header = static_cast<genlmsghdr*>(nlmsg_data(nlmsg_hdr(message)));
        if (nla_parse(attributes, NL80211_ATTR_MAX, genlmsg_attrdata(header, 0),
                      genlmsg_attrlen(header, 0), nullptr) < 0) {
            return NL_SKIP;
        }
        auto* result = static_cast<Interface*>(data);
        if (attributes[NL80211_ATTR_IFTYPE]) {
            result->type = nla_get_u32(attributes[NL80211_ATTR_IFTYPE]);
        }
        if (attributes[NL80211_ATTR_WIPHY_FREQ]) {
            result->frequency = nla_get_u32(attributes[NL80211_ATTR_WIPHY_FREQ]);
        }
        return NL_OK;
    }

    static int ReadChannels(nl_msg* message, void* data) {
        nlattr* attributes[NL80211_ATTR_MAX + 1]{};
        auto* header = static_cast<genlmsghdr*>(nlmsg_data(nlmsg_hdr(message)));
        if (nla_parse(attributes, NL80211_ATTR_MAX, genlmsg_attrdata(header, 0),
                      genlmsg_attrlen(header, 0), nullptr) < 0 ||
            !attributes[NL80211_ATTR_WIPHY_BANDS]) return NL_SKIP;
        auto* frequencies = static_cast<std::vector<int>*>(data);
        nlattr* band;
        int remainingBands;
        nla_for_each_nested(band, attributes[NL80211_ATTR_WIPHY_BANDS], remainingBands) {
            nlattr* bandAttributes[NL80211_BAND_ATTR_MAX + 1]{};
            if (nla_parse_nested(bandAttributes, NL80211_BAND_ATTR_MAX, band, nullptr) < 0 ||
                !bandAttributes[NL80211_BAND_ATTR_FREQS]) continue;
            nlattr* entry;
            int remainingFrequencies;
            nla_for_each_nested(entry, bandAttributes[NL80211_BAND_ATTR_FREQS], remainingFrequencies) {
                nlattr* frequencyAttributes[NL80211_FREQUENCY_ATTR_MAX + 1]{};
                if (nla_parse_nested(frequencyAttributes, NL80211_FREQUENCY_ATTR_MAX, entry, nullptr) < 0 ||
                    !frequencyAttributes[NL80211_FREQUENCY_ATTR_FREQ] ||
                    frequencyAttributes[NL80211_FREQUENCY_ATTR_DISABLED]) continue;
                const int frequency = nla_get_u32(frequencyAttributes[NL80211_FREQUENCY_ATTR_FREQ]);
                if (IsFrequency(frequency)) frequencies->push_back(frequency);
            }
        }
        return NL_OK;
    }

    using MessagePtr = std::unique_ptr<nl_msg, decltype(&nlmsg_free)>;
    MessagePtr Message(int command) {
        MessagePtr message(nlmsg_alloc(), nlmsg_free);
        const unsigned int index = if_nametoindex(kInterface);
        if (!message || family_ < 0 || index == 0 ||
            !genlmsg_put(message.get(), 0, 0, family_, 0, 0, command, 0) ||
            nla_put_u32(message.get(), NL80211_ATTR_IFINDEX, index) < 0) {
            return MessagePtr(nullptr, nlmsg_free);
        }
        return message;
    }

    std::unique_ptr<nl_sock, decltype(&nl_socket_free)> socket_;
    int family_ = -1;
};

bool StartMonitor(int frequency) {
    if (!PowerOn() || !WriteMode("4")) return false;
    for (int attempt = 0; attempt < 50; ++attempt) {
        if (if_nametoindex(kInterface) != 0) break;
        std::this_thread::sleep_for(100ms);
    }
    if (!BringUp()) return false;
    Wireless().PublishChannels();
    Wireless wireless;
    return wireless.SetFrequency(frequency) && wireless.IsMonitor(frequency);
}
}  // namespace

int main(int argc, char** argv) {
    android::base::InitLogging(argv, android::base::LogdLogger());
    android::base::SetDefaultTag("MatrixxWifiMonitor");
    (void)argc;
    while (modePath == nullptr) {
        for (const char* path : kModePaths) {
            if (!ReadText(path).empty()) {
                modePath = path;
                break;
            }
        }
        if (modePath != nullptr) break;
        SetProperty(kState, "unsupported");
        std::this_thread::sleep_for(5s);
    }

    // Requests are deliberately volatile. Reboot and daemon restart recover normal Wi-Fi.
    SetProperty(kRequest, "off");
    if (ReadText(modePath) == "4" && !WriteMode("0")) {
        SetProperty(kState, "error");
    } else {
        SetProperty(kState, "off");
    }
    std::string previous = "off";
    int activeFrequency = 0;
    bool hopping = false;
    size_t hopIndex = 0;
    std::vector<int> hopFrequencies;
    auto nextHop = std::chrono::steady_clock::now();
    AirodumpScanner scanner;
    scanner.Stop();
    Publish("scanner_backend", "airodump-ng");
    Publish("associated_clients", "1");
    Publish("hopping_24ghz", "1");
    Publish("hopping", "0");
    Wireless().PublishChannels();
    while (true) {
        const std::string request = GetProperty(kRequest, "off");
        // A transient driver failure must not make an identical stop request a no-op.
        if (request != previous || (request == "off" && GetProperty(kState, "") == "error")) {
            scanner.Stop();
            previous = request;
            if (request == "off") {
                SetProperty(kState, "stopping");
                const bool success = WriteMode("0");
                activeFrequency = 0;
                hopping = false;
                Publish("hopping", "0");
                SetProperty(kState, success ? "off" : "error");
            } else {
                int frequency = 0;
                const auto scopeOffset = request.find('@');
                const auto tuning = request.substr(0, scopeOffset);
                const auto connectedBssid = scopeOffset == std::string::npos
                    ? std::string{} : request.substr(scopeOffset + 1);
                const bool only24Ghz = android::base::StartsWith(tuning, "hop24:");
                const bool requestedHopping = only24Ghz || android::base::StartsWith(tuning, "hop:");
                const std::string value = requestedHopping
                    ? tuning.substr(tuning.find(':') + 1) : tuning;
                const bool valid = android::base::ParseInt(value, &frequency) && IsFrequency(frequency) &&
                    (!only24Ghz || Is24Ghz(frequency));
                SetProperty(kState, "starting");
                bool started = valid && StartMonitor(frequency);
                if (started && requestedHopping) {
                    hopFrequencies = Wireless().PublishChannels();
                    if (only24Ghz) {
                        std::erase_if(hopFrequencies, [](int channel) { return !Is24Ghz(channel); });
                    }
                    started = !hopFrequencies.empty();
                }
                if (started) {
                    activeFrequency = frequency;
                    hopping = requestedHopping;
                    hopIndex = 0;
                    const auto initial = std::find(hopFrequencies.begin(), hopFrequencies.end(), frequency);
                    if (initial != hopFrequencies.end()) hopIndex = initial - hopFrequencies.begin();
                    nextHop = std::chrono::steady_clock::now() + 1s;
                    Publish("hopping", hopping ? "1" : "0");
                    scanner.Start(connectedBssid);
                    SetProperty(kState, "active");
                } else {
                    WriteMode("0");
                    activeFrequency = 0;
                    hopping = false;
                    Publish("hopping", "0");
                    SetProperty(kState, "error");
                }
            }
        }
        if (activeFrequency != 0 &&
            (!ClientIsAlive() || ReadText(modePath) != "4" || !Wireless().IsMonitor(activeFrequency))) {
            scanner.Stop();
            WriteMode("0");
            activeFrequency = 0;
            hopping = false;
            Publish("hopping", "0");
            SetProperty(kRequest, "off");
            SetProperty(kState, "error");
        }
        if (activeFrequency != 0 && hopping && std::chrono::steady_clock::now() >= nextHop) {
            hopIndex = (hopIndex + 1) % hopFrequencies.size();
            const int frequency = hopFrequencies[hopIndex];
            Wireless wireless;
            if (wireless.SetFrequency(frequency) && wireless.IsMonitor(frequency)) {
                activeFrequency = frequency;
            }
            nextHop = std::chrono::steady_clock::now() + 1s;
        }
        if (activeFrequency != 0) scanner.Refresh();
        android::base::WaitForProperty(kRequest, request == "off" ? "2412" : "off", 1s);
    }
}
