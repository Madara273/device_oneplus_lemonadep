// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <sys/types.h>

#include <cstdint>
#include <string>

class AirodumpScanner {
  public:
    ~AirodumpScanner();
    bool Start(const std::string& connectedBssid);
    void Stop();
    void Refresh();

  private:
    void Clear();
    pid_t pid_ = -1;
    int64_t started_ = 0;
    int64_t published_ = 0;
    uint64_t generation_ = 0;
    std::string connectedBssid_;
};
